#ifndef AMBER_ANALYSIS_CFG_RECOVERY_INTER_CONSTANT_ANALYSIS_H
#define AMBER_ANALYSIS_CFG_RECOVERY_INTER_CONSTANT_ANALYSIS_H

#include "../../representation/program.h"
#include "../../binary_image/binary_image.h"
#include "../expression_analysis.h"

namespace amber::cfg_recovery
{
// simply recover the inter-procedural far call
class InterConstantAnalysis
{
  public:
    InterConstantAnalysis(
        std::ostream &log,
        const std::unordered_map<
            Function *,
            std::unordered_map<const AbstractLocation *,
                               std::unordered_set<std::uint64_t>>>
            &const_fn_args,
        Function *f,
        const VersionedAbstractLocation &l,
        const std::unordered_map<AbstractLocation *, std::unordered_set<std::uint64_t>>& global_vs)
        : _log(log),
          _program(*f->space->program),
          _image(*f->space->image),
          _const_fn_args(const_fn_args),
          _func(f),
          _loc(l),
          _global_values(global_vs)
    {}

  private:
    auto eval_loc(Function *func,
                  VersionedAbstractLocation loc,
                  std::unordered_set<Function *> &visited_fns)
        -> std::unordered_set<std::uint64_t>
    {
        if (visited_fns.size() > 5) return {};
        std::unordered_set<std::uint64_t> result;
        auto defsites             = ExpressionAnalysis::collect_defs(func);
        std::unique_ptr<IRExpr> e = std::make_unique<IRVariableExpr>(loc);
        ExpressionAnalysis::expand_expr(
            e,
            defsites,
            { IROp::PHI, IROp::CALL },
            {},
            std::numeric_limits<std::size_t>::max());
        ExpressionAnalysis::simplify_expr(e, nullptr, _tmp_pool);
        auto val = ExpressionAnalysis::eval_expr_global(e.get(), &_image, _global_values);
        if (val.has_value())
        {
            result.insert(*val);
            return result;
        }
        else
        {
            std::unordered_set<VersionedAbstractLocation> vars;
            std::unordered_map<VersionedAbstractLocation,
                               std::unordered_set<std::uint64_t>>
                values;
            ExpressionAnalysis::collect_vars(e.get(), vars);
            if (vars.size() != 1) return {};  // now only support 1 var
            for (const auto &v : vars)
            {
                if (v.version != 0) continue;
                for (const auto &callsite : _program.call_graph.callers(func))
                {
                    Function *caller = callsite->instr->func;
                    if (visited_fns.contains(caller)) continue;
                    visited_fns.insert(caller);
                    for (const auto &caller_v :
                         caller->cfg_partition->vertices())
                    {
                        if (!caller_v->codes().empty()
                            && caller_v->codes().back()->micro_code == callsite)
                        {
                            for (const auto &arg :
                                 caller_v->codes().back()->inputs)
                            {
                                if (arg.location == v.location)
                                {
                                    auto re =
                                        eval_loc(caller, arg, visited_fns);
                                    if (!re.empty())
                                    {
                                        if (values.contains(v))
                                        {
                                            values[v].merge(re);
                                        }
                                        else
                                        {
                                            values.insert(
                                                std::make_pair(v, re));
                                        }
                                    }
                                    break;
                                }
                            }
                            break;
                        }
                    }
                    visited_fns.erase(caller);
                }
            }
            if (vars.size() != values.size()) return {};
            for (const auto &val : values.begin()->second)
            {
                std::unordered_map<VersionedAbstractLocation, std::uint64_t>
                    model;
                model.insert(std::make_pair(values.begin()->first, val));
                auto r = ExpressionAnalysis::eval_expr(e.get(), &_image, model);
                if (r.has_value()) result.insert(*r);
            }
        }
        return result;
    }

  public:
    auto analyze() -> std::unordered_set<std::uint64_t>
    {
        std::unordered_set<Function *> visited_fns;
        auto result = eval_loc(_func, _loc, visited_fns);
        _log << "[inter constant analysis]: " << std::dec << result.size()
             << " targets found.\n";
        return result;
    }
    auto analyze_callback(Function *func, const AbstractLocation *arg)
        -> std::unordered_set<std::uint64_t>
    {
        std::unordered_set<std::uint64_t> result;
        if (_const_fn_args.contains(func))
        {
            for (const auto &par : _const_fn_args.at(func))
            {
                if (par.first == arg)
                {
                    result = par.second;
                    break;
                }
            }
        }
        _log << "[inter constant(callback) analysis]: " << std::dec
             << result.size() << " targets found.\n";
        return result;
    }

  private:
    std::ostream &_log;
    Program &_program;
    const BinaryImage &_image;
    Function *_func;
    VersionedAbstractLocation _loc;
    AbstractLocationPool _tmp_pool;

    const std::unordered_map<
        Function *,
        std::unordered_map<const AbstractLocation *,
                           std::unordered_set<std::uint64_t>>> &_const_fn_args;
    const std::unordered_map<AbstractLocation *, std::unordered_set<std::uint64_t>>& _global_values;
};
}  // namespace amber::cfg_recovery
#endif