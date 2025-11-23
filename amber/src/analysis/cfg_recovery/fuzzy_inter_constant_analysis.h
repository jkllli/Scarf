#ifndef AMBER_ANALYSIS_CFG_RECOVERY_FUZZY_INTER_CONSTANT_ANALYSIS_H
#define AMBER_ANALYSIS_CFG_RECOVERY_FUZZY_INTER_CONSTANT_ANALYSIS_H

#include "../../representation/program.h"
#include "../../binary_image/binary_image.h"
#include "../expression_analysis.h"

namespace amber::cfg_recovery
{
// recover the inter-procedural far call by fuzzy search
class FuzzyInterConstantAnalysis
{
  public:
    FuzzyInterConstantAnalysis(
        std::ostream &log,
        const std::unordered_map<
            Function *,
            std::unordered_map<const AbstractLocation *,
                               std::unordered_set<std::uint64_t>>>
            &const_fn_args,
        Namespace *space)
        : _log(log),
          _program(*space->program),
          _image(*space->image),
          _const_fn_args(const_fn_args)
    {}

  private:
    auto expand_loc(
        Function *func,
        const std::unordered_map<VersionedAbstractLocation, IRCode *> &defsites,
        VersionedAbstractLocation loc) -> std::unique_ptr<IRExpr>
    {
        std::unique_ptr<IRExpr> e = std::make_unique<IRVariableExpr>(loc);
        ExpressionAnalysis::expand_expr(
            e,
            defsites,
            { IROp::PHI, IROp::CALL },
            {},
            std::numeric_limits<std::size_t>::max());
        ExpressionAnalysis::simplify_expr(e, nullptr, _tmp_pool);
        return e;
    }
    auto get_store_expr(
        Function *func,
        const std::unordered_map<VersionedAbstractLocation, IRCode *> &defsites,
        const std::unordered_map<VersionedAbstractLocation,
                                 std::vector<IRCode *>> &usesites,
        VersionedAbstractLocation loc) -> std::unique_ptr<IRExpr>
    {
        if (usesites.contains(loc) && usesites.at(loc).size() == 1
            && usesites.at(loc)[0]->op == IROp::STORE
            && usesites.at(loc)[0]->inputs[1] == loc)
        {
            std::unique_ptr<IRExpr> e = std::make_unique<IRVariableExpr>(
                usesites.at(loc)[0]->inputs[0]);
            ExpressionAnalysis::expand_expr(
                e,
                defsites,
                { IROp::PHI, IROp::CALL },
                {},
                std::numeric_limits<std::size_t>::max());
            ExpressionAnalysis::simplify_expr(e, nullptr, _tmp_pool);
            return e;
        }
        return nullptr;
    }

  public:
    auto analyze(Function *func, const VersionedAbstractLocation &loc)
        -> std::unordered_set<std::uint64_t>
    {
        std::unordered_set<std::uint64_t> result;
        auto defsites      = ExpressionAnalysis::collect_defs(func);
        auto ldr_addr_expr = expand_loc(func, defsites, loc);
        if (ldr_addr_expr->kind != IRExprKind::Operation
            || static_cast<IROperationExpr *>(ldr_addr_expr.get())->op
                   != IROp::LOAD)
            return {};
        _log << "[fuzzy inter constant analysis]:\n";
        _log << "    ldr: ";
        ldr_addr_expr->dump(_log);
        _log << '\n';
        std::size_t matched_cnt = 0;
        for (const auto &f : _const_fn_args)
        {
            auto f_defs = ExpressionAnalysis::collect_defs(f.first);
            auto f_uses = ExpressionAnalysis::collect_uses(f.first);
            for (const auto &arg : f.second)
            {
                auto str_addr_expr =
                    get_store_expr(f.first,
                                   f_defs,
                                   f_uses,
                                   VersionedAbstractLocation(0, arg.first));
                if (!str_addr_expr) continue;
                if (ExpressionAnalysis::same_constant_shape_expr(
                        static_cast<IROperationExpr *>(ldr_addr_expr.get())
                            ->operands[0]
                            .get(),
                        str_addr_expr.get()))
                {
                    matched_cnt += 1;
                    _log << "    matched str(0x" << std::hex
                              << f.first->entry_point << "): ";
                    str_addr_expr->dump(_log);
                    _log << '\n';
                    for (const auto &addr : arg.second) result.insert(addr);
                }
            }
        }
        if (matched_cnt > 1) result.clear();
        _log << std::dec << result.size() << " targets found.\n";
        return result;
    }

  private:
    std::ostream &_log;
    Program &_program;
    const BinaryImage &_image;
    AbstractLocationPool _tmp_pool;
    const std::unordered_map<
        Function *,
        std::unordered_map<const AbstractLocation *,
                           std::unordered_set<std::uint64_t>>> &_const_fn_args;
};
}  // namespace amber::cfg_recovery
#endif