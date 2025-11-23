#ifndef AMBER_ANALYSIS_PROCEDURE_RECOVERY_H
#define AMBER_ANALYSIS_PROCEDURE_RECOVERY_H

#include "../../representation/program.h"
#include "arch_hints.h"
#include <unordered_set>
#include <vector>

namespace amber
{
// namespace-local
class ProcedureRecovery
{
    // recover the micro CFG:
    // this is event-driven
    // we recover the intra-procedural CFG by parts, the boundaries of a part are: entry point, indirect branch and call

    struct FunctionState
    {
        FunctionState(Function *f = nullptr) : func(f) {}

        Function *func;
        std::unordered_set<std::uint64_t> bad_instrs;
    };

  public:
    ProcedureRecovery(Namespace &space, AbstractLocationPool &pool)
        : _space(space), _pool(pool)
    {}

    auto space() { return &_space; }

    auto when_find_new_function(Function *func)
        -> std::pair<bool, bool>;  // stalled, paniked
    auto when_find_call_return(Function *f, MicroCFG::Vertex *callsite_bb)
        -> bool;
    auto when_find_indirect_jump_target(Function *f,
                                        MicroCFG::Vertex *jumpsite_bb,
                                        std::uint64_t target) -> bool;
    auto inline_function(Function *caller,
                         MicroCFG::Vertex *callsite_bb,
                         Function *callee) -> void;

  private:
    auto try_scan_instruction(FunctionState &state,
                              std::uint64_t addr,
                              std::unordered_set<MicroCFG::Vertex *> part_bbs,
                              MicroCFG::Vertex *entry)
        -> std::pair<bool, std::unordered_set<MicroCFG::Vertex *>>;
    auto scan_part(FunctionState &state, std::uint64_t part_entry)
        -> std::pair<bool, std::unordered_set<MicroCFG::Vertex *>>;
    auto revoke_part(FunctionState &state,
                     std::unordered_set<MicroCFG::Vertex *> part_bbs);
    auto try_scan_part(FunctionState &state, std::uint64_t part_entry) -> bool;
    auto scan_function(Function *func) -> bool;
    auto revoke_function(Function *func) -> void;
    auto try_scan_function(Function *func) -> bool;

  private:
    Namespace &_space;
    AbstractLocationPool &_pool;
    std::unordered_map<std::uint64_t, FunctionState> _states;
    std::unordered_set<std::uint64_t> _bad_fns;
};
}  // namespace amber
#endif