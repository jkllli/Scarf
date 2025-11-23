#include "ir.h"
#include <unordered_map>
#include <string_view>
#include <sstream>
namespace amber
{
static std::unordered_map<IROp, std::string_view> op2str = {
    { IROp::MACHINE, "mach" },   { IROp::LOAD, "ldr" },
    { IROp::STORE, "str" },      { IROp::GOTO, "goto" },
    { IROp::CONDGOTO, "cgoto" }, { IROp::CALL, "call" },
    { IROp::TRAP, "trap" },      { IROp::ASSIGN, "assign" },
    { IROp::INEG, "ineg" },      { IROp::NOT, "not" },
    { IROp::BNOT, "bnot" },      { IROp::IADD, "iadd" },
    { IROp::ISUB, "isub" },      { IROp::IMUL, "imul" },
    { IROp::ISDIV, "isdiv" },    { IROp::IUDIV, "iudiv" },
    { IROp::ISREM, "isrem" },    { IROp::IUREM, "iurem" },
    { IROp::AND, "and" },        { IROp::BAND, "band" },
    { IROp::OR, "or" },          { IROp::BOR, "bor" },
    { IROp::XOR, "xor" },        { IROp::BXOR, "bxor" },
    { IROp::LSL, "lsl" },        { IROp::LSR, "lsr" },
    { IROp::ASR, "asr" },        { IROp::CONCAT, "concat" },
    { IROp::EQ, "eq" },          { IROp::NEQ, "neq" },
    { IROp::ISLT, "islt" },      { IROp::ILT, "ilt" },
    { IROp::ISLEQ, "isleq" },    { IROp::ILEQ, "ileq" },
    { IROp::ICARRY, "icarry" },  { IROp::IADDOV, "iaddov" },
    { IROp::ISUBOV, "isubov" },  { IROp::IZEXT, "izext" },
    { IROp::ISEXT, "isext" },    { IROp::SUBPART, "subpart" },
    { IROp::RET, "ret" },        { IROp::PHI, "phi" }
};
auto operator<<(std::ostream &os, const IRCode &c) -> std::ostream &
{
    switch (c.op)
    {
    case IROp::MACHINE: os << op2str[c.op]; break;
    case IROp::LOAD: os << c.outputs[0] << " := *" << c.inputs[0]; break;
    case IROp::STORE: os << "*" << c.inputs[0] << " := " << c.inputs[1]; break;
    case IROp::GOTO:
        os << op2str[c.op] << " "
           << (c.inputs[0].location->space == AbstractAddressSpace::Register
                       || c.inputs[0].location->space
                              == AbstractAddressSpace::Temporary
                   ? "*"
                   : "")
           << c.inputs[0];
        break;
    case IROp::CONDGOTO:
        os << op2str[c.op] << " " << c.inputs[0] << "? "
           << (c.inputs[1].location->space == AbstractAddressSpace::Register
                   ? "*"
                   : "")
           << c.inputs[1] << " <> "
           << (c.inputs[2].location->space == AbstractAddressSpace::Register
                   ? "*"
                   : "")
           << c.inputs[2];
        break;
    case IROp::CALL: {
        for (std::size_t i = 0; i < c.outputs.size(); ++i)
        {
            os << c.outputs[i];
            if (i != c.outputs.size() - 1) os << ", ";
        }
        os << " := " << op2str[c.op] << " "
           << (c.inputs[0].location->space == AbstractAddressSpace::Register
                   ? "*"
                   : "") << c.inputs[0];
        os << "(";
        for (std::size_t i = 1; i < c.inputs.size(); ++i)
        {
            os << c.inputs[i];
            if (i != c.inputs.size() - 1) os << ", ";
        }
        os << ")";
    }
    break;
    case IROp::TRAP: os << op2str[c.op] << " " << c.inputs[0]; break;
    case IROp::ASSIGN: os << c.outputs[0] << " := " << c.inputs[0]; break;
    case IROp::INEG: os << c.outputs[0] << " := -" << c.inputs[0]; break;
    case IROp::NOT: os << c.outputs[0] << " := ~" << c.inputs[0]; break;
    case IROp::BNOT: os << c.outputs[0] << " := !" << c.inputs[0]; break;
    case IROp::IADD:
        os << c.outputs[0] << " := " << c.inputs[0] << " + " << c.inputs[1];
        break;
    case IROp::ISUB:
        os << c.outputs[0] << " := " << c.inputs[0] << " - " << c.inputs[1];
        break;
    case IROp::IMUL:
        os << c.outputs[0] << " := " << c.inputs[0] << " * " << c.inputs[1];
        break;
    case IROp::ISDIV:
        os << c.outputs[0] << " := " << c.inputs[0] << " s/ " << c.inputs[1];
        break;
    case IROp::IUDIV:
        os << c.outputs[0] << " := " << c.inputs[0] << " u/ " << c.inputs[1];
        break;
    case IROp::ISREM:
        os << c.outputs[0] << " := " << c.inputs[0] << " s% " << c.inputs[1];
        break;
    case IROp::IUREM:
        os << c.outputs[0] << " := " << c.inputs[0] << " u% " << c.inputs[1];
        break;
    case IROp::AND:
        os << c.outputs[0] << " := " << c.inputs[0] << " & " << c.inputs[1];
        break;
    case IROp::BAND:
        os << c.outputs[0] << " := " << c.inputs[0] << " && " << c.inputs[1];
        break;
    case IROp::OR:
        os << c.outputs[0] << " := " << c.inputs[0] << " | " << c.inputs[1];
        break;
    case IROp::BOR:
        os << c.outputs[0] << " := " << c.inputs[0] << " || " << c.inputs[1];
        break;
    case IROp::XOR:
        os << c.outputs[0] << " := " << c.inputs[0] << " ^ " << c.inputs[1];
        break;
    case IROp::BXOR:
        os << c.outputs[0] << " := " << c.inputs[0] << " ^^ " << c.inputs[1];
        break;
    case IROp::LSL:
        os << c.outputs[0] << " := " << c.inputs[0] << " << " << c.inputs[1];
        break;
    case IROp::LSR:
        os << c.outputs[0] << " := " << c.inputs[0] << " u>> " << c.inputs[1];
        break;
    case IROp::ASR:
        os << c.outputs[0] << " := " << c.inputs[0] << " s>> " << c.inputs[1];
        break;
    case IROp::CONCAT:
        os << c.outputs[0] << " := " << c.inputs[0] << " concat "
           << c.inputs[1];
        break;
    case IROp::EQ:
        os << c.outputs[0] << " := " << c.inputs[0] << " == " << c.inputs[1];
        break;
    case IROp::NEQ:
        os << c.outputs[0] << " := " << c.inputs[0] << " != " << c.inputs[1];
        break;
    case IROp::ISLT:
        os << c.outputs[0] << " := " << c.inputs[0] << " s< " << c.inputs[1];
        break;
    case IROp::ILT:
        os << c.outputs[0] << " := " << c.inputs[0] << " < " << c.inputs[1];
        break;
    case IROp::ISLEQ:
        os << c.outputs[0] << " := " << c.inputs[0] << " s<= " << c.inputs[1];
        break;
    case IROp::ILEQ:
        os << c.outputs[0] << " := " << c.inputs[0] << " <= " << c.inputs[1];
        break;
    case IROp::ICARRY:
        os << c.outputs[0] << " := " << c.inputs[0] << " icarry "
           << c.inputs[1];
        break;
    case IROp::IADDOV:
        os << c.outputs[0] << " := " << c.inputs[0] << " iaddov "
           << c.inputs[1];
        break;
    case IROp::ISUBOV:
        os << c.outputs[0] << " := " << c.inputs[0] << " isubov "
           << c.inputs[1];
        break;
    case IROp::IZEXT: os << c.outputs[0] << " := (zext)" << c.inputs[0]; break;
    case IROp::ISEXT: os << c.outputs[0] << " := (sext)" << c.inputs[0]; break;
    case IROp::SUBPART:
        os << c.outputs[0] << " := " << c.inputs[0] << "[" << c.inputs[1] << ":"
           << c.inputs[2] << "]";
        break;
    case IROp::RET:
    case IROp::PHI: {
        for (std::size_t i = 0; i < c.outputs.size(); ++i)
        {
            os << c.outputs[i];
            if (i != c.outputs.size() - 1) os << ", ";
        }
        if (c.outputs.size() != 0) os << " := ";
        os << op2str[c.op] << " (";
        for (std::size_t i = 0; i < c.inputs.size(); ++i)
        {
            os << c.inputs[i];
            if (i != c.inputs.size() - 1) os << ", ";
        }
        os << ")";
    }
    break;
    }
    return os;
}
}  // namespace amber