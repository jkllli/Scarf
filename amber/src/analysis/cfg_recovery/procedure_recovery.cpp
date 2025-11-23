#include "procedure_recovery.h"
#include <queue>
namespace amber
{
auto ProcedureRecovery::when_find_new_function(Function *func)
    -> std::pair<bool, bool>
{
    if (_bad_fns.contains(func->entry_point)) return std::make_pair(true, true);
    if (_states.contains(func->entry_point)) return std::make_pair(true, false);
    bool paniked = try_scan_function(func);
    return std::make_pair(paniked, paniked);
}
auto ProcedureRecovery::when_find_call_return(Function *f,
                                              MicroCFG::Vertex *callsite_bb)
    -> bool
{
    MicroCFG &cfg = f->micro_cfg;
    for (const auto &succ : cfg.succs(callsite_bb))
    {
        if (cfg.edge_label(callsite_bb, succ) == MicroCFG::E_CallToReturn)
            return true;
    }
    MicroCode *callsite      = callsite_bb->micro_codes.back();
    std::size_t callsite_idx = 0;
    for (callsite_idx = 0; callsite_idx < callsite->instr->micro_code_size();
         ++callsite_idx)
    {
        if (callsite->instr->micro_code(callsite_idx) == callsite) break;
    }
    if (callsite_idx != callsite->instr->micro_code_size() - 1)
    {
        if (!(callsite_idx == 0 && callsite->instr->micro_code_size() == 2
              && callsite->instr->micro_codes().back()->op == MicroOp::BRANCH
              && callsite->instr->micro_codes().back()->operands[0]
                     == cfg_recovery::ArchitectureHints::get(
                            f->space->image->arch)
                            .lr))
            throw RuntimeError("bad tail call");
        // can only be a tail call!
        MicroCFG::Vertex *return_bb = cfg.basic_block_starts_with(
            callsite->instr->micro_code(callsite_idx + 1));
        cfg.link(callsite_bb, return_bb, MicroCFG::E_CallToReturn);
        cfg.link(return_bb, cfg.exit(), MicroCFG::E_IndirectBranch);
        return false;
    }
    else
    {
        std::uint64_t return_part = callsite->instr->fallthrough_address;
        if (!f->contains_instruction(return_part))
        {
            if (try_scan_part(_states[f->entry_point], return_part))
                return true;
        }
        MicroCFG::Vertex *return_bb = cfg.basic_block_starts_with(
            f->instruction(return_part)->micro_code(0));
        cfg.link(callsite_bb, return_bb, MicroCFG::E_CallToReturn);
        return false;
    }
}
auto ProcedureRecovery::when_find_indirect_jump_target(
    Function *f, MicroCFG::Vertex *jumpsite_bb, std::uint64_t target) -> bool
{
    MicroCFG &cfg = f->micro_cfg;
    for (const auto &succ : cfg.succs(jumpsite_bb))
    {
        if (cfg.edge_label(jumpsite_bb, succ) == MicroCFG::E_IndirectBranch
            && succ->micro_codes[0]->instr->address == target)
            return true;
    }
    MicroCode *jumpsite = jumpsite_bb->micro_codes.back();
    if (!f->contains_instruction(target))
    {
        if (try_scan_part(_states[f->entry_point], target)) return true;
    }
    MicroCFG::Vertex *target_bb =
        cfg.basic_block_starts_with(f->instruction(target)->micro_code(0));
    cfg.link(jumpsite_bb, target_bb, MicroCFG::E_IndirectBranch);
    return false;
}
auto ProcedureRecovery::inline_function(Function *caller,
                                        MicroCFG::Vertex *callsite_bb,
                                        Function *callee) -> void
{
    // make sure that the callee's cfg won't never change!
    MicroCFG &caller_cfg = caller->micro_cfg;
    MicroCFG &callee_cfg = callee->micro_cfg;
    std::unordered_map<const MicroCFG::Vertex *, MicroCFG::Vertex *> vertex_map;
    vertex_map.insert(std::make_pair(callee_cfg.entry(), callsite_bb));
    MicroCFG::Vertex *return_vertex = nullptr;
    for (const auto &succ : caller_cfg.succs(callsite_bb))
    {
        if (caller_cfg.edge_label(callsite_bb, succ)
            == MicroCFG::E_CallToReturn)
        {
            return_vertex = succ;
            break;
        }
    }
    if (return_vertex)
    {
        vertex_map.insert(std::make_pair(callee_cfg.exit(), return_vertex));
        caller_cfg.unlink(callsite_bb, return_vertex);
    }
    else
    {
        vertex_map.insert(std::make_pair(callee_cfg.exit(), nullptr));
    }
    // copy instructions
    for (const auto &instr : callee->instructions())
    {
        caller->add_instruction(std::make_unique<Instruction>(*instr));
    }
    // copy vertices
    for (const auto &v : callee_cfg.vertices())
    {
        if (v->type == MicroCFG::V_BasicBlock)
        {
            MicroCFG::Vertex *u     = caller_cfg.add_basic_block();
            std::size_t c_idx       = 0;
            Instruction *c_instr    = nullptr;
            Instruction *cc_instr   = nullptr;
            std::size_t c_instr_idx = 0;
            while (c_idx != v->micro_codes.size())
            {
                if (c_instr == v->micro_codes[c_idx]->instr)
                {
                    ++c_instr_idx;
                }
                else
                {
                    c_instr  = v->micro_codes[c_idx]->instr;
                    cc_instr = caller->instruction(c_instr->address);
                    while (c_instr_idx != c_instr->micro_code_size())
                    {
                        if (c_instr->micro_code(c_instr_idx)
                            == v->micro_codes[c_idx])
                            break;
                    }
                }
                u->micro_codes.push_back(cc_instr->micro_code(c_instr_idx));
                ++c_idx;
            }
            vertex_map.insert(std::make_pair(v, u));
        }
    }
    // copy edges
    for (const auto &v : callee_cfg.vertices())
    {
        MicroCFG::Vertex *caller_v = vertex_map[v];
        for (const auto &succ : callee_cfg.succs(v))
        {
            MicroCFG::Vertex *caller_succ = vertex_map[succ];
            if (caller_succ)
            {
                caller_cfg.link(caller_v,
                                caller_succ,
                                callee_cfg.edge_label(
                                    const_cast<MicroCFG::Vertex *>(v), succ));
            }
        }
    }
    const_cast<MicroOp &>(callsite_bb->micro_codes.back()->op) =
        MicroOp::BRANCH;  // change the origin opcode
}

auto ProcedureRecovery::try_scan_instruction(
    FunctionState &state,
    std::uint64_t addr,
    std::unordered_set<MicroCFG::Vertex *> part_bbs,
    MicroCFG::Vertex *entry)
    -> std::pair<bool, std::unordered_set<MicroCFG::Vertex *>>
{
    if (state.bad_instrs.contains(addr))
        return std::make_pair(true, std::unordered_set<MicroCFG::Vertex *>());
    if (state.func->contains_instruction(addr))
        return std::make_pair(
            false,
            std::unordered_set<MicroCFG::Vertex *>());  // already scanned
    auto r_instr =
        _space.program->disas->disassemble_at(*_space.image, _pool, addr);
    Instruction *instr = r_instr.get();
    if (!r_instr)
    {
        state.bad_instrs.insert(addr);
        return std::make_pair(true, std::unordered_set<MicroCFG::Vertex *>());
    }
    state.func->add_instruction(std::move(r_instr));
    // do some patch
    if (instr->micro_code_size() == 1
        && instr->micro_code(0)->op == MicroOp::BRANCH
        && instr->micro_code(0)->operands[0]->space
               == AbstractAddressSpace::Constant)
    {
        const auto &c = instr->micro_code(0);
        /*
            * FK PLT
            */
        if (state.func->space->contains_function(c->operands[0]->addr())
            && state.func->space->function(c->operands[0]->addr())->intrinsic)
        {
            const_cast<MicroOp &>(c->op) = MicroOp::CALL;
            instr->add_micro_code(MicroOp::BRANCH,
                                  cfg_recovery::ArchitectureHints::get(
                                      state.func->space->image->arch)
                                      .lr);
        }
    }
    MicroCFG &cfg = state.func->micro_cfg;
    // since we allow the intra-instruction jump, we need to find all basic blocks inside the instruction
    std::vector<std::size_t> guards = { instr->micro_code_size() };
    for (std::size_t i = 0; i < instr->micro_code_size(); ++i)
    {
        const auto &c = instr->micro_code(i);
        if (c->op == MicroOp::BRANCH
            && c->operands[0]->space == AbstractAddressSpace::Label)
        {
            guards.push_back(c->operands[0]->addr());
        }
        else if (c->op == MicroOp::CBRANCH)
        {
            if (c->operands[1]->space == AbstractAddressSpace::Label)
                guards.push_back(c->operands[1]->addr());
            if (c->operands[2]->space == AbstractAddressSpace::Label)
                guards.push_back(c->operands[2]->addr());
        }
        else if (c->op == MicroOp::CALL)
        {
            guards.push_back(i + 1);
        }
    }
    std::sort(guards.begin(), guards.end());
    guards.erase(std::unique(guards.begin(), guards.end()), guards.end());
    // generate basic blocks
    std::vector<MicroCFG::Vertex *> bbs = { entry };
    std::unordered_map<std::size_t, MicroCFG::Vertex *> bb_map;
    bb_map.insert(std::make_pair(0, entry));
    for (std::size_t i = 0; i < guards[0]; ++i)
        entry->micro_codes.push_back(instr->micro_code(i));
    for (std::size_t i = 1, sz = guards.size(); i < sz; ++i)
    {
        MicroCFG::Vertex *bb = cfg.add_basic_block();
        part_bbs.insert(bb);
        for (std::size_t j = guards[i - 1]; j < guards[i]; ++j)
            bb->micro_codes.push_back(instr->micro_code(j));
        bbs.push_back(bb);
        bb_map.insert(std::make_pair(guards[i - 1], bb));
    }
    std::unordered_set<MicroCFG::Vertex *> exits;
    // generate edges (intra)
    for (const auto &bb : bbs)
    {
        const auto &terminator = bb->micro_codes.back();
        if (terminator->op == MicroOp::BRANCH)
        {
            if (terminator->operands[0]->space == AbstractAddressSpace::Label)
                cfg.link(bb,
                         bb_map[terminator->operands[0]->addr()],
                         MicroCFG::E_Branch);
            else
            {
                exits.insert(bb);
            }
        }
        else if (terminator->op == MicroOp::CBRANCH)
        {
            if (terminator->operands[1]->space == AbstractAddressSpace::Label)
                cfg.link(bb,
                         bb_map[terminator->operands[1]->addr()],
                         MicroCFG::E_Branch | MicroCFG::E_CondTrue);
            else
            {
                exits.insert(bb);
            }
            if (terminator->operands[2]->space == AbstractAddressSpace::Label)
                cfg.link(bb,
                         bb_map[terminator->operands[2]->addr()],
                         MicroCFG::E_Branch | MicroCFG::E_CondFalse);
            else
            {
                exits.insert(bb);
            }
        }
        else if (terminator->op == MicroOp::CALL)
        {
            // do nothing
        }
        else if (terminator->op == MicroOp::TRAP)
        {
            // do nothing
        }
        else
        {
            std::size_t idx = 0;
            for (; idx < instr->micro_code_size(); ++idx)
                if (terminator == instr->micro_code(idx)) break;
            if (idx != instr->micro_code_size() - 1)
                cfg.link(bb, bb_map[idx + 1], MicroCFG::E_Fallthrough);
        }
    }
    exits.insert(bbs.back());
    return std::make_pair(false, exits);
}
auto ProcedureRecovery::scan_part(FunctionState &state,
                                  std::uint64_t part_entry)
    -> std::pair<bool, std::unordered_set<MicroCFG::Vertex *>>
{
    // BFS on part, DFS on callees
    MicroCFG &cfg = state.func->micro_cfg;
    std::unordered_set<MicroCFG::Vertex *> part_bbs;
    std::queue<MicroCFG::Vertex *> queue;
    MicroCFG::Vertex *part_entry_bb = cfg.add_basic_block();
    part_bbs.insert(part_entry_bb);

    bool instr_paniked = false;
    std::unordered_set<MicroCFG::Vertex *> instr_exits;
    std::tie(instr_paniked, instr_exits) =
        try_scan_instruction(state, part_entry, part_bbs, part_entry_bb);
    if (instr_paniked || instr_exits.empty())
        return std::make_pair(true, part_bbs);
    for (const auto &exit : instr_exits) queue.push(exit);

    auto process_link =
        [&](MicroCFG::Vertex *bb,
            std::uint64_t target,
            std::underlying_type_t<MicroCFG::EdgeLabel> lb) -> bool {
        if (state.func->contains_instruction(target))
        {
            // this target belongs to another part, just link it
            cfg.link(bb,
                     cfg.basic_block_starts_with(
                         state.func->instruction(target)->micro_code(0)),
                     lb);
            return false;
        }
        MicroCFG::Vertex *target_bb = cfg.add_basic_block();
        part_bbs.insert(target_bb);
        std::tie(instr_paniked, instr_exits) =
            try_scan_instruction(state, target, part_bbs, target_bb);
        if (instr_paniked || instr_exits.empty())
        {
            return true;
        }
        cfg.link(bb, target_bb, lb);
        for (const auto &exit : instr_exits) queue.push(exit);
        return false;
    };
    while (!queue.empty())
    {
        MicroCFG::Vertex *bb = queue.front();
        queue.pop();

        MicroCode *terminator = bb->micro_codes.back();
        if (terminator->op == MicroOp::BRANCH)
        {
            if (terminator->operands[0]->space
                == AbstractAddressSpace::Constant)
            {
                if (process_link(bb,
                                 terminator->operands[0]->addr(),
                                 MicroCFG::E_Branch))
                    return std::make_pair(true, part_bbs);
            }
        }
        else if (terminator->op == MicroOp::CBRANCH)
        {
            if (terminator->operands[1]->space
                == AbstractAddressSpace::Constant)
            {
                if (process_link(bb,
                                 terminator->operands[1]->addr(),
                                 MicroCFG::E_Branch | MicroCFG::E_CondTrue))
                    return std::make_pair(true, part_bbs);
            }
            if (terminator->operands[2]->space
                == AbstractAddressSpace::Constant)
            {
                if (process_link(bb,
                                 terminator->operands[2]->addr(),
                                 MicroCFG::E_Branch | MicroCFG::E_CondFalse))
                    return std::make_pair(true, part_bbs);
            }
        }
        else if (terminator->op == MicroOp::CALL
                 || terminator->op == MicroOp::TRAP)
        {
            // do nothing
        }
        else
        {
            if (process_link(bb,
                             terminator->instr->fallthrough_address,
                             MicroCFG::E_Fallthrough))
                return std::make_pair(true, part_bbs);
        }
    }
    return std::make_pair(false, part_bbs);
}
auto ProcedureRecovery::revoke_part(
    FunctionState &state, std::unordered_set<MicroCFG::Vertex *> part_bbs)
{
    MicroCFG &cfg = state.func->micro_cfg;
    std::unordered_set<Instruction *> revoked_instrs;
    for (const auto &bb : part_bbs)
    {
        for (const auto &c : bb->micro_codes) revoked_instrs.insert(c->instr);
        cfg.remove_basic_block(bb);
    }
    for (const auto &instr : revoked_instrs)
    {
        state.func->remove_instruction(instr->address);
    }
}
auto ProcedureRecovery::try_scan_part(FunctionState &state,
                                      std::uint64_t part_entry) -> bool
{
    if (state.bad_instrs.contains(part_entry))
        return true;  // already panicked, once again
    if (state.func->contains_instruction(part_entry))
        return false;  // already scanned
    auto result = scan_part(state, part_entry);
    if (result.first)
    {
        revoke_part(state, result.second);
        return true;
    }
    return false;
}
auto ProcedureRecovery::scan_function(Function *func) -> bool
{
    _states.insert(std::make_pair(func->entry_point, FunctionState(func)));
    FunctionState &state = _states.at(func->entry_point);
    MicroCFG &cfg        = func->micro_cfg;
    if (try_scan_part(state, func->entry_point))
    {
        return true;  // a broken function
    }
    else
    {
        cfg.link(cfg.entry(),
                 cfg.basic_block_starts_with(
                     state.func->instruction(func->entry_point)->micro_code(0)),
                 MicroCFG::E_Fallthrough);
        return false;
    }
}
auto ProcedureRecovery::revoke_function(Function *func) -> void
{
    _states.erase(func->entry_point);
    _bad_fns.insert(func->entry_point);
}
auto ProcedureRecovery::try_scan_function(Function *func) -> bool
{
    if (_bad_fns.contains(func->entry_point))
        return true;  // already panicked, once again
    if (_states.contains(func->entry_point)) return false;  // already scanned
    if (scan_function(func))
    {
        // panic, revoke the function
        revoke_function(func);
        return true;
    }
    return false;
}
}  // namespace amber