#ifndef AMBER_ANALYSIS_CFG_RECOVERY_INTRA_VALUE_ANALYSIS_H
#define AMBER_ANALYSIS_CFG_RECOVERY_INTRA_VALUE_ANALYSIS_H

#include "../value_set_analysis.h"
#include "../../domain/strided_wrapped_interval_domain.h"
#include "../../view/flow_sensitivity.h"
#include "../../environment/hash_table_environment.h"
#include "../../representation/program.h"
#include "memory_access_table.h"

namespace amber::cfg_recovery
{
// recover the memory layout (global, stack, heap(if we have an intrinsic malloc function)), intra-procedural
class IntraValueAnalysis
    : public ValueSetAnalysis<FlowSensitivityView<CFG::Vertex *>,
                              HashTableEnvironment,
                              StridedWrappedIntervalDomain>
{
  public:
    using base_type = ValueSetAnalysis<FlowSensitivityView<CFG::Vertex *>,
                                       HashTableEnvironment,
                                       StridedWrappedIntervalDomain>;
    using base_type::environment;
    using value_set_type   = typename base_type::value_set_type;
    using value_type       = typename base_type::value_type;
    using edge_type        = typename base_type::edge_type;
    using view_type        = typename base_type::view_type;
    using environment_type = typename base_type::environment_type;
    static constexpr std::uint64_t concrete_sp = 0x80000000;

  public:
    IntraValueAnalysis(
        std::ostream &log,
        MemoryAccessTable &mm_tb,
        std::unordered_map<
            Function *,
            std::unordered_map<const AbstractLocation *,
                               std::unordered_set<std::uint64_t>>>
            &const_fn_args_tb,
        Function *func,
        AbstractLocation *sp,
        std::unordered_map<AbstractLocation *,
                           std::unordered_set<std::uint64_t>> &global_v)
        : base_type(log, *func->space->program),
          mm_table(mm_tb),
          const_fn_args(const_fn_args_tb),
          _func(func),
          _sp(sp),
          sp_offset(StridedWrappedIntervalDomain::create_bottom(sp->size * 8)),
          global_values(global_v)
    {}

  private:
    virtual auto find_memory_access(const IRCode &c,
                                    const std::vector<AbstractLocation *> &m)
        -> void override
    {
        mm_table.update(std::addressof(c), m);
    }
    virtual auto memory_store(const std::vector<AbstractLocation *> &m,
                              const value_set_type &vs) -> void override
    {
        if (vs.global().cardinality() == 1)
        {
            for (auto &loc : m)
            {
                if (loc->pool != &_program.aloc_pool) continue;
                if (!global_values.contains(loc))
                {
                    std::unordered_set<std::uint64_t> v;
                    v.insert(vs.global().lower_bound());
                    global_values.insert(std::make_pair(loc, v));
                }
                else
                    global_values.at(loc).insert(vs.global().lower_bound());
            }
        }
    }
    virtual auto find_indirect_jump_target(const IRCode &c,
                                           const value_set_type &vs)
        -> void override
    {
        if (vs.global().cardinality() == 1)
        {
            indirect_targets[std::addressof(c)].insert(
                vs.global().lower_bound());
        }
    }
    virtual auto on_ret(const IRCode &c, const std::vector<value_type> &vss)
        -> void override
    {
        for (std::size_t i = 0; i < c.inputs.size(); ++i)
        {
            if (c.inputs[i].location == _sp)
            {
                if (vss[i].top() || vss[i].get<0>().top())
                    sp_offset =
                        StridedWrappedIntervalDomain::create_top(_sp->size * 8);
                else
                    sp_offset.join(vss[i].get<0>().stack());
                break;
            }
        }
    }
    virtual auto on_call_args(const IRCode &c,
                              const std::vector<value_type> &vss)
        -> void override
    {
        for (const auto &callee : _program.call_graph.callees(c.micro_code))
        {
            if (!const_fn_args.contains(callee))
                const_fn_args.emplace(
                    callee,
                    std::unordered_map<const AbstractLocation *,
                                       std::unordered_set<std::uint64_t>>());
            std::unordered_map<const AbstractLocation *,
                               std::unordered_set<std::uint64_t>> &table =
                const_fn_args[callee];
            for (std::size_t i = 0; i < vss.size(); ++i)
            {
                if (vss[i].top() || vss[i].bottom()) continue;
                if (vss[i].index() != 0) continue;
                auto vs = vss[i].get<0>();
                if (vs.top() || vs.bottom()) continue;
                if (!table.contains(c.inputs[i + 1].location))
                    table.emplace(c.inputs[i + 1].location,
                                  std::unordered_set<std::uint64_t>());
                std::unordered_set<std::uint64_t> &consts =
                    table[c.inputs[i + 1].location];
                auto g = vs.global();
                if (g.cardinality() == 1) consts.insert(g.lower_bound());
            }
        }
    }
    virtual auto initialize() -> void override
    {
        environment_type init_env;
        init_env.set(
            VersionedAbstractLocation(0, _sp),
            value_type::create_sum(value_set_type::create_stack_singleton(
                concrete_sp, _sp->size * 8, 2)));
        auto entry = _func->cfg_partition->entry();
        for (const auto &u : _program.cfg.succs(entry))
        {
            environment(view_type(entry, u)) = init_env;
        }
    }
    virtual auto entries()
        -> std::vector<std::pair<edge_type, view_type>> override
    {
        std::vector<std::pair<edge_type, view_type>> vs;
        auto entry = _func->cfg_partition->entry();
        for (const auto &u : _program.cfg.succs(entry))
        {
            for (const auto &e : succs(edge_type(entry, u)))
            {
                _edge_counts[e] = 1;
                vs.emplace_back(e, e);
            }
        }
        return vs;
    }
    virtual auto preds(const edge_type &e) -> std::vector<edge_type> override
    {
        std::vector<edge_type> es;
        for (const auto &u : _program.cfg.preds(e.origin()))
        {
            if (u->part != e.origin()->part) continue;
            es.emplace_back(u, e.origin());
        }
        return es;
    }
    virtual auto succs(const edge_type &e) -> std::vector<edge_type> override
    {
        if (!_edge_counts.contains(e)) _edge_counts[e] = 0;
        _edge_counts[e] += 1;
        if (_edge_counts[e] > 4) return {};
        std::vector<edge_type> es;
        for (const auto &u : _program.cfg.succs(e.end()))
        {
            if (u->part != e.end()->part) continue;
            es.emplace_back(e.end(), u);
        }
        if (es.empty() && e.origin() != e.end())
        {
            es.emplace_back(
                e.end(),
                e.end());  // a hack to make sure that a non-return terminal will be executed
        }
        return es;
    }
    virtual auto
        pred_views(const edge_type &b, const edge_type &e, const view_type &v)
            -> std::vector<view_type> override
    {
        return { b };
    }
    virtual auto
        succ_views(const edge_type &b, const edge_type &e, const view_type &v)
            -> std::vector<view_type> override
    {
        return { e };
    }
    virtual auto finalize() -> void override {}

  public:
    std::unordered_map<const IRCode *, std::unordered_set<std::uint64_t>>
        indirect_targets;
    MemoryAccessTable &mm_table;
    std::unordered_map<Function *,
                       std::unordered_map<const AbstractLocation *,
                                          std::unordered_set<std::uint64_t>>>
        &const_fn_args;
    StridedWrappedIntervalDomain sp_offset;
    std::unordered_map<AbstractLocation *, std::unordered_set<std::uint64_t>>
        &global_values;

  private:
    Function *_func;
    AbstractLocation *_sp;
    std::unordered_map<edge_type, std::size_t> _edge_counts;
};
}  // namespace amber::cfg_recovery
#endif