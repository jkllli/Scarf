#ifndef AMBER_ANALYSIS_CFG_RECOVERY_H
#define AMBER_ANALYSIS_CFG_RECOVERY_H

#include "../../representation/program.h"
#include "procedure_recovery.h"
#include "ir_lifter.h"
#include "intrinsic_return_analysis.h"
#include "handler_struct_analysis.h"
#include "intra_value_analysis.h"
#include "inter_constant_analysis.h"
#include "fuzzy_inter_constant_analysis.h"
#include "indirect_jump_analysis.h"
#include "return_analysis.h"
#include "return_value_analysis.h"
#include "../../domain/chain_domain.h"
#include "../../utility/priority_worklist.h"
#include "arch_hints.h"
#include "lib_hints.h"
#include <unordered_set>
#include <queue>
#include <vector>
#include <optional>

namespace amber
{
class CFGRecovery
{
    // recover the whole-program control-flow:
    // includes: Instruction, Function, MicroCFG, CFG, CG
    // since we assume that the targets of indirect jumps are in the function, we MUST recover the indirect targets in this phase
    // some ISA use indirect jumps as return, this make the whole thing complex
    // we also need to check function calls. this is because if a function is NO-RETURN, then the fallthrough of CALL is ILLEGAL
    // ASSUMPTIONS:
    // for call-to-return recovery:
    // an indirect call we can't determine intra-procedurally is not a no-return function (compiler should be conservative here)
    // a recursive function is not a no-return function (it will be infinitely recursive)
    // for indirect jump recovery:
    // if we can't determine a function's sp shift, we assume it 0 at callsite (0 is the most usual value)
    // HOW TO IMPROVE?
    // in general, we currently DO NOT use any inter-procedural analysis here, since they are extremely expensive before we have a good abstraction.
    // however, without inter-procedural analysis, we can't handle the effect of indirect calls easily and the cfg may incorrect
    // while, in order to give a good abstraction to do inter-procedural analysis, we have to fix the intra-procedural CFG
    // we recover the intra-procedural CFG by parts, the boundaries of a part are: indirect branch, call

    struct FunctionState
    {
        FunctionState(Function *f = nullptr) : func(f) {}

        Function *func;
        std::optional<std::int64_t> sp_offset;
        std::size_t order_wrt_call = 0;
    };

  public:
    CFGRecovery(std::ostream &log, Program &p)
        : _log(log), _program(p), _lifter(p)
    {
        for (const auto &space : p.spaces())
        {
            _proc_recoveries.insert(std::make_pair(
                space, ProcedureRecovery(*space, _program.aloc_pool)));
        }
        auto registers = p.disas->registers(*p.space(0)->image, p.aloc_pool);
        cfg_recovery::ArchitectureHints::init(p.arch, registers);
        cfg_recovery::LibraryHints::init(p.arch, registers);
    }

  private:
    auto when_find_function(Namespace *space,
                            ProcedureRecovery &proc_recovery,
                            std::uint64_t func_addr) -> Function *
    {
        Function *func = space->function(func_addr);
        if (func == nullptr)
        {
            func = _program.add_function(space, func_addr);
            _states.insert(std::make_pair(func, FunctionState(func)));
            bool stalled, paniked;
            std::tie(stalled, paniked) =
                proc_recovery.when_find_new_function(func);
            if (paniked)
            {
                _program.remove_function(space, func);
                _states.erase(func);
                func = nullptr;
            }
            if (!stalled)
            {
                _program.call_graph.add_function(func);
                _proc_change_worklist.push(func, _states[func].order_wrt_call);
            }
        }
        return func;
    }
    auto recover_procedure(Function *func) -> void
    {
        // calculate the procedure closure
        bool fixed                       = false;
        ProcedureRecovery &proc_recovery = _proc_recoveries.at(func->space);
        FunctionState &state             = _states[func];
        while (!fixed)
        {
            fixed = true;
            std::vector<MicroCFG::Vertex *> vs;
            for (const auto &v : func->micro_cfg.vertices()) vs.push_back(v);
            for (const auto &v : vs)
            {
                if (v->micro_codes.empty()) continue;
                MicroCode *terminator = v->micro_codes.back();
                if (terminator->op != MicroOp::CALL) continue;
                if (terminator->operands[0]->space
                    == AbstractAddressSpace::Constant)
                {
                    // maybe we can find a new callee
                    std::uint64_t callee_addr = terminator->operands[0]->addr();
                    // TODO relocation
                    Function *callee = when_find_function(
                        func->space, proc_recovery, callee_addr);
                    if (callee != nullptr)
                    {
                        if (callee->can_inline)
                        {
                            _program.call_graph.remove_callsite(terminator);
                            proc_recovery.inline_function(func, v, callee);
                        }
                        else
                        {
                            _program.call_graph.link(
                                terminator, callee, CallGraph::E_Direct);
                            state.order_wrt_call =
                                std::max(state.order_wrt_call,
                                         _states[callee].order_wrt_call + 1);
                        }
                    }
                }
                else
                {
                    _program.call_graph.add_callsite(terminator);
                }

                // maybe we can find a call-to-return
                if (func->micro_cfg.succ_count(v) == 0)
                {
                    for (const auto &callee :
                         _program.call_graph.callees(terminator))
                    {
                        bool not_return = true;
                        if (callee->intrinsic)
                        {
                            cfg_recovery::IntrinsicReturnAnalysis ira(
                                _log, v, callee);
                            not_return = ira.analyze();
                        }
                        else
                            not_return = callee->not_return;
                        if (!not_return)
                        {
                            fixed =
                                fixed
                                && proc_recovery.when_find_call_return(func, v);
                            break;
                        }
                    }
                }
            }
        }
    }
    auto recover_function(Function *func) -> void
    {
        using namespace cfg_recovery;

        FunctionState &state             = _states[func];
        ProcedureRecovery &proc_recovery = _proc_recoveries.at(func->space);

        // before the recovery, we need to temporarily set return_values to the universe, this is because we need to track some values in the end of function, however, if RET doesn't contain it, we can't track it.
        const_cast<std::unordered_set<const AbstractLocation *> &>(
            func->return_values) =
            ArchitectureHints::get(_program.arch).func_writable_regs;
        _dom_trees.insert_or_assign(func, _lifter.lift(func));
        MemoryAccessTable mm_table;
        IntraValueAnalysis iva(_log,
                               mm_table,
                               _const_fn_args,
                               func,
                               ArchitectureHints::get(_program.arch).sp,
                               _global_values);
        iva.analyze();
        // indirect calls/jumps
        for (const auto &ind_target : iva.indirect_targets)
        {
            MicroCFG::Vertex *ind_v = func->micro_cfg.basic_block_ends_with(
                ind_target.first->micro_code);
            std::uint64_t lsb = 0;
            if (_program.arch == Architecture::ARM)
            {
                for (const auto &m :
                     ind_target.first->micro_code->instr->micro_codes())
                {
                    if (m->op == MicroOp::G_COPY
                        && m->operands[1]->space
                               == AbstractAddressSpace::Constant
                        && m->operands[1]->addr() == 1
                        && m->operands[0]->mnemonic == "ISAModeSwitch")
                    {
                        lsb = 1;
                        break;
                    }
                }
            }
            for (const auto &target : ind_target.second)
            {
                if (target == 0) continue;  // ignore NULL
                if (ind_target.first->op == IROp::GOTO)
                {
                    /* std::uint64_t t = target;
                    if (_program.arch == Architecture::ARM)
                    {
                        t |= lsb;
                    }
                    if (!proc_recovery.when_find_indirect_jump_target(
                            func, ind_v, t))
                        _proc_change_worklist.push(func, state.order_wrt_call); */
                }
                else if (ind_target.first->op == IROp::CALL)
                {
                    // the target should come from stack, not global, since it is a direct far call
                    auto defs = ExpressionAnalysis::collect_defs(func);
                    if (!defs.contains(ind_target.first->inputs[0]))
                        break;  // skip this
                    auto def = defs.at(ind_target.first->inputs[0]);
                    if (def->op == IROp::LOAD)
                    {
                        auto locs = mm_table.query(def);
                        if (locs.empty()) break;
                        bool skip = false;
                        for (const auto &l : locs)
                        {
                            if (l->space == AbstractAddressSpace::Global)
                            {
                                skip = true;
                                break;
                            }
                        }
                        if (skip) break;
                    }
                    Function *callee =
                        when_find_function(func->space, proc_recovery, target);
                    if (callee != nullptr)
                    {
                        _program.call_graph.link(ind_target.first->micro_code,
                                                 callee,
                                                 CallGraph::E_Indirect);
                        state.order_wrt_call =
                            std::max(state.order_wrt_call,
                                     _states[callee].order_wrt_call + 1);
                    }
                }
            }
        }
        // sp
        if (iva.sp_offset.cardinality() == 1)
        {
            std::int64_t new_offset =
                iva.sp_offset.lower_bound() - iva.concrete_sp;
            if (!state.sp_offset.has_value())
                state.sp_offset = new_offset;
            else if (*state.sp_offset != new_offset)
                state.sp_offset = 0;
        }
        else if (!iva.sp_offset.bottom())
        {
            state.sp_offset = 0;
        }
        if (state.sp_offset.has_value())
            const_cast<std::int64_t &>(func->sp_offset) = *state.sp_offset;
        if (_proc_change_worklist.has(func)) return;
        // recover the RET
        ReturnAnalysis ra(
            _log, iva.mm_table, func, ArchitectureHints::get(_program.arch).lr);
        ra.analyze();
        for (const auto &r : ra.new_returns)
        {
            func->micro_cfg.link(
                func->micro_cfg.basic_block_ends_with(r->micro_code),
                func->micro_cfg.exit(),
                MicroCFG::E_IndirectBranch);
        }
        if (func->micro_cfg.pred_count(func->micro_cfg.exit()) > 0)
            const_cast<bool &>(func->not_return) = false;
        if (!ra.new_returns.empty())
            _func_change_worklist.push(func, state.order_wrt_call);
        // recover the return values
        const_cast<std::unordered_set<const AbstractLocation *> &>(
            func->return_values)
            .clear();
        if (!func->not_return)
        {
            for (const auto &reg :
                 ArchitectureHints::get(_program.arch).func_writable_regs)
            {
                ReturnValueAnalysis rva(_log, iva.mm_table, func, reg);
                rva.analyze();
                if (rva.changed)
                {
                    const_cast<std::unordered_set<const AbstractLocation *> &>(
                        func->return_values)
                        .insert(reg);
                }
            }
            if (func->sp_offset == 0)
                const_cast<std::unordered_set<const AbstractLocation *> &>(
                    func->return_values)
                    .erase(ArchitectureHints::get(_program.arch).sp);
            // patch the RET, since we temporarily use the universe before
            // patch the RETs
            for (const auto &v : func->cfg_partition->vertices())
            {
                if (v->codes().empty() || v->codes().back()->op != IROp::RET)
                    continue;
                IRCode *c = v->codes().back();
                std::vector<VersionedAbstractLocation> new_ret_vs;
                for (const auto &r : c->inputs)
                {
                    if (func->return_values.contains(r.location))
                        new_ret_vs.push_back(r);
                }
                const_cast<std::vector<VersionedAbstractLocation> &>(
                    c->inputs) = new_ret_vs;
            }
            _lifter.postprocess(func);  // re-postprocess
        }
        if (_func_change_worklist.has(func)) return;
        // solve indirect jumps
        for (const auto &v : func->cfg_partition->vertices())
        {
            if (v->codes().empty() || v->codes().back()->op != IROp::GOTO
                || _program.cfg.succ_count(v) > 1)
                continue;

            IRCode *c = v->codes().back();
            if (c->inputs[0].location->space == AbstractAddressSpace::Constant
                || c->inputs[0].location->space == AbstractAddressSpace::Label)
                continue;
            MicroCFG::Vertex *ind_v =
                func->micro_cfg.basic_block_ends_with(c->micro_code);
            _log << "[indirect jump] func 0x" << std::hex << func->entry_point
                 << " " << c->micro_code->instr->address << ":\n";
            IndirectJumpAnalysis ija(_log, v);
            auto targets = ija.analyze();
            _log << std::dec << targets.size() << " targets found.\n";
            std::uint64_t lsb = 0;
            if (_program.arch == Architecture::ARM)
            {
                for (const auto &m : c->micro_code->instr->micro_codes())
                {
                    if (m->op == MicroOp::G_COPY
                        && m->operands[1]->space
                               == AbstractAddressSpace::Constant
                        && m->operands[1]->addr() == 1
                        && m->operands[0]->mnemonic == "ISAModeSwitch")
                    {
                        lsb = 1;
                        break;
                    }
                }
            }
            for (const auto &t : targets)
            {
                if (t == 0) continue;  // drop NULL
                std::uint64_t target = t;
                if (_program.arch == Architecture::ARM)
                {
                    target |= lsb;
                }
                if (!proc_recovery.when_find_indirect_jump_target(
                        func, ind_v, target))
                    _proc_change_worklist.push(func, state.order_wrt_call);
            }
        }
    }
    auto do_recover() -> void
    {
        using namespace cfg_recovery;
        while (!_proc_change_worklist.empty() || !_func_change_worklist.empty())
        {
            while (!_proc_change_worklist.empty())
            {
                Function *func = _proc_change_worklist.front();
                _proc_change_worklist.pop();
                if (func->intrinsic) continue;
                recover_procedure(func);
                _func_change_worklist.push(func, _states[func].order_wrt_call);
            }

            while (!_func_change_worklist.empty()
                   && _proc_change_worklist.empty())
            {
                Function *func = _func_change_worklist.front();
                _func_change_worklist.pop();
                if (func->intrinsic) continue;
                if (!_proc_change_worklist.has(func))
                {
                    if (!_states.contains(func))
                        _states.insert(
                            std::make_pair(func, FunctionState(func)));
                    ProcedureRecovery &proc_recovery =
                        _proc_recoveries.at(func->space);
                    FunctionState &state = _states[func];
                    auto parameters      = func->parameters;
                    auto return_values   = func->return_values;
                    auto sp_offset       = func->sp_offset;
                    auto not_return      = func->not_return;
                    auto can_inline      = func->can_inline;
                    recover_function(func);
                    // check whether this can be inlined
                    // once a function be inlined, we never reenter it
                    // NOTE THAT: a function can be inlined iff it doesn't call any functions and it contains <= 8(a magic number here, may be parameterized?) instructions and it has only 1 part and it can't return
                    if (!_func_change_worklist.has(func)
                        && !_proc_change_worklist.has(func)
                        && _program.call_graph.callsites(func).empty()
                        && func->instruction_count() <= 8 && func->not_return)
                        const_cast<bool &>(func->can_inline) = true;
                    // propagate
                    if (can_inline != func->can_inline)
                    {
                        for (const auto &caller :
                             _program.call_graph.callers(func))
                            _proc_change_worklist.push(
                                caller->instr->func,
                                _states[caller->instr->func].order_wrt_call);
                    }
                    if (not_return != func->not_return)
                    {
                        for (const auto &caller :
                             _program.call_graph.callers(func))
                        {
                            if (!proc_recovery.when_find_call_return(
                                    caller->instr->func,
                                    caller->instr->func->micro_cfg
                                        .basic_block_ends_with(caller)))
                                _proc_change_worklist.push(
                                    caller->instr->func,
                                    _states[caller->instr->func]
                                        .order_wrt_call);
                        }
                    }
                    if (parameters != func->parameters
                        || return_values != func->return_values
                        || sp_offset != func->sp_offset)
                    {
                        for (const auto &caller :
                             _program.call_graph.callers(func))
                            _func_change_worklist.push(
                                caller->instr->func,
                                _states[caller->instr->func].order_wrt_call);
                    }
                }
            }

            if (!_proc_change_worklist.empty()
                || !_func_change_worklist.empty())
                continue;

            // global analysis
            for (const auto &func : _has_callback_fns)
            {
                std::unordered_set<std::uint64_t> callbacks;
                ProcedureRecovery &proc_recovery =
                    _proc_recoveries.at(func.first->space);
                for (const auto &callsite :
                     _program.call_graph.callers(func.first))
                {
                    Function *caller = callsite->instr->func;
                    for (const auto &caller_v :
                         caller->cfg_partition->vertices())
                    {
                        if (!caller_v->codes().empty()
                            && caller_v->codes().back()->micro_code == callsite)
                        {
                            for (const auto &arg :
                                 caller_v->codes().back()->inputs)
                            {
                                if (func.second.contains(arg.location))
                                {
                                    _log << "[indirect callback] func 0x"
                                         << std::hex << caller->entry_point
                                         << " "
                                         << caller_v->codes()
                                                .back()
                                                ->micro_code->instr->address
                                         << ":\n";
                                    InterConstantAnalysis ica(_log,
                                                              _const_fn_args,
                                                              caller,
                                                              arg,
                                                              _global_values);
                                    callbacks.merge(ica.analyze());
                                    callbacks.merge(ica.analyze_callback(
                                        func.first, arg.location));
                                }
                            }
                            break;
                        }
                    }
                }
                for (const auto &f : callbacks)
                {
                    if (f == 0) continue;  // ignore NULL
                    when_find_function(func.first->space, proc_recovery, f);
                }
            }
            for (const auto &space : _program.spaces())
            {
                ProcedureRecovery &proc_recovery = _proc_recoveries.at(space);
                for (const auto &func : space->functions())
                {
                    FunctionState &state = _states[func];
                    for (const auto &callsite :
                         _program.call_graph.callsites(func))
                    {
                        if (callsite->operands[0]->space
                            == AbstractAddressSpace::Constant)
                            continue;
                        /*if (_program.call_graph.callees(callsite).size() != 0)
                            continue;*/
                        std::unordered_set<std::uint64_t> callees;
                        CFG::Vertex *callsite_v = nullptr;
                        for (const auto &callsite_v :
                             func->cfg_partition->vertices())
                        {
                            if (!callsite_v->codes().empty()
                                && callsite_v->codes().back()->micro_code
                                       == callsite)
                            {
                                _log << "[indirect call] func 0x" << std::hex
                                     << func->entry_point << " "
                                     << callsite_v->codes()
                                            .back()
                                            ->micro_code->instr->address
                                     << ":\n";
                                if (_program.call_graph.callees(callsite).size()
                                    <= 1)
                                {
                                    HandlerStructAnalysis hsa(
                                        _log,
                                        _dom_trees,
                                        callsite_v,
                                        callsite_v->codes().back()->inputs[0]);
                                    callees.merge(hsa.analyze());
                                }
                                if (callees.empty())
                                {
                                    InterConstantAnalysis ica(
                                        _log,
                                        _const_fn_args,
                                        func,
                                        callsite_v->codes().back()->inputs[0], _global_values);
                                    callees.merge(ica.analyze());
                                }
                                if (callees.empty())
                                {
                                    FuzzyInterConstantAnalysis fica(
                                        _log, _const_fn_args, func->space);
                                    auto fica_result = fica.analyze(
                                        func,
                                        callsite_v->codes().back()->inputs[0]);
                                    for (const auto &f : fica_result)
                                    {
                                        if (f < space->functions()
                                                    .front()
                                                    ->entry_point
                                            || f > space->functions()
                                                       .back()
                                                       ->entry_point)
                                            continue;  // ignore address lower than known first function or upper than known last function
                                        callees.insert(f);
                                    }
                                }
                                break;
                            }
                        }
                        MicroCFG::Vertex *micro_v =
                            func->micro_cfg.basic_block_ends_with(callsite);
                        for (const auto &f : callees)
                        {
                            if (f == 0) continue;  // ignore NULL
                            Function *callee_f =
                                when_find_function(space, proc_recovery, f);
                            if (callee_f)
                            {
                                _program.call_graph.link(
                                    callsite, callee_f, CallGraph::E_Indirect);
                                state.order_wrt_call = std::max(
                                    state.order_wrt_call,
                                    _states[callee_f].order_wrt_call + 1);
                                if (!callee_f->not_return)
                                {
                                    if (!proc_recovery.when_find_call_return(
                                            func, micro_v))
                                        _proc_change_worklist.push(
                                            func, state.order_wrt_call);
                                }
                            }
                        }
                    }
                }
            }
            if (!_proc_change_worklist.empty()
                || !_func_change_worklist.empty())
                continue;
            // aggressive process for indirect call
            for (const auto &space : _program.spaces())
            {
                ProcedureRecovery &proc_recovery = _proc_recoveries.at(space);
                for (const auto &func : space->functions())
                {
                    FunctionState &state = _states[func];
                    for (const auto &callsite :
                         _program.call_graph.callsites(func))
                    {
                        if (callsite->operands[0]->space
                            == AbstractAddressSpace::Constant)
                            continue;
                        if (_program.call_graph.callees(callsite).empty()
                            || _program.call_graph.callees(callsite).size() > 1)
                        {
                            MicroCFG::Vertex *v =
                                func->micro_cfg.basic_block_ends_with(callsite);
                            if (!proc_recovery.when_find_call_return(func, v))
                            {
                                _proc_change_worklist.push(
                                    func, state.order_wrt_call);
                                _log << "[indirect call-return] func 0x"
                                     << std::hex << func->entry_point << " "
                                     << callsite->instr->address << "\n";
                            }
                        }
                    }
                }
            }
        }
    }

  public:
    auto add_entry(Namespace *space, std::uint64_t entry) -> void
    {
        when_find_function(space, _proc_recoveries.at(space), entry);
    }
    auto add_intrinsic_function(Namespace *space,
                                std::uint64_t entry,
                                const std::string &name) -> void
    {
        Function *func = _program.add_function(space, entry);
        const_cast<bool &>(func->intrinsic) = true;
        _program.call_graph.add_function(func);
        cfg_recovery::LibraryHints::set(_program.arch, name, func);
        auto callbacks =
            cfg_recovery::LibraryHints::callbacks(_program.arch, name);
        if (!callbacks.empty())
            _has_callback_fns.insert(std::make_pair(func, callbacks));
    }
    auto recover() { do_recover(); }

  private:
    std::ostream &_log;
    Program &_program;
    IRLifter _lifter;
    std::unordered_map<Namespace *, ProcedureRecovery> _proc_recoveries;
    PriorityWorklist<Function *> _proc_change_worklist;
    PriorityWorklist<Function *> _func_change_worklist;
    std::unordered_map<Function *, FunctionState> _states;
    std::unordered_map<Function *, std::unordered_set<const AbstractLocation *>>
        _has_callback_fns;

    // FIXME: temporarily export those fields for debugging
  public:
    std::unordered_map<Function *, CFGPartitionDomTree> _dom_trees;
    std::unordered_map<AbstractLocation *, std::unordered_set<std::uint64_t>> _global_values;
    std::unordered_map<Function *,
                       std::unordered_map<const AbstractLocation *,
                                          std::unordered_set<std::uint64_t>>>
        _const_fn_args;
};
}  // namespace amber
#endif