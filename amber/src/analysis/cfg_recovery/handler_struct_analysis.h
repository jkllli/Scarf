#ifndef AMBER_ANALYSIS_CFG_RECOVERY_HANDLER_STRUCT_ANALYSIS_H
#define AMBER_ANALYSIS_CFG_RECOVERY_HANDLER_STRUCT_ANALYSIS_H

#include "../../representation/program.h"
#include "../../binary_image/binary_image.h"
#include "../../representation/expression.h"
#include "../../utility/fixed_width_integer.h"
#include "../expression_analysis.h"
#include <queue>

template <>
struct std::hash<std::pair<amber::CFG::Vertex *, amber::IRCode *>>
{
    auto operator()(const std::pair<amber::CFG::Vertex *, amber::IRCode *> &p)
        const -> std::size_t
    {
        return amber::hash_combine(
            std::hash<std::size_t>{}(reinterpret_cast<std::size_t>(p.first)),
            std::hash<std::size_t>{}(reinterpret_cast<std::size_t>(p.second)));
    }
};

namespace amber::cfg_recovery
{
// recover the indirect calls from handler-like structs
class HandlerStructAnalysis
{
    struct Induction
    {
        std::unique_ptr<IRExpr> expr = nullptr;
        IRExpr *base                 = nullptr;
        IRExpr *step                 = nullptr;
        VersionedAbstractLocation step_aloc =
            VersionedAbstractLocation(0, nullptr);

        auto dump(std::ostream &os) -> void
        {
            os << "    induction: ";
            expr->dump(os);
            os << "\n    base: ";
            base->dump(os);
            os << "\n    step: ";
            step->dump(os);
            os << "\n    step loc: " << step_aloc << '\n';
        }
    };

  public:
    HandlerStructAnalysis(
        std::ostream &log,
        const std::unordered_map<Function *, CFGPartitionDomTree> &dom_trees,
        CFG::Vertex *v,
        const VersionedAbstractLocation &l)
        : _log(log),
          _dom_trees(dom_trees),
          _program(*v->part->func->space->program),
          _image(*v->part->func->space->image),
          _basic_block(v),
          _loc(l)
    {}

  private:
    auto find_def(Function *func,
                  CFG::Vertex *target,
                  VersionedAbstractLocation loc,
                  std::unordered_set<Function *> &visited_fns)
        -> std::unordered_set<std::pair<CFG::Vertex *, IRCode *>>
    {
        std::unordered_set<CFG::Vertex *> visited;
        std::queue<CFG::Vertex *> queue;
        queue.push(target);
        visited.insert(target);
        visited_fns.insert(func);
        while (!queue.empty())
        {
            if (loc.version == 0 && func->parameters.contains(loc.location))
            {
                auto callers = _program.call_graph.callers(func);
                if (callers.size() != 1) return {};

                const MicroCode *callsite = callers.front();
                Function *caller          = callsite->instr->func;
                if (visited_fns.contains(caller)) return {};
                std::unordered_set<std::pair<CFG::Vertex *, IRCode *>> result;
                for (const auto &v : caller->cfg_partition->vertices())
                {
                    if (!v->codes().empty()
                        && v->codes().back()->micro_code == callsite)
                    {
                        IRCode *call = v->codes().back();
                        for (const auto &l : call->inputs)
                        {
                            if (l.location == loc.location)
                            {
                                result.merge(
                                    find_def(caller, v, l, visited_fns));
                            }
                        }
                    }
                }
                return result;
            }
            CFG::Vertex *v = queue.front();
            queue.pop();
            bool target_changed = false;
            for (const auto &c : std::views::reverse(v->codes()))
            {
                switch (c->op)
                {
                case IROp::MACHINE: break;
                case IROp::LOAD:
                    if (loc == c->outputs[0])
                    {
                        return { std::make_pair(v, c) };
                    }
                    break;
                case IROp::STORE: break;
                case IROp::GOTO: break;
                case IROp::CONDGOTO: break;
                case IROp::CALL:
                    for (const auto &o : c->outputs)
                    {
                        if (loc == o)
                        {
                            if (_program.call_graph.callees(c->micro_code)
                                    .size()
                                != 1)
                                break;
                            std::unordered_set<
                                std::pair<CFG::Vertex *, IRCode *>>
                                result;
                            for (const auto &callee :
                                 _program.call_graph.callees(c->micro_code))
                            {
                                if (visited_fns.contains(callee)) continue;
                                for (const auto &rv : _program.cfg.preds(
                                         callee->cfg_partition->exit()))
                                {
                                    if (rv->codes().empty()) continue;
                                    auto ret = rv->codes().back();
                                    if (ret->op != IROp::RET) continue;
                                    for (const auto &l : ret->inputs)
                                    {
                                        if (l.location == loc.location)
                                        {
                                            result.merge(find_def(
                                                callee, rv, l, visited_fns));
                                        }
                                    }
                                }
                            }
                            return result;
                        }
                    }
                    break;
                case IROp::ASSIGN:
                    if (loc == c->outputs[0])
                    {
                        if (c->inputs[0].location->space
                            != AbstractAddressSpace::Constant)
                        {
                            loc            = c->inputs[0];
                            target_changed = true;
                        }
                        else
                        {
                            return { std::make_pair(v, c) };
                        }
                    }
                    break;
                case IROp::INEG:
                case IROp::NOT:
                case IROp::BNOT:
                    if (loc == c->outputs[0])
                    {
                        return { std::make_pair(v, c) };
                    }
                    break;
                case IROp::IADD:
                case IROp::ISUB:
                    if (loc == c->outputs[0])
                    {
                        if (c->inputs[0].location->space
                                == AbstractAddressSpace::Constant
                            && c->inputs[1].location->space
                                   != AbstractAddressSpace::Constant
                            && c->inputs[0].location->addr() == 0)
                        {
                            loc            = c->inputs[1];
                            target_changed = true;
                        }
                        else if (c->inputs[1].location->space
                                     == AbstractAddressSpace::Constant
                                 && c->inputs[0].location->space
                                        != AbstractAddressSpace::Constant
                                 && c->inputs[1].location->addr() == 0)
                        {
                            loc            = c->inputs[0];
                            target_changed = true;
                        }
                        else
                        {
                            return { std::make_pair(v, c) };
                        }
                    }
                    break;
                case IROp::IMUL:
                case IROp::ISDIV:
                case IROp::IUDIV:
                case IROp::ISREM:
                case IROp::IUREM:
                case IROp::AND:
                case IROp::BAND:
                case IROp::OR:
                case IROp::BOR:
                case IROp::XOR:
                case IROp::BXOR:
                case IROp::LSL:
                case IROp::LSR:
                case IROp::ASR:
                case IROp::CONCAT:
                case IROp::EQ:
                case IROp::NEQ:
                case IROp::ISLT:
                case IROp::ILT:
                case IROp::ISLEQ:
                case IROp::ILEQ:
                case IROp::ICARRY:
                case IROp::IADDOV:
                case IROp::ISUBOV:
                case IROp::IZEXT:
                case IROp::ISEXT:
                case IROp::SUBPART:
                case IROp::PHI:
                    if (loc == c->outputs[0])
                    {
                        return { std::make_pair(v, c) };
                    }
                    break;
                case IROp::RET: break;
                }
            }
            if (target_changed)
            {
                visited.clear();
                visited.insert(v);
            }
            for (const auto &u : _program.cfg.preds(v))
            {
                if (u->part == v->part && !visited.contains(u))
                {
                    visited.insert(u);
                    queue.push(u);
                }
            }
        }
        return {};
    }
    auto find_def(Function *func,
                  VersionedAbstractLocation loc,
                  std::unordered_set<Function *> &visited_fns)
        -> std::unordered_set<std::pair<CFG::Vertex *, IRCode *>>
    {
        std::unordered_set<std::pair<CFG::Vertex *, IRCode *>> result;
        auto defs = ExpressionAnalysis::collect_defs_with_block(func);
        visited_fns.insert(func);
        std::unordered_set<VersionedAbstractLocation> visited;
        std::queue<VersionedAbstractLocation> queue;
        queue.push(loc);
        visited.insert(loc);
        while (!queue.empty())
        {
            VersionedAbstractLocation cur_loc = queue.front();
            queue.pop();
            if (cur_loc.version == 0
                && func->parameters.contains(cur_loc.location))
            {
                auto callers = _program.call_graph.callers(func);
                if (callers.size() != 1) return {};

                const MicroCode *callsite = callers.front();
                Function *caller          = callsite->instr->func;
                if (visited_fns.contains(caller)) return {};
                for (const auto &v : caller->cfg_partition->vertices())
                {
                    if (!v->codes().empty()
                        && v->codes().back()->micro_code == callsite)
                    {
                        IRCode *call = v->codes().back();
                        for (const auto &l : call->inputs)
                        {
                            if (l.location == cur_loc.location)
                            {
                                result.merge(find_def(caller, l, visited_fns));
                            }
                        }
                    }
                }
            }
            else
            {
                if (!defs.contains(cur_loc)) continue;
                CFG::Vertex *v;
                IRCode *c;
                std::tie(v, c) = defs.at(cur_loc);
                switch (c->op)
                {
                case IROp::MACHINE: break;
                case IROp::LOAD: result.insert(std::make_pair(v, c)); break;
                case IROp::STORE: break;
                case IROp::GOTO: break;
                case IROp::CONDGOTO: break;
                case IROp::CALL:
                    if (_program.call_graph.callees(c->micro_code).size() != 1)
                        break;
                    for (const auto &callee :
                         _program.call_graph.callees(c->micro_code))
                    {
                        if (visited_fns.contains(callee)) continue;
                        for (const auto &rv :
                             _program.cfg.preds(callee->cfg_partition->exit()))
                        {
                            if (rv->codes().empty()) continue;
                            auto ret = rv->codes().back();
                            if (ret->op != IROp::RET) continue;
                            for (const auto &l : ret->inputs)
                            {
                                if (l.location == cur_loc.location)
                                {
                                    result.merge(
                                        find_def(callee, l, visited_fns));
                                }
                            }
                        }
                    }
                    break;
                case IROp::ASSIGN:
                    if (c->inputs[0].location->space
                            != AbstractAddressSpace::Constant
                        && !visited.contains(c->inputs[0]))
                    {
                        queue.push(c->inputs[0]);
                        visited.insert(c->inputs[0]);
                    }
                    else
                    {
                        result.insert(std::make_pair(v, c));
                    }
                    break;
                case IROp::INEG:
                case IROp::NOT:
                case IROp::BNOT: result.insert(std::make_pair(v, c)); break;
                case IROp::IADD:
                case IROp::ISUB:
                    if (c->inputs[0].location->space
                            == AbstractAddressSpace::Constant
                        && c->inputs[1].location->space
                               != AbstractAddressSpace::Constant
                        && c->inputs[0].location->addr() == 0
                        && !visited.contains(c->inputs[1]))
                    {
                        queue.push(c->inputs[1]);
                        visited.insert(c->inputs[1]);
                    }
                    else if (c->inputs[1].location->space
                                 == AbstractAddressSpace::Constant
                             && c->inputs[0].location->space
                                    != AbstractAddressSpace::Constant
                             && c->inputs[1].location->addr() == 0
                             && !visited.contains(c->inputs[0]))
                    {
                        queue.push(c->inputs[0]);
                        visited.insert(c->inputs[0]);
                    }
                    else
                    {
                        result.insert(std::make_pair(v, c));
                    }
                    break;
                case IROp::IMUL:
                case IROp::ISDIV:
                case IROp::IUDIV:
                case IROp::ISREM:
                case IROp::IUREM:
                case IROp::AND:
                case IROp::BAND:
                case IROp::OR:
                case IROp::BOR:
                case IROp::XOR:
                case IROp::BXOR:
                case IROp::LSL:
                case IROp::LSR:
                case IROp::ASR:
                case IROp::CONCAT:
                case IROp::EQ:
                case IROp::NEQ:
                case IROp::ISLT:
                case IROp::ILT:
                case IROp::ISLEQ:
                case IROp::ILEQ:
                case IROp::ICARRY:
                case IROp::IADDOV:
                case IROp::ISUBOV:
                case IROp::IZEXT:
                case IROp::ISEXT:
                case IROp::SUBPART: result.insert(std::make_pair(v, c)); break;
                case IROp::PHI:
                    for (const auto &i : c->inputs)
                    {
                        if (!visited.contains(i))
                        {
                            queue.push(i);
                            visited.insert(i);
                        }
                    }
                    result.insert(std::make_pair(v, c));
                    break;
                case IROp::RET: break;
                }
            }
        }
        return result;
    }
    auto drop_zero_case(
        const std::unordered_map<VersionedAbstractLocation, IRCode *> &defs,
        std::unique_ptr<IROperationExpr> &&expr)
        -> std::unique_ptr<IROperationExpr>
    {
        if (expr->op != IROp::PHI || expr->operands.size() != 2
            || expr->operands[0]->kind != IRExprKind::Variable
            || expr->operands[1]->kind != IRExprKind::Variable)
            return std::move(expr);
        IRVariableExpr *lexpr =
            static_cast<IRVariableExpr *>(expr->operands[0].get());
        IRVariableExpr *rexpr =
            static_cast<IRVariableExpr *>(expr->operands[1].get());
        if (lexpr->aloc.location->space == AbstractAddressSpace::Constant
            && lexpr->aloc.location->addr() == 0)
        {
            if (defs.contains(rexpr->aloc))
            {
                IRCode *c = defs.at(rexpr->aloc);
                if (c->op == IROp::PHI && c->inputs.size() == 2)
                    return ExpressionAnalysis::construct_expr(defs, c);
            }
        }
        else if (rexpr->aloc.location->space == AbstractAddressSpace::Constant
                 && rexpr->aloc.location->addr() == 0)
        {
            if (defs.contains(lexpr->aloc))
            {
                IRCode *c = defs.at(lexpr->aloc);
                if (c->op == IROp::PHI && c->inputs.size() == 2)
                    return ExpressionAnalysis::construct_expr(defs, c);
            }
        }
        return std::move(expr);
    }
    auto construct_induction_expr(
        const std::unordered_map<VersionedAbstractLocation, IRCode *> &defs,
        const IRCode *c) -> std::unique_ptr<IROperationExpr>
    {
        return drop_zero_case(defs,
                              ExpressionAnalysis::construct_expr(defs, c));
    }
    auto get_sub_phi_expr(IRExpr *e) -> IROperationExpr *
    {
        if (e->kind == IRExprKind::Operation)
        {
            IROperationExpr *expr = static_cast<IROperationExpr *>(e);
            if (expr->op == IROp::PHI && expr->operands.size() == 2)
                return expr;
            else
            {
                for (const auto &o : expr->operands)
                {
                    auto r = get_sub_phi_expr(o.get());
                    if (r != nullptr) return r;
                }
            }
        }
        return nullptr;
    }
    auto reduce_induction_expr(
        const std::unordered_map<VersionedAbstractLocation, IRCode *> &defs,
        const IRCode *origin) -> Induction
    {
        auto same_expr = [](IRExpr *l, IRExpr *r) -> bool {
            if (ExpressionAnalysis::same_expr(l, r)) return true;
            if (l->kind == IRExprKind::Variable
                && r->kind == IRExprKind::Operation)
            {
                return static_cast<IRVariableExpr *>(l)->aloc
                       == static_cast<IROperationExpr *>(r)->code->outputs[0];
            }
            if (r->kind == IRExprKind::Variable
                && l->kind == IRExprKind::Operation)
            {
                return static_cast<IRVariableExpr *>(r)->aloc
                       == static_cast<IROperationExpr *>(l)->code->outputs[0];
            }
            return false;
        };
        auto gen_induction_expr =
            [&, this](const IRCode *phi) -> std::unique_ptr<IRExpr> {
            if (!(phi->op == IROp::PHI && phi->inputs.size() == 2))
                return nullptr;
            std::unique_ptr<IRExpr> expr = construct_induction_expr(defs, phi);
            std::unordered_set<VersionedAbstractLocation> tmp;
            ExpressionAnalysis::expand_expr(
                expr,
                defs,
                [&tmp](const VersionedAbstractLocation &aloc,
                       IRCode *defsite) -> bool {
                    if (defsite->op == IROp::CALL) return false;
                    if (defsite->op != IROp::PHI) return true;
                    if (tmp.contains(aloc)) return false;
                    tmp.insert(aloc);
                    return true;
                });
            ExpressionAnalysis::simplify_expr(expr, nullptr, _tmp_pool);
            return expr;
        };
        std::unique_ptr<IRExpr> expr = gen_induction_expr(origin);
        /* expr->dump(std::cout);
        std::cout << '\n'; */
        if (expr == nullptr) return {};
        IROperationExpr *phi = static_cast<IROperationExpr *>(expr.get());
        std::unordered_set<VersionedAbstractLocation> vars;
        std::unordered_set<VersionedAbstractLocation> l_candidates,
            r_candidates;
        std::unordered_set<std::unique_ptr<IRExpr>> l_exprs, r_exprs;
        ExpressionAnalysis::collect_vars(phi->operands[0].get(), vars);
        for (const auto &v : vars)
        {
            if (!defs.contains(v)) continue;
            IRCode *def                    = defs.at(v);
            std::unique_ptr<IRExpr> v_expr = gen_induction_expr(def);
            if (!v_expr) continue;
            if (same_expr(expr.get(), v_expr.get()))
            {
                l_candidates.insert(v);
            }
            l_exprs.insert(std::move(v_expr));
        }
        vars.clear();
        ExpressionAnalysis::collect_vars(phi->operands[1].get(), vars);
        for (const auto &v : vars)
        {
            if (!defs.contains(v)) continue;
            IRCode *def                    = defs.at(v);
            std::unique_ptr<IRExpr> v_expr = gen_induction_expr(def);
            if (!v_expr) continue;
            if (same_expr(expr.get(), v_expr.get()))
            {
                r_candidates.insert(v);
            }
            r_exprs.insert(std::move(v_expr));
        }
        if (l_candidates.empty() && r_candidates.size() == 1)
        {
            // the induction is like p(a, p(a,b)), where a is the base and b is the step
            return { .expr      = std::move(expr),
                     .base      = phi->operands[0].get(),
                     .step      = phi->operands[1].get(),
                     .step_aloc = *r_candidates.begin() };
        }
        else if (r_candidates.empty() && l_candidates.size() == 1)
        {
            // the induction is like p(p(a,b), b), where b is the base and a is the step
            return { .expr      = std::move(expr),
                     .base      = phi->operands[1].get(),
                     .step      = phi->operands[0].get(),
                     .step_aloc = *l_candidates.begin() };
        }
        else if (r_candidates.empty() && l_candidates.empty()
                 && vars.size() == 1 && l_exprs.size() == 1
                 && r_exprs.size() == 1
                 && same_expr(l_exprs.begin()->get(), r_exprs.begin()->get()))
        {
            // this means, the induction is like p(p(a,b), b) or p(b, p(a,b)), where b is the step and a is the base
            // note that since b is the step, the other side MUST BE a phi
            bool l_phi =
                phi->operands[0]->kind == IRExprKind::Operation
                && static_cast<IROperationExpr *>(phi->operands[0].get())->op
                       == IROp::PHI;
            bool r_phi =
                phi->operands[0]->kind == IRExprKind::Operation
                && static_cast<IROperationExpr *>(phi->operands[1].get())->op
                       == IROp::PHI;
            if (l_phi && !r_phi)
            {
                return { .expr = std::move(expr),
                         .base = static_cast<IROperationExpr *>(
                                     phi->operands[0].get())
                                     ->operands[0]
                                     .get(),
                         .step      = phi->operands[1].get(),
                         .step_aloc = *vars.begin() };
            }
            else if (r_phi && !l_phi)
            {
                return { .expr = std::move(expr),
                         .base = static_cast<IROperationExpr *>(
                                     phi->operands[1].get())
                                     ->operands[1]
                                     .get(),
                         .step      = phi->operands[0].get(),
                         .step_aloc = *vars.begin() };
            }
        }
        return {};
    }
    auto get_loop_tail(Function *func, const IRCode *code_in_loop)
        -> std::pair<CFG::Vertex *, bool>
    {
        // get loop tail
        CFG::Vertex *v_in_loop = nullptr;
        for (const auto &v : func->cfg_partition->vertices())
        {
            for (const auto &c : v->codes())
            {
                if (code_in_loop == c)
                {
                    v_in_loop = v;
                    break;
                }
            }
            if (v_in_loop != nullptr) break;
        }
        if (v_in_loop == nullptr) return std::make_pair(nullptr, false);
        CFG::Vertex *loop_tail = nullptr;
        std::unordered_set<CFG::Vertex *> visited;
        std::queue<CFG::Vertex *> queue;
        const CFGPartitionDomTree &dom_tree = _dom_trees.at(func);
        visited.insert(v_in_loop);
        queue.push(v_in_loop);
        while (!queue.empty())
        {
            CFG::Vertex *v = queue.front();
            queue.pop();
            for (const auto &u : _program.cfg.succs(v))
            {
                if (dom_tree.dom(u, v))
                    return std::make_pair(
                        v,
                        (_program.cfg.edge_label(v, u) & CFG::E_CondTrue) != 0);
                if (!visited.contains(u))
                {
                    visited.insert(u);
                    queue.push(u);
                }
            }
        }
        return std::make_pair(nullptr, false);
    }
    auto analyze_induction_base(
        Function *func,
        const std::unordered_map<VersionedAbstractLocation, IRCode *> &defs,
        Induction &induction) -> std::optional<std::uint64_t>
    {
        std::optional<std::uint64_t> result =
            ExpressionAnalysis::eval_expr(induction.base, &_image, {});
        if (result.has_value()) return result;
        if (induction.base->kind == IRExprKind::Operation
            && static_cast<IROperationExpr *>(induction.base)->op == IROp::PHI)
        {
            IROperationExpr *base_expr =
                static_cast<IROperationExpr *>(induction.base);
            for (const auto &e : base_expr->operands)
            {
                auto r = ExpressionAnalysis::eval_expr(e.get(), &_image, {});
                if (r.has_value()) return r;
            }
        }
        return std::nullopt;
    }
    auto analyze_induction_step(Induction &induction)
        -> std::optional<std::pair<IROp, std::uint64_t>>
    {
        if (induction.step->kind != IRExprKind::Operation) return std::nullopt;
        IROperationExpr *step_expr =
            static_cast<IROperationExpr *>(induction.step);
        if (step_expr->op != IROp::IADD && step_expr->op != IROp::ISUB)
            return nullopt;

        auto v_l = ExpressionAnalysis::eval_expr(
            step_expr->operands[0].get(), nullptr, {});
        auto v_r = ExpressionAnalysis::eval_expr(
            step_expr->operands[1].get(), nullptr, {});
        if (v_l.has_value() && !v_r.has_value())
            return std::make_pair(step_expr->op, *v_l);
        else if (!v_l.has_value() && v_r.has_value())
            return std::make_pair(step_expr->op, *v_r);
        return std::nullopt;
    }
    auto analyze_loop_bound(
        const std::unordered_map<VersionedAbstractLocation, IRCode *> &defs,
        IROp op,
        const IRCode *cond,
        bool direction) -> std::optional<std::uint64_t>
    {
        if (op != IROp::IADD)
            return std::nullopt;  // currently, only upper bound
        std::unique_ptr<IRExpr> cond_expr;
        if (direction == true)
        {
            cond_expr = std::make_unique<IROperationExpr>(cond, IROp::BNOT);
            static_cast<IROperationExpr *>(cond_expr.get())
                ->operands.push_back(
                    std::make_unique<IRVariableExpr>(cond->inputs[0]));
        }
        else
        {
            cond_expr = std::make_unique<IRVariableExpr>(cond->inputs[0]);
        }
        ExpressionAnalysis::expand_expr(
            cond_expr,
            defs,
            [](const VersionedAbstractLocation &aloc, IRCode *defsite) -> bool {
                switch (defsite->op)
                {
                case IROp::LOAD:
                case IROp::ASSIGN:
                case IROp::ISUB:
                case IROp::IZEXT:
                case IROp::ISEXT:
                case IROp::ILEQ:
                case IROp::ISLEQ:
                case IROp::ILT:
                case IROp::ISLT:
                case IROp::ICARRY:
                case IROp::IADDOV:
                case IROp::ISUBOV:
                case IROp::EQ:
                case IROp::NEQ:
                case IROp::BNOT:
                case IROp::BAND:
                case IROp::BOR:
                case IROp::BXOR: return true;
                }
                return false;
            });
        ExpressionAnalysis::simplify_expr(cond_expr, &_image, _tmp_pool);
        cond_expr->dump(std::cout);
        std::cout << '\n';
        std::unordered_set<VersionedAbstractLocation> vars;
        ExpressionAnalysis::collect_vars(cond_expr.get(), vars);
        if (vars.size() != 1) return std::nullopt;
        VersionedAbstractLocation cond_aloc = *vars.begin();
        std::unordered_map<std::string, VersionedAbstractLocation> var_map;
        z3::context ctx;
        z3::optimize opt(ctx);
        opt.add(ExpressionAnalysis::to_z3_expr(cond_expr.get(), var_map, ctx));
        opt.minimize(ExpressionAnalysis::to_z3_expr(cond_aloc, var_map, ctx));
        if (opt.check() != z3::sat) return std::nullopt;
        auto m = opt.get_model();
        for (std::size_t i = 0; i < m.num_consts(); ++i)
        {
            auto d      = m.get_const_decl(i);
            auto interp = m.get_const_interp(d);
            if (var_map.at(d.name().str()) == cond_aloc)
                return interp.get_numeral_uint64();
        }
        return std::nullopt;
    }
    auto analyze_ptr_loop_bound(
        const std::unordered_map<VersionedAbstractLocation, IRCode *> &defs,
        const IRCode *cond,
        bool direction) -> std::optional<std::uint64_t>
    {
        std::unique_ptr<IRExpr> cond_expr;
        if (direction == true)
        {
            cond_expr = std::make_unique<IROperationExpr>(cond, IROp::BNOT);
            static_cast<IROperationExpr *>(cond_expr.get())
                ->operands.push_back(
                    std::make_unique<IRVariableExpr>(cond->inputs[0]));
        }
        else
        {
            cond_expr = std::make_unique<IRVariableExpr>(cond->inputs[0]);
        }
        ExpressionAnalysis::expand_expr(
            cond_expr,
            defs,
            [](const VersionedAbstractLocation &aloc, IRCode *defsite) -> bool {
                switch (defsite->op)
                {
                //case IROp::LOAD:
                case IROp::ASSIGN:
                case IROp::ISUB:
                case IROp::IZEXT:
                case IROp::ISEXT:
                case IROp::ILEQ:
                case IROp::ISLEQ:
                case IROp::ILT:
                case IROp::ISLT:
                case IROp::ICARRY:
                case IROp::IADDOV:
                case IROp::ISUBOV:
                case IROp::EQ:
                case IROp::NEQ:
                case IROp::BNOT:
                case IROp::BAND:
                case IROp::BOR:
                case IROp::BXOR: return true;
                }
                return false;
            });
        ExpressionAnalysis::simplify_expr(cond_expr, &_image, _tmp_pool);
        std::unordered_set<VersionedAbstractLocation> vars;
        ExpressionAnalysis::collect_vars(cond_expr.get(), vars);
        if (vars.size() != 1) return std::nullopt;
        VersionedAbstractLocation cond_aloc = *vars.begin();
        std::unordered_map<std::string, VersionedAbstractLocation> var_map;
        z3::context ctx;
        z3::solver solver(ctx);
        solver.add(
            ExpressionAnalysis::to_z3_expr(cond_expr.get(), var_map, ctx));
        if (solver.check() != z3::sat) return std::nullopt;
        auto m = solver.get_model();
        for (std::size_t i = 0; i < m.num_consts(); ++i)
        {
            auto d      = m.get_const_decl(i);
            auto interp = m.get_const_interp(d);
            if (var_map.at(d.name().str()) == cond_aloc)
                return interp.get_numeral_uint64();
        }
        return std::nullopt;
    }
    auto analyze_loop_induction(
        Function *func,
        const std::unordered_map<VersionedAbstractLocation, IRCode *> &defs,
        const IRCode *code_in_loop) -> std::tuple<Induction, IRCode *, bool>
    {
        CFG::Vertex *loop_tail              = nullptr;
        bool loop_direction                 = false;
        std::tie(loop_tail, loop_direction) = get_loop_tail(func, code_in_loop);
        if (!loop_tail || loop_tail->codes().empty()) return {};
        IRCode *cond = loop_tail->codes().back();
        if (cond->op != IROp::CONDGOTO) return {};
        std::unique_ptr<IRExpr> cond_expr =
            std::make_unique<IRVariableExpr>(cond->inputs[0]);
        ExpressionAnalysis::expand_expr(
            cond_expr,
            defs,
            { IROp::PHI, IROp::CALL },
            {},
            std::numeric_limits<std::size_t>::max());
        ExpressionAnalysis::simplify_expr(cond_expr, nullptr, _tmp_pool);
        //cond_expr->dump(std::cout);
        std::unordered_set<VersionedAbstractLocation> vars;
        ExpressionAnalysis::collect_vars(cond_expr.get(), vars);
        if (vars.size() != 1) return {};
        VersionedAbstractLocation loop_aloc = *vars.begin();
        auto loop_induction = reduce_induction_expr(defs, defs.at(loop_aloc));
        return std::make_tuple(std::move(loop_induction), cond, loop_direction);
    }
    auto analyze_conjugate_induction_bound(
        Function *func,
        const std::unordered_map<VersionedAbstractLocation, IRCode *> &defs,
        Induction &induction) -> std::optional<std::uint64_t>
    {
        // that is, the base itself is an induction, e.g. a nested loop
        IROperationExpr *phi = nullptr;
        if (induction.base->kind == IRExprKind::Operation
            && static_cast<IROperationExpr *>(induction.base)->op == IROp::PHI)
        {
            IROperationExpr *base_expr =
                static_cast<IROperationExpr *>(induction.base);
            for (const auto &e : base_expr->operands)
            {
                if (!ExpressionAnalysis::is_constant_expr(e.get()))
                    phi = get_sub_phi_expr(e.get());
                if (phi) break;
            }
        }
        if (!phi) return {};
        //phi->dump(std::cout);
        Induction base_ind = reduce_induction_expr(defs, phi->code);
        if (!base_ind.expr) return {};
        //base_ind.dump(std::cout);
        auto base = analyze_induction_base(func, defs, base_ind);
        auto step = analyze_induction_step(base_ind);
        if (!base.has_value() || !step.has_value()) return {};

        return step->second;
    }
    auto analyze_array_like_induction(
        Function *func,
        const std::unordered_map<VersionedAbstractLocation, IRCode *> &defs,
        Induction &induction) -> std::unordered_set<std::uint64_t>
    {
        if (induction.step->kind != IRExprKind::Operation) return {};
        // shape is init_addr + i*step
        std::unordered_set<std::uint64_t> result;

        auto base = analyze_induction_base(func, defs, induction);
        auto step = analyze_induction_step(induction);
        if (!base.has_value() || !step.has_value()) return {};

        // get loop range
        auto loop_ind = analyze_loop_induction(
            func, defs, static_cast<IROperationExpr *>(induction.step)->code);
        if (std::get<0>(loop_ind).expr && std::get<1>(loop_ind))
        {
            std::get<0>(loop_ind).dump(_log);
            auto loop_base =
                analyze_induction_base(func, defs, std::get<0>(loop_ind));
            auto loop_step = analyze_induction_step(std::get<0>(loop_ind));
            if (!loop_base.has_value() || !loop_step.has_value()) return {};
            auto loop_bound = analyze_loop_bound(defs,
                                                 loop_step->first,
                                                 std::get<1>(loop_ind),
                                                 std::get<2>(loop_ind));
            if (!loop_bound.has_value() || *loop_bound == 0) return {};
            // now only ADD
            std::uint64_t i = *loop_base;
            std::uint64_t r = *base;
            while (i < *loop_bound)
            {
                result.insert(r);
                i += loop_step->second;
                r += step->second;
            }
        }
        else
        {
            auto loop_bound =
                analyze_conjugate_induction_bound(func, defs, induction);
            if (!loop_bound.has_value()) return {};
            // now only ADD
            std::uint64_t r = *base;
            while (r < *loop_bound)
            {
                result.insert(r);
                r += step->second;
            }
        }
        return result;
    }
    auto analyze_linked_list_like_induction(
        Function *func,
        const std::unordered_map<VersionedAbstractLocation, IRCode *> &defs,
        Induction &induction) -> std::unordered_set<std::uint64_t>
    {
        if (induction.step->kind != IRExprKind::Operation) return {};
        // shape is *(addr + offset)
        std::unordered_set<std::uint64_t> result;

        auto base = analyze_induction_base(func, defs, induction);
        if (!base.has_value()) return {};

        IROperationExpr *step_expr =
            static_cast<IROperationExpr *>(induction.step);
        if (step_expr->op != IROp::LOAD) return {};
        // get offset
        std::optional<std::uint64_t> offset;
        IRExpr *addr_e = step_expr->operands[0].get();
        if (addr_e->kind == IRExprKind::Variable)
        {
            IRVariableExpr *a = static_cast<IRVariableExpr *>(addr_e);
            if (a->aloc == induction.step_aloc) offset = 0;
        }
        else
        {
            IROperationExpr *a = static_cast<IROperationExpr *>(addr_e);
            if (a->op == IROp::IADD)
            {
                offset = ExpressionAnalysis::eval_expr(
                    a->operands[0].get(), nullptr, {});
                if (!offset.has_value())
                    offset = ExpressionAnalysis::eval_expr(
                        a->operands[1].get(), nullptr, {});
            }
        }
        if (!offset.has_value()) return {};

        // get loop range
        auto loop_ind = analyze_loop_induction(
            func, defs, static_cast<IROperationExpr *>(induction.step)->code);
        if (!std::get<0>(loop_ind).expr || !std::get<1>(loop_ind)
            || std::get<0>(loop_ind).step_aloc != induction.step_aloc)
            return {};
        //loop_ind.first.dump(std::cout);
        auto loop_bound = analyze_ptr_loop_bound(
            defs, std::get<1>(loop_ind), std::get<2>(loop_ind));
        if (!loop_bound.has_value()) return {};

        std::uint64_t r = *base;
        while (r != *loop_bound)
        {
            result.insert(r);
            try
            {
                // though we should use the output size, however, we read an address from ram, that should be the same size as the address
                if (induction.step_aloc.location->size == 4)
                    r = _image.get_dword_at(r + *offset);
                else if (induction.step_aloc.location->size == 8)
                    r = _image.get_qword_at(r + *offset);
                else
                    throw RuntimeError("bad size");
            }
            catch (RuntimeError e)
            {
                return result;
            }
        }
        return result;
    }
    auto analyze_induction(CFG::Vertex *v, IRCode *code)
        -> std::unordered_set<std::uint64_t>
    {
        if (code->op != IROp::PHI || code->inputs.size() != 2) return {};
        std::unordered_map<VersionedAbstractLocation, IRCode *> defs =
            ExpressionAnalysis::collect_defs(v->part->func);
        Induction induction = reduce_induction_expr(defs, code);
        if (induction.expr == nullptr) return {};
        _log << "[handler struct analysis]:\n";
        induction.dump(_log);
        std::unordered_set<std::uint64_t> result =
            analyze_linked_list_like_induction(v->part->func, defs, induction);
        if (result.empty())
            result =
                analyze_array_like_induction(v->part->func, defs, induction);
        _log << std::dec << result.size() << " targets found.\n";
        return result;
    }
    auto analyze_AoS_liked(CFG::Vertex *def_bb,
                           IRCode *def,
                           std::uint64_t offset)
        -> std::unordered_set<std::uint64_t>
    {
        if (!def) return {};
        std::unordered_set<std::uint64_t> result;
        // addr = base + offset(constant)
        for (const auto &addr : analyze_induction(def_bb, def))
        {
            result.insert(addr + offset);
        }
        return result;
    }
    auto analyze_SoA_liked(CFG::Vertex *def_bb, IRCode *def, std::uint64_t base)
        -> std::unordered_set<std::uint64_t>
    {
        std::unordered_set<Function *> visited_fns;
        if (!def) return {};
        auto defs = ExpressionAnalysis::collect_defs(def_bb->part->func);
        std::unique_ptr<IRExpr> addr_e =
            std::make_unique<IRVariableExpr>(def->outputs[0]);
        ExpressionAnalysis::expand_expr(
            addr_e,
            defs,
            { IROp::PHI, IROp::CALL },
            {},
            std::numeric_limits<std::size_t>::max());
        std::unordered_set<VersionedAbstractLocation> vars;
        ExpressionAnalysis::collect_vars(addr_e.get(), vars);
        if (vars.size() != 1) return {};
        auto tracked_defs =
            find_def(def_bb->part->func, *vars.begin(), visited_fns);

        std::unordered_set<std::uint64_t> result;
        for (const auto &def : tracked_defs)
        {
            // addr = base(constant) + offset
            for (const auto &addr : analyze_induction(def.first, def.second))
            {
                result.insert(base + addr);
            }
        }
        return result;
    }

  public:
    auto analyze() -> std::unordered_set<std::uint64_t>
    {
        // *(addr)
        std::unordered_set<std::uint64_t> result;
        std::unordered_set<std::uint64_t> addrs;
        std::unordered_set<Function *> visited_fns;
        std::unordered_set<std::pair<CFG::Vertex *, IRCode *>> tracked_defs;
        tracked_defs = find_def(_basic_block->part->func, _loc, visited_fns);
        if (tracked_defs.size() == 1
            && tracked_defs.begin()->second->op == IROp::LOAD)
            tracked_defs = find_def(tracked_defs.begin()->first->part->func,
                                    tracked_defs.begin()->second->inputs[0],
                                    visited_fns);
        else
            return {};
        if (tracked_defs.size() != 1) return {};

        // base + offset
        auto defs = ExpressionAnalysis::collect_defs(
            tracked_defs.begin()->first->part->func);
        std::unique_ptr<IRExpr> addr_e = std::make_unique<IRVariableExpr>(
            tracked_defs.begin()->second->outputs[0]);
        ExpressionAnalysis::expand_expr(
            addr_e,
            defs,
            { IROp::PHI, IROp::CALL },
            {},
            std::numeric_limits<std::size_t>::max());
        IRExpr *base   = nullptr;
        IRExpr *offset = nullptr;
        if (addr_e->kind == IRExprKind::Variable)
            base = addr_e.get();
        else
        {
            IROperationExpr *addr_expr =
                static_cast<IROperationExpr *>(addr_e.get());
            if (addr_expr->op != IROp::IADD)
                base = addr_e.get();
            else
            {
                base   = addr_expr->operands[0].get();
                offset = addr_expr->operands[1].get();
            }
        }
        // if offset is constant, then it is AoS-liked, we need to analyze the base
        // else if base is constant, then it is SoA-liked, we need to analyze the offset
        if (offset == nullptr)
        {
            // offset = 0
            for (const auto &def : tracked_defs)
                addrs.merge(analyze_AoS_liked(def.first, def.second, 0));
        }
        else
        {
            auto offset_v = ExpressionAnalysis::eval_expr(offset, nullptr, {});
            if (offset_v.has_value())
            {
                tracked_defs = find_def(tracked_defs.begin()->first->part->func,
                                        tracked_defs.begin()->second->inputs[0],
                                        visited_fns);
                for (const auto &def : tracked_defs)
                    addrs.merge(
                        analyze_AoS_liked(def.first, def.second, *offset_v));
            }
            else
            {
                auto base_v = ExpressionAnalysis::eval_expr(base, nullptr, {});
                if (base_v.has_value())
                {
                    tracked_defs =
                        find_def(tracked_defs.begin()->first->part->func,
                                 tracked_defs.begin()->second->inputs[1],
                                 visited_fns);
                    for (const auto &def : tracked_defs)
                        addrs.merge(
                            analyze_SoA_liked(def.first, def.second, *base_v));
                }
            }
        }

        for (const auto &addr : addrs)
        {
            try
            {
                if (_loc.location->size == 4)
                    result.insert(_image.get_dword_at(addr));
                else if (_loc.location->size == 8)
                    result.insert(_image.get_qword_at(addr));
            }
            catch (RuntimeError e)
            {}
        }
        return result;
    }

  private:
    std::ostream &_log;
    Program &_program;
    const BinaryImage &_image;
    CFG::Vertex *_basic_block;
    VersionedAbstractLocation _loc;
    const std::unordered_map<Function *, CFGPartitionDomTree> &_dom_trees;
    AbstractLocationPool _tmp_pool;
};
}  // namespace amber::cfg_recovery
#endif