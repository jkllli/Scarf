#ifndef AMBER_ANALYSIS_CFG_RECOVERY_RETURN_VALUE_ANALYSIS_H
#define AMBER_ANALYSIS_CFG_RECOVERY_RETURN_VALUE_ANALYSIS_H

#include "../taint_analysis.h"
#include "../../representation/function.h"
#include "../../view/flow_sensitivity.h"
#include "../../environment/hash_table_environment.h"
#include "memory_access_table.h"
#include "../../disassembler/disassembler.h"

namespace amber::cfg_recovery
{
// recover return value, intra-procedural
class ReturnValueAnalysis
    : public TaintAnalysis<FlowSensitivityView<CFG::Vertex *>,
                           HashTableEnvironment>
{
  public:
    using base_type =
        TaintAnalysis<FlowSensitivityView<CFG::Vertex *>, HashTableEnvironment>;

  public:
    ReturnValueAnalysis(std::ostream &log,
                        const MemoryAccessTable &mm_tb,
                        Function *func,
                        const AbstractLocation *interest)
        : base_type(log, *func->space->program),
          _mm_table(mm_tb),
          _func(func),
          _interest(interest)
    {}

  private:
    virtual auto mm_use(const IRCode &c)
        -> std::vector<VersionedAbstractLocation>
    {
        std::vector<VersionedAbstractLocation> valocs;
        for (const auto &l : _mm_table.query(std::addressof(c)))
        {
            valocs.push_back(VersionedAbstractLocation(0, l));
        }
        return valocs;
    }
    virtual auto mm_def(const IRCode &c)
        -> std::vector<VersionedAbstractLocation>
    {
        std::vector<VersionedAbstractLocation> valocs;
        for (const auto &l : _mm_table.query(std::addressof(c)))
        {
            valocs.push_back(VersionedAbstractLocation(0, l));
        }
        return valocs;
    }

    virtual auto initialize() -> void override
    {
        environment_type init_env;
        init_env.set(VersionedAbstractLocation(0, _interest),
                     BoolDomain::create_value(true));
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
                vs.emplace_back(e, e);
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
    virtual auto finalize() -> void override
    {
        for (const auto &v : _func->cfg_partition->vertices())
        {
            if (v->codes().empty()) continue;
            IRCode *terminator = v->codes().back();
            if (terminator->op == IROp::RET)
            {
                environment_type &env =
                    environment(view_type(v, _func->cfg_partition->exit()));
                for (const auto &r : terminator->inputs)
                {
                    if (r.location == _interest)
                    {
                        if (!env.top(r)
                            && env.get(r).value() == BoolDomain::True)
                        {
                            changed = false;
                        }
                        break;
                    }
                }
            }
        }
    }

  public:
    bool changed = true;

  private:
    const MemoryAccessTable &_mm_table;
    Function *_func;
    const AbstractLocation *_interest;
};
}  // namespace amber::cfg_recovery
#endif