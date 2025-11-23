#ifndef AMBER_ANALYSIS_CFG_RECOVERY_INDIRECT_JUMP_ANALYSIS_H
#define AMBER_ANALYSIS_CFG_RECOVERY_INDIRECT_JUMP_ANALYSIS_H

#include <z3++.h>
#include "../../representation/program.h"
#include "../../representation/expression.h"
#include "../../binary_image/binary_image.h"
#include "../expression_analysis.h"
namespace amber::cfg_recovery
{
// recover the targets of indirect jumps
class IndirectJumpAnalysis
{
  public:
    IndirectJumpAnalysis(std::ostream &log, CFG::Vertex *v)
        : _log(log),
          _program(*v->part->func->space->program),
          _image(*v->part->func->space->image),
          _func(v->part->func),
          _indirect_v(v)
    {}

  private:
    auto analyze_data_dependence(
        const std::unordered_map<VersionedAbstractLocation, IRCode *> &defsites,
        const VersionedAbstractLocation &var) -> std::unique_ptr<IRExpr>
    {
        std::unique_ptr<IRExpr> e = std::make_unique<IRVariableExpr>(var);
        ExpressionAnalysis::expand_expr(
            e,
            defsites,
            { IROp::CALL, IROp::PHI, IROp::LOAD },
            {},
            std::numeric_limits<std::size_t>::max());
        return e;
    }
    auto analyze_data_dependence(
        const std::unordered_map<VersionedAbstractLocation, IRCode *> &defsites,
        const std::unordered_set<VersionedAbstractLocation> &aloc_bounds,
        const VersionedAbstractLocation &var) -> std::unique_ptr<IRExpr>
    {
        std::unique_ptr<IRExpr> e = std::make_unique<IRVariableExpr>(var);
        ExpressionAnalysis::expand_expr(
            e,
            defsites,
            { IROp::CALL, IROp::PHI },
            aloc_bounds,
            std::numeric_limits<std::size_t>::max());
        return e;
    }
    auto analyze_control_dependence(
        const std::vector<CFG::Vertex *> &path,
        const std::unordered_map<VersionedAbstractLocation, IRCode *> &defsites)
        -> std::vector<std::unique_ptr<IRExpr>>
    {
        std::vector<std::unique_ptr<IRExpr>> conds;
        for (std::size_t i = 0; i < path.size() - 1; ++i)
        {
            CFG::Vertex *v = path[i];
            CFG::Vertex *u = path[i + 1];
            auto lb        = _program.cfg.edge_label(u, v);
            if ((lb & CFG::E_CondMask) == CFG::E_CondTrue)
            {
                const IRCode *c = u->codes().back();
                if (c->op != IROp::CONDGOTO) throw RuntimeError("bad cfg");
                conds.push_back(
                    analyze_data_dependence(defsites, c->inputs[0]));
            }
            else if ((lb & CFG::E_CondMask) == CFG::E_CondFalse)
            {
                const IRCode *c = u->codes().back();
                if (c->op != IROp::CONDGOTO) throw RuntimeError("bad cfg");
                auto cond = std::make_unique<IROperationExpr>(c, IROp::BNOT);
                cond->operands.push_back(
                    analyze_data_dependence(defsites, c->inputs[0]));
                conds.push_back(std::move(cond));
            }
        }
        return conds;
    }
    auto
        get_models(const std::unordered_map<std::string,
                                            VersionedAbstractLocation> &var_map,
                   z3::solver &solver)
            -> std::vector<
                std::unordered_map<VersionedAbstractLocation, std::uint64_t>>
    {
        std::vector<
            std::unordered_map<VersionedAbstractLocation, std::uint64_t>>
            result;
        while (solver.check() == z3::sat && result.size() < 1024)
        {
            auto m = solver.get_model();
            if (m.num_consts() == 0) break;
            std::vector<std::pair<z3::expr, z3::expr>> terms;
            result.push_back({});
            for (std::size_t i = 0; i < m.num_consts(); ++i)
            {
                auto d      = m.get_const_decl(i);
                auto interp = m.get_const_interp(d);
                terms.push_back(std::make_pair(d(), interp));
                result.back().insert(std::make_pair(
                    var_map.at(d.name().str()), interp.get_numeral_uint64()));
            }
            z3::expr conj = terms[0].first != terms[0].second;
            for (std::size_t i = 1; i < terms.size(); ++i)
            {
                conj = conj && (terms[i].first != terms[i].second);
            }
            solver.add(conj);
        }
        return result;
    }
    auto is_zero_case(IROperationExpr *e) -> bool
    {
        if (e->op == IROp::BNOT)
        {
            if (e->operands[0]->kind == IRExprKind::Operation)
                return is_zero_case(
                    static_cast<IROperationExpr *>(e->operands[0].get()));
        }
        else if (e->op == IROp::EQ || e->op == IROp::NEQ)
        {
            if (e->operands[1]->kind == IRExprKind::Variable)
            {
                const AbstractLocation *aloc =
                    static_cast<IRVariableExpr *>(e->operands[1].get())
                        ->aloc.location;
                if (aloc->space == AbstractAddressSpace::Constant
                    && aloc->addr() == 0)
                    return true;
            }
        }
        return false;
    }

  public:
    auto analyze() -> std::unordered_set<std::uint64_t>
    {
        _log << "[indirect jump analysis]:\n";
        const IRCode *indirect_c = _indirect_v->codes().back();
        // we only concern about 1 path
        std::vector<CFG::Vertex *> simple_path;
        simple_path.push_back(_indirect_v);
        while (true)
        {
            CFG::Vertex *v = simple_path.back();
            if (_program.cfg.pred_count(v) != 1)
                break;
            else
            {
                simple_path.push_back(_program.cfg.preds(v).front());
            }
        }
        // analyze the control dependence
        auto defsites = ExpressionAnalysis::collect_defs(simple_path);
        std::unordered_set<VersionedAbstractLocation> path_vars;
        std::unordered_set<VersionedAbstractLocation> addr_vars;
        std::vector<std::unique_ptr<IRExpr>> path_constraints =
            analyze_control_dependence(simple_path, defsites);
        if (path_constraints.size() > 1)
            path_constraints.resize(1);  // only use the first constraint
        for (auto &e : path_constraints)
        {
            ExpressionAnalysis::simplify_expr(e, nullptr, _tmp_pool);
            ExpressionAnalysis::collect_vars(e.get(), path_vars);
            _log << "    constraint: ";
            e->dump(_log);
            _log << '\n';
        }
        // analyze the data dependence
        std::unique_ptr<IRExpr> indirect_expr =
            analyze_data_dependence(defsites, path_vars, indirect_c->inputs[0]);
        ExpressionAnalysis::simplify_expr(indirect_expr, nullptr, _tmp_pool);
        ExpressionAnalysis::collect_vars(indirect_expr.get(), addr_vars);
        _log << "    expr: ";
        indirect_expr->dump(_log);
        _log << '\n';
        if (ExpressionAnalysis::is_constant_expr(indirect_expr.get()))
        {
            auto target =
                ExpressionAnalysis::eval_expr(indirect_expr.get(), &_image, {});
            if (target.has_value())
                return { *target };
            else
                return {};
        }
        if (path_constraints.empty()) return {};  // return empty result
        for (const auto &v : addr_vars)
            if (!path_vars.contains(v))
                return {};  // addr has unconstraint variable
        // try folding the expr
        bool folded = true;
std::uint64_t dummy_aloc_addr = 0;
while (folded)
{
    folded = false;
    auto &path_expr = path_constraints.front();
    std::vector<IRExpr *> addr_leafs;
    ExpressionAnalysis::collect_leafexprs(indirect_expr.get(),
                                          addr_leafs);
    std::vector<IRExpr *> path_leafs;
    ExpressionAnalysis::collect_leafexprs(path_expr.get(),path_leafs);
    for (std::size_t i = 0; i < addr_leafs.size(); ++i)
    {
        bool this_folded = false;
        if (addr_leafs[i] == indirect_expr.get()) break;
        bool is_arithmetic = true;
        switch (static_cast<IROperationExpr*>(addr_leafs[i])->op)
        {
        case IROp::BAND:
        case IROp::BOR:
        case IROp::BXOR:
        case IROp::BNOT:
        case IROp::ILT:
        case IROp::ISLT:
        case IROp::ILEQ:
        case IROp::ISLEQ:
        case IROp::EQ:
        case IROp::NEQ: is_arithmetic = false; break;
        }
        if (!is_arithmetic) continue;
        const AbstractLocation *fold_aloc =
            static_cast<IROperationExpr *>(addr_leafs[i])
                ->code->outputs[0]
                .location;
        AbstractLocation *new_aloc =
            _tmp_pool.add_aloc(99,
                               fold_aloc->size,
                               dummy_aloc_addr,
                               fold_aloc->mnemonic);
        dummy_aloc_addr += fold_aloc->size;
        VersionedAbstractLocation new_valoc(1, new_aloc);
        for (std::size_t j = 0; j < path_leafs.size(); ++j)
        {
            if (ExpressionAnalysis::same_expr(addr_leafs[i], path_leafs[j]))
                this_folded =
                    ExpressionAnalysis::fold_expr_as_same(
                        path_expr, static_cast<IROperationExpr*>(path_leafs[j]), new_valoc)
                    || this_folded;
        }
        for (std::size_t j = i+1; j < addr_leafs.size(); ++j)
        {
            if (ExpressionAnalysis::same_expr(addr_leafs[i],
                                              addr_leafs[j]))
                this_folded =
                    ExpressionAnalysis::fold_expr_as_same(
                        indirect_expr,
                        static_cast<IROperationExpr *>(addr_leafs[j]),
                        new_valoc)
                    || this_folded;
        }
        if (this_folded)
        {
            ExpressionAnalysis::fold_expr_as_same(
                indirect_expr,
                static_cast<IROperationExpr *>(addr_leafs[i]),
                new_valoc);
            folded = true;
        }
    }
}
        _log << "    deduced expr: ";
        indirect_expr->dump(_log);
        _log << '\n';
        if (path_constraints.size() == 1
            && path_constraints[0]->kind == IRExprKind::Operation
            && is_zero_case(
                static_cast<IROperationExpr *>(path_constraints[0].get())))
        {
            return {};
        }
        // feed it to z3
        std::unordered_map<std::string, VersionedAbstractLocation> var_map;
        z3::context ctx;
        z3::solver solver(ctx);
        for (const auto &c : path_constraints)
        {
            if (c->kind == IRExprKind::Variable) continue;
            _log << "    deduced constraint: ";
            c->dump(_log);
            _log << '\n';
            try
            {
                solver.add(
                    ExpressionAnalysis::to_z3_expr(c.get(), var_map, ctx));
            }
            catch (z3::exception e)
            {
                _log << "z3 error: " << e.what() << '\n';
                return {};
            }
        }
        _log << solver;
        // substitute
        std::unordered_set<std::uint64_t> result;
        auto models = get_models(var_map, solver);
        if (models.size() < 512)
        {
            for (const auto &m : models)
            {
                auto r = ExpressionAnalysis::eval_expr(
                    indirect_expr.get(), &_image, m);
                if (r.has_value()) result.insert(*r);
            }
        }
        return result;
    }

  private:
    std::ostream &_log;
    Program &_program;
    const BinaryImage &_image;
    Function *_func;
    CFG::Vertex *_indirect_v;
    AbstractLocationPool _tmp_pool;
};
}  // namespace amber::cfg_recovery
#endif