#include "sleigh_disassembler.h"
#include "../error_handling.h"
#include "../utility/fixed_width_integer.h"

namespace amber
{
std::unordered_map<std::pair<Architecture, Endianness>, DocumentStorage>
    SleighDisassembler::_slas;
auto SleighDisassembler::get_sla(const std::string &sla_dir,
                                 Architecture arch,
                                 Endianness endian) -> DocumentStorage &
{
    auto spec = std::make_pair(arch, endian);
    if (!_slas.contains(spec))
    {
        if (endian == Endianness::Big) throw NotYetImplemented();
        if (arch == Architecture::ARM)
        {
            std::string sla_path = sla_dir + "/ARM/ARM8_le.sla";
            _slas[spec].registerTag(
                _slas[spec].openDocument(sla_path)->getRoot());
        }
        else
            throw NotYetImplemented();
    }
    return _slas.at(spec);
}
auto SleighDisassembler::get_context(const BinaryImage &img) -> SleighContext &
{
    auto it = _images.find(std::addressof(img));
    if (it != _images.end())
    {
        return it->second;
    }
    _images.insert(std::make_pair(std::addressof(img), SleighContext()));
    it                 = _images.find(std::addressof(img));
    it->second.image   = std::addressof(img);
    it->second.loader  = std::make_unique<SleighLoadImage>(img.path, img);
    it->second.context = std::make_unique<ContextInternal>();
    it->second.sleigh  = std::make_unique<Sleigh>(it->second.loader.get(),
                                                 it->second.context.get());
    it->second.sleigh->initialize(get_sla(_sla_dir, img.arch, img.endian));
    it->second.sleigh->getUserOpNames(it->second.callothers);
    return it->second;
}
SleighDisassembler::SleighDisassembler(const std::string &sla_dir)
    : _sla_dir(sla_dir)
{}
auto SleighDisassembler::physical_address(const BinaryImage &img,
                                          std::uint64_t addr) -> std::uint64_t
{
    // arm use LSB of address to indicate the instruction mode (1 for thumb mode, 0 for arm mode)
    // so the physical address should be aligned by word
    if (img.arch == Architecture::ARM)
    {
        return addr & ~static_cast<std::uint64_t>(0x1);
    }
    return addr;
}
auto SleighDisassembler::registers(const BinaryImage &img,
                                   AbstractLocationPool &pool)
    -> std::vector<AbstractLocation *>
{
    std::map<VarnodeData, string> reglist;
    std::vector<AbstractLocation *> result;

    get_context(img).sleigh->getAllRegisters(reglist);
    for (const auto &reg : reglist)
    {
        if (reg.first.space->getName() != "register")
            throw RuntimeError("bad reg");
        result.push_back(pool.add_aloc(AbstractAddressSpace::Register,
                                       reg.first.size,
                                       reg.first.offset,
                                       reg.second));
    }
    return result;
}
class MyAssemblyEmit : public AssemblyEmit
{
  public:
    MyAssemblyEmit(Instruction &instr) : _instr{ instr } {}
    virtual void
        dump(const Address &addr, const string &mnem, const string &body)
    {
        const_cast<std::string &>(_instr.raw_text) = mnem + " " + body;
    }

  private:
    Instruction &_instr;
};
class MyPcodeEmit : public PcodeEmit
{
    // FIXME: explicitly model the overlapping registers
  private:
    void print_vardata(ostream &s, VarnodeData &data)
    {
        s << '(' << data.space->getName() << ',';
        data.space->printOffset(s, data.offset);
        s << ',' << dec << data.size << ')';
        if (data.space->getName() == "register")
            s << _sleigh.getRegisterName(data.space, data.offset, data.size);
    }

    auto operand_translator(VarnodeData &var) -> AbstractLocation *
    {
        std::size_t space    = AbstractAddressSpace::Reserved;
        std::string mnemonic = "";
        if (var.space->getName() == "register")
        {
            space    = AbstractAddressSpace::Register;
            mnemonic = _sleigh.getRegisterName(var.space, var.offset, var.size);
        }
        else if (var.space->getName() == "const")
            space = AbstractAddressSpace::Constant;
        else if (var.space->getName() == "unique")
            space = AbstractAddressSpace::Temporary;
        else
            throw NotYetImplemented();
        return _pool.add_aloc(space, var.size, var.offset, mnemonic);
    }
    auto meta_translator(VarnodeData *outvar, VarnodeData *vars, int4 isize)
        -> void
    {
        _instr.clear_micro_codes();
        if (_callothers[vars[0].offset] == "software_udf")
        {
            _instr.add_micro_code(MicroOp::TRAP,
                                  _pool.add_aloc(AbstractAddressSpace::Constant,
                                                 vars[1].size,
                                                 vars[1].offset,
                                                 ""));
        }
        else
            _instr.add_micro_code(MicroOp::META);
    }
    auto copy_translator(VarnodeData *outvar, VarnodeData *vars, int4 isize)
        -> void
    {
        if (!(isize == 1 && outvar)) throw RuntimeError("bad pcode");
        auto out = operand_translator(*outvar);
        if (vars[0].space->getName() == "ram")
        {
            _instr.add_micro_code(MicroOp::G_LOAD,
                                  out,
                                  _pool.add_aloc(AbstractAddressSpace::Constant,
                                                 vars[0].size,
                                                 vars[0].offset,
                                                 ""));
        }
        else
        {
            auto opr = operand_translator(vars[0]);
            _instr.add_micro_code(MicroOp::G_COPY, out, opr);
        }
    }
    auto load_translator(VarnodeData *outvar, VarnodeData *vars, int4 isize)
        -> void
    {
        if (isize != 2) throw RuntimeError("bad pcode");
        auto opr0 = operand_translator(*outvar);
        auto opr1 = operand_translator(vars[1]);
        _instr.add_micro_code(MicroOp::G_LOAD, opr0, opr1);
    }
    auto store_translator(VarnodeData *outvar, VarnodeData *vars, int4 isize)
        -> void
    {
        if (isize != 3) throw RuntimeError("bad pcode");
        auto opr0 = operand_translator(vars[2]);
        auto opr1 = operand_translator(vars[1]);
        _instr.add_micro_code(MicroOp::G_STORE, opr0, opr1);
    }
    auto branch_translator(MicroOp op,
                           VarnodeData *outvar,
                           VarnodeData *vars,
                           int4 isize) -> void
    {
        if (!(isize == 1
              && (vars[0].space->getName() == "ram"
                  || vars[0].space->getName() == "const")))
            throw RuntimeError("bad pcode");
        AbstractLocation *target;
        if (vars[0].space->getName() != "ram")
        {
            target = _pool.add_aloc(
                AbstractAddressSpace::Label,
                vars[0].size,
                modular_add(vars[0].offset,
                            _pcode_first_micro_code_map.size() - 1,
                            vars[0].size * 8),
                "");
        }
        else
            target = _pool.add_aloc(AbstractAddressSpace::Constant,
                                    vars[0].size,
                                    vars[0].offset,
                                    "");
        _instr.add_micro_code(op, target);
    }
    auto cbranch_translator(MicroOp op,
                            VarnodeData *outvar,
                            VarnodeData *vars,
                            int4 isize) -> void
    {
        if (!(isize == 2
              && (vars[0].space->getName() == "ram"
                  || vars[0].space->getName() == "const")))
            throw RuntimeError("bad pcode");
        AbstractLocation *true_target;
        if (vars[0].space->getName() != "ram")
        {
            true_target = _pool.add_aloc(
                AbstractAddressSpace::Label,
                vars[0].size,
                modular_add(vars[0].offset,
                            _pcode_first_micro_code_map.size() - 1,
                            vars[0].size * 8),
                "");
        }
        else
            true_target = _pool.add_aloc(AbstractAddressSpace::Constant,
                                         vars[0].size,
                                         vars[0].offset,
                                         "");
        AbstractLocation *false_target =
            _pool.add_aloc(AbstractAddressSpace::Label,
                           vars[0].size,
                           _pcode_first_micro_code_map.size(),
                           "");
        auto cond = operand_translator(vars[1]);
        _instr.add_micro_code(op, cond, true_target, false_target);
    }
    auto ind_branch_translator(MicroOp op,
                               VarnodeData *outvar,
                               VarnodeData *vars,
                               int4 isize) -> void
    {
        if (!(isize == 1 && vars[0].space->getName() == "register"))
            throw RuntimeError("bad pcode");
        auto target = operand_translator(vars[0]);
        _instr.add_micro_code(op, target);
    }
    auto piece_translator(VarnodeData *outvar, VarnodeData *vars, int4 isize)
        -> void
    {
        if (!(isize == 2 && outvar)) throw RuntimeError("bad pcode");
        auto out  = operand_translator(*outvar);
        auto high = operand_translator(vars[0]);
        auto low  = operand_translator(vars[1]);
        if (high->size + low->size != out->size)
            throw RuntimeError("bad pcode");
        _instr.add_micro_code(MicroOp::G_CONCAT, out, high, low);
    }
    auto subpiece_translator(VarnodeData *outvar, VarnodeData *vars, int4 isize)
        -> void
    {
        if (!(isize == 2 && outvar)) throw RuntimeError("bad pcode");
        auto out     = operand_translator(*outvar);
        auto data    = operand_translator(vars[0]);
        auto dropped = operand_translator(vars[1]);
        auto ub      = _pool.add_aloc(AbstractAddressSpace::Constant,
                                 dropped->size,
                                 dropped->addr() + out->size - 1,
                                 "");
        if (dropped->space != AbstractAddressSpace::Constant)
            throw RuntimeError("bad pcode");
        _instr.add_micro_code(MicroOp::G_SUBPART, out, data, dropped, ub);
    }
    auto generic_unary_translator(MicroOp op,
                                  VarnodeData *outvar,
                                  VarnodeData *vars,
                                  int4 isize) -> void
    {
        if (!(isize == 1 && outvar)) throw RuntimeError("bad pcode");
        auto out = operand_translator(*outvar);
        auto opr = operand_translator(vars[0]);
        _instr.add_micro_code(op, out, opr);
    }
    auto generic_binary_translator(MicroOp op,
                                   VarnodeData *outvar,
                                   VarnodeData *vars,
                                   int4 isize) -> void
    {
        if (!(isize == 2 && outvar)) throw RuntimeError("bad pcode");
        auto out = operand_translator(*outvar);
        auto lhs = operand_translator(vars[0]);
        auto rhs = operand_translator(vars[1]);
        _instr.add_micro_code(op, out, lhs, rhs);
    }

  public:
    MyPcodeEmit(Sleigh &sleigh,
                AbstractLocationPool &pool,
                Instruction &instr,
                std::vector<std::string> &callothers)
        : _sleigh(sleigh), _pool(pool), _instr(instr), _callothers(callothers)
    {}
    virtual void dump(const Address &addr,
                      OpCode opc,
                      VarnodeData *outvar,
                      VarnodeData *vars,
                      int4 isize)
    {
        if (!_instr.micro_codes().empty()
            && (_instr.micro_codes().back()->op == MicroOp::META
                || _instr.micro_codes().back()->op == MicroOp::TRAP))
            return;
        // a pcode can be translated to multiple micro codes
        // we only need to record the first micro code
        _pcode_first_micro_code_map.push_back(_instr.micro_code_size());
        //if (outvar != (VarnodeData *)0)
        //{  // The output is optional
        //    print_vardata(std::cout, *outvar);
        //    std::cout << " = ";
        //}
        //std::cout << get_opname(opc);
        //// Possibly check for a code reference or a space reference
        //for (int4 i = 0; i < isize; ++i)
        //{
        //    std::cout << ' ';
        //    print_vardata(std::cout, vars[i]);
        //}
        //std::cout << endl;
        switch (opc)
        {
        case CPUI_COPY: copy_translator(outvar, vars, isize); break;
        case CPUI_LOAD: load_translator(outvar, vars, isize); break;
        case CPUI_STORE: store_translator(outvar, vars, isize); break;
        case CPUI_BRANCH:
            branch_translator(MicroOp::BRANCH, outvar, vars, isize);
            break;
        case CPUI_CBRANCH:
            cbranch_translator(MicroOp::CBRANCH, outvar, vars, isize);
            break;
        case CPUI_BRANCHIND:
            ind_branch_translator(MicroOp::BRANCH, outvar, vars, isize);
            break;
        case CPUI_CALL:
            branch_translator(MicroOp::CALL, outvar, vars, isize);
            break;
        case CPUI_CALLIND:
            ind_branch_translator(MicroOp::CALL, outvar, vars, isize);
            break;
        case CPUI_CALLOTHER: meta_translator(outvar, vars, isize); break;
        case CPUI_RETURN:
            ind_branch_translator(MicroOp::BRANCH, outvar, vars, isize);
            break;
        case CPUI_INT_EQUAL:
            generic_binary_translator(MicroOp::G_EQUAL, outvar, vars, isize);
            break;
        case CPUI_INT_NOTEQUAL:
            generic_binary_translator(MicroOp::G_NEQUAL, outvar, vars, isize);
            break;
        case CPUI_INT_SLESS:
            generic_binary_translator(MicroOp::INT_SLESS, outvar, vars, isize);
            break;
        case CPUI_INT_SLESSEQUAL:
            generic_binary_translator(
                MicroOp::INT_SLESSEQUAL, outvar, vars, isize);
            break;
        case CPUI_INT_LESS:
            generic_binary_translator(MicroOp::INT_LESS, outvar, vars, isize);
            break;
        case CPUI_INT_LESSEQUAL:
            generic_binary_translator(
                MicroOp::INT_LESSEQUAL, outvar, vars, isize);
            break;
        case CPUI_INT_ZEXT:
            generic_unary_translator(MicroOp::INT_ZEXT, outvar, vars, isize);
            break;
        case CPUI_INT_SEXT:
            generic_unary_translator(MicroOp::INT_SEXT, outvar, vars, isize);
            break;
        case CPUI_INT_ADD:
            generic_binary_translator(MicroOp::INT_ADD, outvar, vars, isize);
            break;
        case CPUI_INT_SUB:
            generic_binary_translator(MicroOp::INT_SUB, outvar, vars, isize);
            break;
        case CPUI_INT_CARRY:
            generic_binary_translator(MicroOp::INT_CARRY, outvar, vars, isize);
            break;
        case CPUI_INT_SCARRY:
            generic_binary_translator(
                MicroOp::INT_ADDOVERFLOW, outvar, vars, isize);
            break;
        case CPUI_INT_SBORROW:
            generic_binary_translator(
                MicroOp::INT_SUBOVERFLOW, outvar, vars, isize);
            break;
        case CPUI_INT_2COMP:
            generic_unary_translator(MicroOp::INT_NEG, outvar, vars, isize);
            break;
        case CPUI_INT_NEGATE:
            generic_unary_translator(MicroOp::G_NEG, outvar, vars, isize);
            break;
        case CPUI_INT_XOR:
            generic_binary_translator(MicroOp::G_XOR, outvar, vars, isize);
            break;
        case CPUI_INT_AND:
            generic_binary_translator(MicroOp::G_AND, outvar, vars, isize);
            break;
        case CPUI_INT_OR:
            generic_binary_translator(MicroOp::G_OR, outvar, vars, isize);
            break;
        case CPUI_INT_LEFT:
            generic_binary_translator(MicroOp::G_LSL, outvar, vars, isize);
            break;
        case CPUI_INT_RIGHT:
            generic_binary_translator(MicroOp::G_LSR, outvar, vars, isize);
            break;
        case CPUI_INT_SRIGHT:
            generic_binary_translator(MicroOp::G_ASR, outvar, vars, isize);
            break;
        case CPUI_INT_MULT:
            generic_binary_translator(MicroOp::INT_MUL, outvar, vars, isize);
            break;
        case CPUI_INT_DIV:
            generic_binary_translator(MicroOp::INT_DIV, outvar, vars, isize);
            break;
        case CPUI_INT_SDIV:
            generic_binary_translator(MicroOp::INT_SDIV, outvar, vars, isize);
            break;
        case CPUI_INT_REM:
            generic_binary_translator(MicroOp::INT_REM, outvar, vars, isize);
            break;
        case CPUI_INT_SREM:
            generic_binary_translator(MicroOp::INT_SREM, outvar, vars, isize);
            break;
        case CPUI_BOOL_NEGATE:
            generic_unary_translator(MicroOp::BOOL_NOT, outvar, vars, isize);
            break;
        case CPUI_BOOL_XOR:
            generic_binary_translator(MicroOp::BOOL_XOR, outvar, vars, isize);
            break;
        case CPUI_BOOL_AND:
            generic_binary_translator(MicroOp::BOOL_AND, outvar, vars, isize);
            break;
        case CPUI_BOOL_OR:
            generic_binary_translator(MicroOp::BOOL_OR, outvar, vars, isize);
            break;
        case CPUI_FLOAT_EQUAL:
        case CPUI_FLOAT_NOTEQUAL:
        case CPUI_FLOAT_LESS:
        case CPUI_FLOAT_LESSEQUAL:
        case CPUI_FLOAT_NAN:
        case CPUI_FLOAT_ADD:
        case CPUI_FLOAT_DIV:
        case CPUI_FLOAT_MULT:
        case CPUI_FLOAT_SUB:
        case CPUI_FLOAT_NEG:
        case CPUI_FLOAT_ABS:
        case CPUI_FLOAT_SQRT:
        case CPUI_FLOAT_INT2FLOAT:
        case CPUI_FLOAT_FLOAT2FLOAT:
        case CPUI_FLOAT_TRUNC:
        case CPUI_FLOAT_CEIL:
        case CPUI_FLOAT_FLOOR:
        case CPUI_FLOAT_ROUND:
            _instr.add_micro_code(MicroOp::META);
            //throw RuntimeError("not yet implemented");
            break;
        case CPUI_PIECE: piece_translator(outvar, vars, isize); break;
        case CPUI_SUBPIECE: subpiece_translator(outvar, vars, isize); break;
        case CPUI_SEGMENTOP: throw RuntimeError("not yet implemented"); break;
        case CPUI_CPOOLREF: throw RuntimeError("not yet implemented"); break;
        case CPUI_NEW: throw RuntimeError("not yet implemented"); break;
        case CPUI_POPCOUNT: throw RuntimeError("not yet implemented"); break;
        case CPUI_MULTIEQUAL:
        case CPUI_INDIRECT:
        case CPUI_CAST:
        case CPUI_PTRADD:
        case CPUI_PTRSUB:
        case CPUI_INSERT:
        case CPUI_EXTRACT: throw RuntimeError("not raw pcode"); break;
        default: throw RuntimeError("unknown pcode"); break;
        };
    }
    auto patch_pcode_relative_labels() -> void
    {
        // pcode have intra instruction jumps
        // we must map those pcode targets to the correct micro codes
        for (auto c : _instr.micro_codes())
        {
            if (c->op == MicroOp::BRANCH)
            {
                if (c->operands[0]->space == AbstractAddressSpace::Label)
                {
                    if (c->operands[0]->addr()
                        == _pcode_first_micro_code_map.size())
                    {
                        // fallthrough to the next instruction
                        const_cast<AbstractLocation *&>(c->operands[0]) =
                            _pool.add_aloc(AbstractAddressSpace::Constant,
                                           c->operands[0]->size,
                                           _instr.fallthrough_address,
                                           "");
                    }
                    else
                    {
                        const_cast<AbstractLocation *&>(c->operands[0]) =
                            _pool.add_aloc(
                                AbstractAddressSpace::Label,
                                c->operands[0]->size,
                                _pcode_first_micro_code_map[c->operands[0]
                                                                ->addr()],
                                "");
                    }
                }
            }
            else if (c->op == MicroOp::CBRANCH)
            {
                if (c->operands[1]->space == AbstractAddressSpace::Label)
                {
                    if (c->operands[1]->addr()
                        == _pcode_first_micro_code_map.size())
                    {
                        // fallthrough to the next instruction
                        const_cast<AbstractLocation *&>(c->operands[1]) =
                            _pool.add_aloc(AbstractAddressSpace::Constant,
                                           c->operands[1]->size,
                                           _instr.fallthrough_address,
                                           "");
                    }
                    else
                    {
                        const_cast<AbstractLocation *&>(c->operands[1]) =
                            _pool.add_aloc(
                                AbstractAddressSpace::Label,
                                c->operands[1]->size,
                                _pcode_first_micro_code_map[c->operands[1]
                                                                ->addr()],
                                "");
                    }
                }
                if (c->operands[2]->space == AbstractAddressSpace::Label)
                {
                    if (c->operands[2]->addr()
                        == _pcode_first_micro_code_map.size())
                    {
                        // fallthrough to the next instruction
                        const_cast<AbstractLocation *&>(c->operands[2]) =
                            _pool.add_aloc(AbstractAddressSpace::Constant,
                                           c->operands[2]->size,
                                           _instr.fallthrough_address,
                                           "");
                    }
                    else
                    {
                        const_cast<AbstractLocation *&>(c->operands[2]) =
                            _pool.add_aloc(
                                AbstractAddressSpace::Label,
                                c->operands[2]->size,
                                _pcode_first_micro_code_map[c->operands[2]
                                                                ->addr()],
                                "");
                    }
                }
            }
        }
    }

  private:
    Sleigh &_sleigh;
    AbstractLocationPool &_pool;
    Instruction &_instr;
    std::vector<std::string> &_callothers;
    std::vector<std::size_t> _pcode_first_micro_code_map;
};
auto SleighDisassembler::disassemble(const BinaryImage &img,
                                     AbstractLocationPool &pool,
                                     std::uint64_t addr)
    -> std::unique_ptr<Instruction>
{
    SleighContext &context = get_context(img);
    std::unique_ptr<Instruction> instr =
        std::make_unique<Instruction>(nullptr, 0, 0, "");
    try
    {
        // arm use LSB of address to indicate the instruction mode (1 for thumb mode, 0 for arm mode)
        // we use addr's LSB to indicate the current disassembler mode
        // For any instruction, instr.address and ctx.next_instr_addr is always fetched addr
        const_cast<std::uint64_t &>(instr->address) = addr;
        if (img.arch == Architecture::ARM)
        {
            context.sleigh->allowContextSet(false);
            //context.sleigh->setContextDefault("TMode", addr & 0x1);
            context.sleigh->setContextDefault("TMode", 0x1); // for raw
            addr &= ~static_cast<std::uint64_t>(0x1);
        }
        Address sleigh_addr(context.sleigh->getDefaultCodeSpace(), addr);
        MyAssemblyEmit disas(*instr);
        std::uint64_t len = context.sleigh->printAssembly(disas, sleigh_addr);
        const_cast<std::uint64_t &>(instr->fallthrough_address) =
            instr->address + len;
        MyPcodeEmit pcode(*context.sleigh, pool, *instr, context.callothers);
        try
        {
            context.sleigh->oneInstruction(pcode, sleigh_addr);
        }
        catch (const UnimplError &err)
        {
            // fxxk sleigh, though we can't get its pcode, it is still a legal instr(can be disassembled)
            instr->clear_micro_codes();
            instr->add_micro_code(MicroOp::META);
            return instr;
        }
        pcode.patch_pcode_relative_labels();
        // postprocess hacks begin
        if (instr->micro_code_size() == 0) instr->add_micro_code(MicroOp::META);
        for (std::size_t i = 0; i < instr->micro_code_size(); ++i)
        {
            MicroCode &c = *instr->micro_code(i);
            if (c.op == MicroOp::CBRANCH)
            {
                if (i == instr->micro_code_size() - 1)
                {
                    if (c.operands[2]->space == AbstractAddressSpace::Label
                        && c.operands[2]->addr() == instr->micro_code_size())
                    {
                        // fallthrough to the next instruction
                        const_cast<AbstractLocation *&>(c.operands[2]) =
                            pool.add_aloc(AbstractAddressSpace::Constant,
                                          img.address_size,
                                          instr->fallthrough_address,
                                          "");
                    }
                }
                else if (instr->micro_code(i + 1)->op == MicroOp::BRANCH
                         && instr->micro_code(i + 1)->operands[0]->space
                                != AbstractAddressSpace::Register)
                {
                    // merge the CBRANCH and BRANCH
                    const_cast<const AbstractLocation *&>(c.operands[2]) =
                        instr->micro_code(i + 1)->operands[0];
                    const_cast<MicroOp &>(instr->micro_code(i + 1)->op) =
                        MicroOp::NOP;
                    const_cast<std::remove_cvref_t<
                        decltype(instr->micro_code(i + 1)->operands)> &>(
                        instr->micro_code(i + 1)->operands)
                        .clear();
                }
            }
            if (img.arch == Architecture::ARM && (instr->address & 1) == 1)
            {
                // a special situation such that ghidra use ISAModeSwitch to indicate the arm/thumb code and use the word-aligned address as the target, while we need the RAW target
                if (c.op == MicroOp::CBRANCH)
                {
                    if (c.operands[1]->space == AbstractAddressSpace::Constant)
                        const_cast<AbstractLocation *&>(c.operands[1]) =
                            pool.add_aloc(AbstractAddressSpace::Constant,
                                          img.address_size,
                                          c.operands[1]->addr() | 1,
                                          "");
                    if (c.operands[2]->space == AbstractAddressSpace::Constant)
                        const_cast<AbstractLocation *&>(c.operands[2]) =
                            pool.add_aloc(AbstractAddressSpace::Constant,
                                          img.address_size,
                                          c.operands[2]->addr() | 1,
                                          "");
                }
                else if (c.op == MicroOp::BRANCH)
                {
                    if (c.operands[0]->space == AbstractAddressSpace::Constant)
                        const_cast<AbstractLocation *&>(c.operands[0]) =
                            pool.add_aloc(AbstractAddressSpace::Constant,
                                          img.address_size,
                                          c.operands[0]->addr() | 1,
                                          "");
                }
            }
        }
        if (img.arch == Architecture::ARM)
        {
            // a special situation such that ghidra use ISAModeSwitch to indicate the arm/thumb code and use the word-aligned address as the target, while we need the RAW target
            if (instr->micro_code_size() > 4
                && instr->micro_code(instr->micro_code_size() - 5)->op
                       == MicroOp::G_AND
                && instr->micro_code(instr->micro_code_size() - 4)->op
                       == MicroOp::G_NEQUAL
                && instr->micro_code(instr->micro_code_size() - 3)->op
                       == MicroOp::G_COPY
                && instr->micro_code(instr->micro_code_size() - 2)->op
                       == MicroOp::G_AND
                && instr->micro_code(instr->micro_code_size() - 1)->op
                       == MicroOp::BRANCH)
            {
                // a = INT_AND lr, 1
                // ISAModeSwitch = INT_NOTEQUAL a, 0
                // TB = COPY ISAModeSwitch
                // pc = INT_AND lr, 0xfffffffe
                // GOTO pc
                MicroCode &gand1 =
                    *instr->micro_code(instr->micro_code_size() - 5);
                MicroCode &neq =
                    *instr->micro_code(instr->micro_code_size() - 4);
                MicroCode &cp =
                    *instr->micro_code(instr->micro_code_size() - 3);
                MicroCode &gand2 =
                    *instr->micro_code(instr->micro_code_size() - 2);
                MicroCode &b = *instr->micro_code(instr->micro_code_size() - 1);
                if (gand2.operands[0] == b.operands[0]
                    && gand2.operands[2]->space
                           == AbstractAddressSpace::Constant
                    && modular_add(gand2.operands[2]->addr(),
                                   static_cast<std::uint64_t>(0x2),
                                   gand2.operands[2]->size * 8)
                           == 0
                    && cp.operands[1] == neq.operands[0]
                    && neq.operands[1] == gand1.operands[0]
                    && neq.operands[2]->space == AbstractAddressSpace::Constant
                    && neq.operands[2]->addr() == 0
                    && gand1.operands[2]->space
                           == AbstractAddressSpace::Constant
                    && gand1.operands[2]->addr() == 1)
                {
                    const_cast<const AbstractLocation *&>(b.operands[0]) =
                        gand2.operands[1];
                    const_cast<MicroOp &>(gand2.op) = MicroOp::NOP;
                    const_cast<std::remove_cvref_t<decltype(gand2.operands)> &>(
                        gand2.operands)
                        .clear();
                    const_cast<MicroOp &>(cp.op) = MicroOp::NOP;
                    const_cast<std::remove_cvref_t<decltype(cp.operands)> &>(
                        cp.operands)
                        .clear();
                    const_cast<MicroOp &>(neq.op) = MicroOp::NOP;
                    const_cast<std::remove_cvref_t<decltype(neq.operands)> &>(
                        neq.operands)
                        .clear();
                    const_cast<MicroOp &>(gand1.op) = MicroOp::NOP;
                    const_cast<std::remove_cvref_t<decltype(gand1.operands)> &>(
                        gand1.operands)
                        .clear();
                }
            }
            else if (instr->micro_code_size() > 5
                     && instr->micro_code(instr->micro_code_size() - 6)->op
                            == MicroOp::G_AND
                     && instr->micro_code(instr->micro_code_size() - 5)->op
                            == MicroOp::G_NEQUAL
                     && instr->micro_code(instr->micro_code_size() - 4)->op
                            == MicroOp::G_COPY
                     && instr->micro_code(instr->micro_code_size() - 3)->op
                            == MicroOp::G_AND
                     && instr->micro_code(instr->micro_code_size() - 2)->op
                            == MicroOp::G_COPY
                     && instr->micro_code(instr->micro_code_size() - 1)->op
                            == MicroOp::CALL)
            {
                // a = INT_AND rX, 1
                // ISAModeSwitch = INT_NOTEQUAL a, 0
                // TB = COPY ISAModeSwitch
                // pc = INT_AND rX, 0xfffffffe
                // lr = COPY xxx
                // CALL pc
                MicroCode &gand1 =
                    *instr->micro_code(instr->micro_code_size() - 6);
                MicroCode &neq =
                    *instr->micro_code(instr->micro_code_size() - 5);
                MicroCode &cp =
                    *instr->micro_code(instr->micro_code_size() - 4);
                MicroCode &gand2 =
                    *instr->micro_code(instr->micro_code_size() - 3);
                MicroCode &call =
                    *instr->micro_code(instr->micro_code_size() - 1);
                if (gand2.operands[0] == call.operands[0]
                    && gand2.operands[2]->space
                           == AbstractAddressSpace::Constant
                    && modular_add(gand2.operands[2]->addr(),
                                   static_cast<std::uint64_t>(0x2),
                                   gand2.operands[2]->size * 8)
                           == 0
                    && cp.operands[1] == neq.operands[0]
                    && neq.operands[1] == gand1.operands[0]
                    && neq.operands[2]->space == AbstractAddressSpace::Constant
                    && neq.operands[2]->addr() == 0
                    && gand1.operands[2]->space
                           == AbstractAddressSpace::Constant
                    && gand1.operands[2]->addr() == 1)
                {
                    const_cast<const AbstractLocation *&>(call.operands[0]) =
                        gand2.operands[1];
                    const_cast<MicroOp &>(gand2.op) = MicroOp::NOP;
                    const_cast<std::remove_cvref_t<decltype(gand2.operands)> &>(
                        gand2.operands)
                        .clear();
                    const_cast<MicroOp &>(cp.op) = MicroOp::NOP;
                    const_cast<std::remove_cvref_t<decltype(cp.operands)> &>(
                        cp.operands)
                        .clear();
                    const_cast<MicroOp &>(neq.op) = MicroOp::NOP;
                    const_cast<std::remove_cvref_t<decltype(neq.operands)> &>(
                        neq.operands)
                        .clear();
                    const_cast<MicroOp &>(gand1.op) = MicroOp::NOP;
                    const_cast<std::remove_cvref_t<decltype(gand1.operands)> &>(
                        gand1.operands)
                        .clear();
                }
            }
            else if (instr->micro_code_size() > 2
                     && instr->micro_code(instr->micro_code_size() - 3)->op
                            == MicroOp::G_COPY
                     && instr->micro_code(instr->micro_code_size() - 2)->op
                            == MicroOp::G_COPY
                     && instr->micro_code(instr->micro_code_size() - 1)->op
                            == MicroOp::CALL)
            {
                // lr = INT_OR a, 1
                // ISAModeSwitch = COPY 1
                // TB = COPY ISAModeSwitch
                // CALL func
                MicroCode &cp_isa =
                    *instr->micro_code(instr->micro_code_size() - 3);
                MicroCode &cp_tb =
                    *instr->micro_code(instr->micro_code_size() - 2);
                MicroCode &call =
                    *instr->micro_code(instr->micro_code_size() - 1);
                if (cp_isa.operands[1]->space == AbstractAddressSpace::Constant
                    && cp_isa.operands[1]->addr() == 1
                    && cp_isa.operands[0] == cp_tb.operands[1]
                    && cp_tb.operands[0]->space
                           == AbstractAddressSpace::Register
                    && cp_tb.operands[0]->addr() == 0x69  // TB
                    && call.operands[0]->space
                           == AbstractAddressSpace::Constant)
                {
                    const_cast<AbstractLocation *&>(call.operands[0]) =
                        pool.add_aloc(AbstractAddressSpace::Constant,
                                      img.address_size,
                                      call.operands[0]->addr() | 1,
                                      "");
                    const_cast<MicroOp &>(cp_tb.op) = MicroOp::NOP;
                    const_cast<std::remove_cvref_t<decltype(cp_tb.operands)> &>(
                        cp_tb.operands)
                        .clear();
                    const_cast<MicroOp &>(cp_isa.op) = MicroOp::NOP;
                    const_cast<std::remove_cvref_t<decltype(cp_isa.operands)> &>(
                        cp_isa.operands)
                        .clear();
                }
            }
            else if (instr->micro_code_size() > 5
                     && instr->micro_code(instr->micro_code_size() - 6)->op
                            == MicroOp::G_AND
                     && instr->micro_code(instr->micro_code_size() - 5)->op
                            == MicroOp::G_NEQUAL
                     && instr->micro_code(instr->micro_code_size() - 4)->op
                            == MicroOp::G_COPY
                     && instr->micro_code(instr->micro_code_size() - 3)->op
                            == MicroOp::G_AND
                     && instr->micro_code(instr->micro_code_size() - 2)->op
                            == MicroOp::G_OR
                     && instr->micro_code(instr->micro_code_size() - 1)->op
                            == MicroOp::CALL)
            {
                // a = INT_AND rX, 1
                // ISAModeSwitch = INT_NOTEQUAL a, 0
                // TB = COPY ISAModeSwitch
                // pc = INT_AND rX, 0xfffffffe
                // lr = INT_OR xxx
                // CALLIND pc
                MicroCode &gand1 =
                    *instr->micro_code(instr->micro_code_size() - 6);
                MicroCode &neq =
                    *instr->micro_code(instr->micro_code_size() - 5);
                MicroCode &cp =
                    *instr->micro_code(instr->micro_code_size() - 4);
                MicroCode &gand2 =
                    *instr->micro_code(instr->micro_code_size() - 3);
                MicroCode &call =
                    *instr->micro_code(instr->micro_code_size() - 1);
                if (gand2.operands[0] == call.operands[0]
                    && gand2.operands[2]->space
                           == AbstractAddressSpace::Constant
                    && modular_add(gand2.operands[2]->addr(),
                                   static_cast<std::uint64_t>(0x2),
                                   gand2.operands[2]->size * 8)
                           == 0
                    && cp.operands[1] == neq.operands[0]
                    && neq.operands[1] == gand1.operands[0]
                    && neq.operands[2]->space == AbstractAddressSpace::Constant
                    && neq.operands[2]->addr() == 0
                    && gand1.operands[2]->space
                           == AbstractAddressSpace::Constant
                    && gand1.operands[2]->addr() == 1)
                {
                    const_cast<const AbstractLocation *&>(call.operands[0]) =
                        gand2.operands[1];
                    const_cast<MicroOp &>(gand2.op) = MicroOp::NOP;
                    const_cast<std::remove_cvref_t<decltype(gand2.operands)> &>(
                        gand2.operands)
                        .clear();
                    const_cast<MicroOp &>(cp.op) = MicroOp::NOP;
                    const_cast<std::remove_cvref_t<decltype(cp.operands)> &>(
                        cp.operands)
                        .clear();
                    const_cast<MicroOp &>(neq.op) = MicroOp::NOP;
                    const_cast<std::remove_cvref_t<decltype(neq.operands)> &>(
                        neq.operands)
                        .clear();
                    const_cast<MicroOp &>(gand1.op) = MicroOp::NOP;
                    const_cast<std::remove_cvref_t<decltype(gand1.operands)> &>(
                        gand1.operands)
                        .clear();
                }
            }
        }
        // postprocess hacks end
    }
    catch (const LowlevelError &err)
    {
        throw RuntimeError(err.explain);
    }
    return instr;
}
}  // namespace amber