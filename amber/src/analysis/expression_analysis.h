#ifndef AMBER_ANALYSIS_EXPRESSION_ANALYSIS_H
#define AMBER_ANALYSIS_EXPRESSION_ANALYSIS_H

#include <z3++.h>
#include <vector>
#include <unordered_map>
#include <unordered_set>
#include <ranges>
#include <queue>
#include "../error_handling.h"
#include "../representation/program.h"
#include "../representation/expression.h"
#include "../utility/fixed_width_integer.h"
namespace amber
{
class ExpressionAnalysis
{
  public:
    static auto collect_defs(Function *f)
        -> std::unordered_map<VersionedAbstractLocation, IRCode *>
    {
        std::unordered_map<VersionedAbstractLocation, IRCode *> defsites;
        for (const auto &v : f->cfg_partition->vertices())
        {
            for (const auto &c : v->codes())
            {
                for (const auto &o : c->outputs)
                {
                    defsites[o] = c;
                }
            }
        }
        return defsites;
    }
    static auto collect_uses(Function *f)
        -> std::unordered_map<VersionedAbstractLocation, std::vector<IRCode *>>
    {
        std::unordered_map<VersionedAbstractLocation, std::vector<IRCode *>>
            usesites;
        for (const auto &v : f->cfg_partition->vertices())
        {
            for (const auto &c : v->codes())
            {
                for (const auto &i : c->inputs)
                {
                    if (!usesites.contains(i))
                        usesites.emplace(i, std::vector<IRCode *>());
                    usesites[i].push_back(c);
                }
            }
        }
        return usesites;
    }
    static auto collect_defs(const std::vector<CFG::Vertex *> &vs)
        -> std::unordered_map<VersionedAbstractLocation, IRCode *>
    {
        std::unordered_map<VersionedAbstractLocation, IRCode *> defsites;
        for (const auto &v : vs)
        {
            for (const auto &c : v->codes())
            {
                for (const auto &o : c->outputs)
                {
                    defsites[o] = c;
                }
            }
        }
        return defsites;
    }
    static auto collect_defs_with_block(Function *f)
        -> std::unordered_map<VersionedAbstractLocation,
                              std::pair<CFG::Vertex *, IRCode *>>
    {
        std::unordered_map<VersionedAbstractLocation,
                           std::pair<CFG::Vertex *, IRCode *>>
            defsites;
        for (const auto &v : f->cfg_partition->vertices())
        {
            for (const auto &c : v->codes())
            {
                for (const auto &o : c->outputs)
                {
                    defsites[o] = std::make_pair(v, c);
                }
            }
        }
        return defsites;
    }
    static auto collect_vars(
        IRExpr *e, std::unordered_set<VersionedAbstractLocation> &vars) -> void
    {
        if (e->kind == IRExprKind::Variable)
        {
            IRVariableExpr *expr = static_cast<IRVariableExpr *>(e);
            if (expr->aloc.location->space != AbstractAddressSpace::Constant)
                vars.insert(expr->aloc);
            return;
        }
        else
        {
            IROperationExpr *expr = static_cast<IROperationExpr *>(e);
            for (auto &o : expr->operands) collect_vars(o.get(), vars);
            return;
        }
    }
    static auto collect_subexprs(IRExpr *e,
                                 const VersionedAbstractLocation &aloc,
                                 std::vector<IRExpr *> &subexprs) -> void
    {
        if (e->kind == IRExprKind::Variable) return;

        IROperationExpr *expr = static_cast<IROperationExpr *>(e);
        for (auto &o : expr->operands)
        {
            if (o->kind == IRExprKind::Variable)
            {
                if (static_cast<IRVariableExpr *>(o.get())->aloc == aloc)
                    subexprs.push_back(expr);
            }
            else
                collect_subexprs(o.get(), aloc, subexprs);
        }
        return;
    }
    static auto collect_leafexprs(IRExpr *e,
                             std::vector<IRExpr *> &leafexprs) -> void
{
    if (e->kind == IRExprKind::Variable) return;

    IROperationExpr *expr = static_cast<IROperationExpr *>(e);
    bool is_leaf          = true;
    for (auto &o : expr->operands)
    {
        if (o->kind != IRExprKind::Variable)
        {
            is_leaf = false;
            collect_leafexprs(o.get(), leafexprs);
        }
    }
    if (is_leaf) leafexprs.push_back(e);
    return;
}
    static auto construct_expr(
        const std::unordered_map<VersionedAbstractLocation, IRCode *> &defsites,
        const IRCode *c) -> std::unique_ptr<IROperationExpr>
    {
        auto expr = std::make_unique<IROperationExpr>(c, c->op);
        for (const auto &i : c->inputs)
        {
            VersionedAbstractLocation loc = i;
            // handle equality
            while (true)
            {
                if (!defsites.contains(loc)) break;
                IRCode *def = defsites.at(loc);
                if (def->op != IROp::ASSIGN) break;
                loc = def->inputs[0];
            }
            expr->operands.push_back(std::make_unique<IRVariableExpr>(loc));
        }
        return expr;
    }
    static auto expand_expr(
        std::unique_ptr<IRExpr> &e,
        const std::unordered_map<VersionedAbstractLocation, IRCode *> &defsites,
        const std::unordered_set<IROp> &ir_bounds,
        const std::unordered_set<VersionedAbstractLocation> &aloc_bounds,
        std::size_t level_bound) -> bool
    {
        if (level_bound == 0) return false;
        if (e->kind == IRExprKind::Variable)
        {
            IRVariableExpr *expr = static_cast<IRVariableExpr *>(e.get());
            if (expr->aloc.location->space == AbstractAddressSpace::Constant)
                return false;
            if (!defsites.contains(expr->aloc)) return false;
            if (aloc_bounds.contains(expr->aloc)) return false;
            IRCode *defsite = defsites.at(expr->aloc);
            if (ir_bounds.contains(defsite->op)) return false;
            e = std::make_unique<IROperationExpr>(defsite, defsite->op);
            for (const auto &i : defsite->inputs)
            {
                static_cast<IROperationExpr *>(e.get())->operands.push_back(
                    std::make_unique<IRVariableExpr>(i));
                expand_expr(
                    static_cast<IROperationExpr *>(e.get())->operands.back(),
                    defsites,
                    ir_bounds,
                    aloc_bounds,
                    level_bound - 1);
            }
            return true;
        }
        else
        {
            IROperationExpr *expr = static_cast<IROperationExpr *>(e.get());
            bool success          = false;
            for (auto &o : expr->operands)
            {
                if (expand_expr(
                        o, defsites, ir_bounds, aloc_bounds, level_bound))
                    success = true;
            }
            return success;
        }
    }
    template <typename _Pred>
    static auto expand_expr(
        std::unique_ptr<IRExpr> &e,
        const std::unordered_map<VersionedAbstractLocation, IRCode *> &defsites,
        _Pred &&pred) -> bool
    {
        if (e->kind == IRExprKind::Variable)
        {
            IRVariableExpr *expr = static_cast<IRVariableExpr *>(e.get());
            if (expr->aloc.location->space == AbstractAddressSpace::Constant)
                return false;
            if (!defsites.contains(expr->aloc)) return false;
            IRCode *defsite = defsites.at(expr->aloc);
            if (!pred(expr->aloc, defsite)) return false;
            e = std::make_unique<IROperationExpr>(defsite, defsite->op);
            for (const auto &i : defsite->inputs)
            {
                static_cast<IROperationExpr *>(e.get())->operands.push_back(
                    std::make_unique<IRVariableExpr>(i));
                expand_expr(
                    static_cast<IROperationExpr *>(e.get())->operands.back(),
                    defsites,
                    pred);
            }
            return true;
        }
        else
        {
            IROperationExpr *expr = static_cast<IROperationExpr *>(e.get());
            bool success          = false;
            for (auto &o : expr->operands)
            {
                if (expand_expr(o, defsites, pred)) success = true;
            }
            return success;
        }
    }
    static auto fold_expr_as_same(std::unique_ptr<IRExpr> &e,
                              const IROperationExpr *fold_expr,
                                 const VersionedAbstractLocation &new_aloc)
    -> bool
{
    if (e->kind == IRExprKind::Variable) return false;

    IROperationExpr *expr = static_cast<IROperationExpr *>(e.get());
    if (expr == fold_expr)
    {
        e = std::make_unique<IRVariableExpr>(new_aloc);
        return true;
    }
    
    bool folded = false;
    for (auto &o : expr->operands)
    {
        folded = fold_expr_as_same(o, fold_expr, new_aloc) || folded;
    }
    return folded;
}
    static auto simplify_expr(std::unique_ptr<IRExpr> &e,
                              const BinaryImage *image,
                              AbstractLocationPool &pool) -> void
    {
        if (e->kind == IRExprKind::Variable) return;

        IROperationExpr *expr = static_cast<IROperationExpr *>(e.get());
        for (std::size_t i = 0; i < expr->operands.size(); ++i)
        {
            simplify_expr(expr->operands[i], image, pool);
        }

        if (expr->op == IROp::ASSIGN)
        {
            e = std::move(expr->operands[0]);
            return;
        }
        else if (expr->op == IROp::LOAD && image == nullptr)
        {
            return;
        }
        else if (expr->op == IROp::PHI)
        {
            return;
        }
        for (const auto &o : expr->operands)
        {
            if (o->kind != IRExprKind::Variable
                || static_cast<IRVariableExpr *>(o.get())->aloc.location->space
                       != AbstractAddressSpace::Constant)
            {
                return;
            }
        }
        std::vector<const AbstractLocation *> operands;
        for (const auto &o : expr->operands)
        {
            operands.push_back(
                static_cast<IRVariableExpr *>(o.get())->aloc.location);
        }
        std::size_t sz  = 0;
        std::uint64_t v = 0;
        switch (expr->op)
        {
        case IROp::LOAD: {
            sz = expr->code->outputs[0].location->size;
            try
            {
                if (sz == 1)
                    v = image->get_byte_at(operands[0]->addr());
                else if (sz == 2)
                    v = image->get_word_at(operands[0]->addr());
                else if (sz == 4)
                    v = image->get_dword_at(operands[0]->addr());
                else if (sz == 8)
                    v = image->get_qword_at(operands[0]->addr());
                else
                    throw RuntimeError("bad width");
            }
            catch (RuntimeError e)
            {
                return;
            }
            break;
        }
        case IROp::INEG: {
            sz = expr->code->outputs[0].location->size;
            v  = truncate_to(-operands[0]->addr(), sz * 8);
            break;
        }
        case IROp::NOT: {
            sz = expr->code->outputs[0].location->size;
            v  = truncate_to(~operands[0]->addr(), sz * 8);
            break;
        }
        case IROp::BNOT: {
            if (expr->code->op == IROp::CONDGOTO)
                sz = expr->code->inputs[0].location->size;
            else
                sz = expr->code->outputs[0].location->size;
            v = truncate_to(~operands[0]->addr(), 1);
            break;
        }
        case IROp::IADD: {
            sz = expr->code->outputs[0].location->size;
            v  = modular_add(operands[0]->addr(), operands[1]->addr(), sz * 8);
            break;
        }
        case IROp::ISUB: {
            sz = expr->code->outputs[0].location->size;
            v  = modular_sub(operands[0]->addr(), operands[1]->addr(), sz * 8);
            break;
        }
        case IROp::IMUL: {
            sz = expr->code->outputs[0].location->size;
            v  = modular_mul(operands[0]->addr(), operands[1]->addr(), sz * 8);
            break;
        }
        case IROp::ISDIV: {
            sz = expr->code->outputs[0].location->size;
            v  = modular_sdiv(operands[0]->addr(), operands[1]->addr(), sz * 8);
            break;
        }
        case IROp::IUDIV: {
            sz = expr->code->outputs[0].location->size;
            v  = modular_udiv(operands[0]->addr(), operands[1]->addr(), sz * 8);
            break;
        }
        case IROp::ISREM: {
            sz = expr->code->outputs[0].location->size;
            v  = modular_srem(operands[0]->addr(), operands[1]->addr(), sz * 8);
            break;
        }
        case IROp::IUREM: {
            sz = expr->code->outputs[0].location->size;
            v  = modular_urem(operands[0]->addr(), operands[1]->addr(), sz * 8);
            break;
        }
        case IROp::AND: {
            sz = expr->code->outputs[0].location->size;
            v  = truncate_to(operands[0]->addr() & operands[1]->addr(), sz * 8);
            break;
        }
        case IROp::BAND: {
            sz = expr->code->outputs[0].location->size;
            v  = truncate_to(operands[0]->addr() & operands[1]->addr(), 1);
            break;
        }
        case IROp::OR: {
            sz = expr->code->outputs[0].location->size;
            v  = truncate_to(operands[0]->addr() | operands[1]->addr(), sz * 8);
            break;
        }
        case IROp::BOR: {
            sz = expr->code->outputs[0].location->size;
            v  = truncate_to(operands[0]->addr() | operands[1]->addr(), 1);
            break;
        }
        case IROp::XOR: {
            sz = expr->code->outputs[0].location->size;
            v  = truncate_to(operands[0]->addr() ^ operands[1]->addr(), sz * 8);
            break;
        }
        case IROp::BXOR: {
            sz = expr->code->outputs[0].location->size;
            v  = truncate_to(operands[0]->addr() ^ operands[1]->addr(), 1);
            break;
        }
        case IROp::LSL: {
            sz = expr->code->outputs[0].location->size;
            v = truncate_to(operands[0]->addr() << operands[1]->addr(), sz * 8);
            break;
        }
        case IROp::LSR: {
            sz = expr->code->outputs[0].location->size;
            v = truncate_to(operands[0]->addr() >> operands[1]->addr(), sz * 8);
            break;
        }
        case IROp::ASR: {
            sz = expr->code->outputs[0].location->size;
            v  = ashr(operands[0]->addr(), operands[1]->addr(), sz * 8);
            break;
        }
        case IROp::CONCAT: {
            sz = expr->code->outputs[0].location->size;
            v  = truncate_to((operands[0]->addr() << operands[1]->size * 8)
                                | operands[1]->addr(),
                            sz * 8);
            break;
        }
        case IROp::EQ: {
            sz = expr->code->outputs[0].location->size;
            v  = operands[0]->addr() == operands[1]->addr() ? 1 : 0;
            break;
        }
        case IROp::NEQ: {
            sz = expr->code->outputs[0].location->size;
            v  = operands[0]->addr() != operands[1]->addr() ? 1 : 0;
            break;
        }
        case IROp::ISLT: {
            sz = expr->code->outputs[0].location->size;
            v  = modular_slt(operands[0]->addr(),
                            operands[1]->addr(),
                            operands[0]->size * 8)
                     ? 1
                     : 0;
            break;
        }
        case IROp::ILT: {
            sz = expr->code->outputs[0].location->size;
            v  = operands[0]->addr() < operands[1]->addr() ? 1 : 0;
            break;
        }
        case IROp::ISLEQ: {
            sz = expr->code->outputs[0].location->size;
            v  = modular_slt(operands[0]->addr(),
                            operands[1]->addr(),
                            operands[0]->size * 8)
                        || operands[0]->addr() == operands[1]->addr()
                     ? 1
                     : 0;
            break;
        }
        case IROp::ILEQ: {
            sz = expr->code->outputs[0].location->size;
            v  = operands[0]->addr() <= operands[1]->addr() ? 1 : 0;
            break;
        }
        case IROp::ICARRY: {
            auto tmp = modular_add(operands[0]->addr(),
                                   operands[1]->addr(),
                                   operands[0]->size * 8);
            v = tmp < operands[0]->addr() || tmp < operands[1]->addr() ? 1 : 0;
            break;
        }
        case IROp::IADDOV: {
            auto tmp = modular_add(operands[0]->addr(),
                                   operands[1]->addr(),
                                   operands[0]->size * 8);
            v        = msb(operands[0]->addr(), operands[0]->size * 8)
                            == msb(operands[1]->addr(), operands[1]->size * 8)
                        && msb(operands[0]->addr(), operands[0]->size * 8)
                               != msb(tmp, operands[0]->size * 8)
                           ? 1
                           : 0;
            break;
        }
        case IROp::ISUBOV: {
            auto tmp = modular_sub(operands[0]->addr(),
                                   operands[1]->addr(),
                                   operands[0]->size * 8);
            v        = msb(operands[0]->addr(), operands[0]->size * 8)
                            != msb(operands[1]->addr(), operands[1]->size * 8)
                        && msb(operands[1]->addr(), operands[1]->size * 8)
                               == msb(tmp, operands[0]->size * 8)
                           ? 1
                           : 0;
            break;
        }
        case IROp::IZEXT: {
            sz = expr->code->outputs[0].location->size;
            v  = operands[0]->addr();
            break;
        }
        case IROp::ISEXT: {
            sz = expr->code->outputs[0].location->size;
            v  = sext(operands[0]->addr(), operands[0]->size * 8, sz * 8);
            break;
        }
        case IROp::SUBPART: {
            sz = expr->code->outputs[0].location->size;
            v  = truncate_to(operands[0]->addr() >> operands[1]->addr(),
                            operands[2]->addr() - operands[1]->addr() + 1);
            break;
        }
        default: throw RuntimeError("undefined"); break;
        }
        e = std::make_unique<IRVariableExpr>(VersionedAbstractLocation(
            0, pool.add_aloc(AbstractAddressSpace::Constant, sz, v, "")));
    }
    static auto eval_expr(IRExpr *e,
                          const BinaryImage *image,
                          const std::unordered_map<VersionedAbstractLocation,
                                                   std::uint64_t> &model)
        -> std::optional<std::uint64_t>
    {
        if (e->kind == IRExprKind::Variable)
        {
            IRVariableExpr *expr = static_cast<IRVariableExpr *>(e);
            if (expr->aloc.location->space == AbstractAddressSpace::Constant)
            {
                return expr->aloc.location->addr();
            }
            else
            {
                auto it = model.find(expr->aloc);
                if (it != model.end()) return it->second;
                return std::nullopt;
            }
        }
        else if (e->kind == IRExprKind::Operation)
        {
            IROperationExpr *expr = static_cast<IROperationExpr *>(e);
            std::vector<std::optional<std::uint64_t>> operands;
            for (const auto &o : expr->operands)
            {
                operands.push_back(eval_expr(o.get(), image, model));
            }
            if ((expr->op == IROp::LOAD || expr->op == IROp::ASSIGN)
                && !operands[0].has_value())
            {
                // handle equality
                auto it = model.find(expr->code->outputs[0]);
                if (it != model.end()) return it->second;
                return std::nullopt;
            }
            for (const auto &o : operands)
            {
                if (!o.has_value()) return std::nullopt;
            }
            std::size_t sz = 0;
            switch (expr->op)
            {
            case IROp::LOAD:
                sz = expr->code->outputs[0].location->size;
                if (image == nullptr) return std::nullopt;
                try
                {
                    if (sz == 1)
                        return image->get_byte_at(*operands[0]);
                    else if (sz == 2)
                        return image->get_word_at(*operands[0]);
                    else if (sz == 4)
                        return image->get_dword_at(*operands[0]);
                    else if (sz == 8)
                        return image->get_qword_at(*operands[0]);
                    else
                        throw RuntimeError("bad width");
                }
                catch (RuntimeError e)
                {
                    auto it = model.find(expr->code->outputs[0]);
                    if (it != model.end()) return it->second;
                    return std::nullopt;
                }
                break;
            case IROp::ASSIGN: return *operands[0];
            case IROp::INEG:
                sz = expr->code->outputs[0].location->size;
                return truncate_to(-*operands[0], sz * 8);
            case IROp::NOT:
                sz = expr->code->outputs[0].location->size;
                return truncate_to(~*operands[0], sz * 8);
            case IROp::BNOT: return truncate_to(~*operands[0], 1);
            case IROp::IADD:
                sz = expr->code->outputs[0].location->size;
                return modular_add(*operands[0], *operands[1], sz * 8);
            case IROp::ISUB:
                sz = expr->code->outputs[0].location->size;
                return modular_sub(*operands[0], *operands[1], sz * 8);
            case IROp::IMUL:
                sz = expr->code->outputs[0].location->size;
                return modular_mul(*operands[0], *operands[1], sz * 8);
            case IROp::ISDIV:
                sz = expr->code->outputs[0].location->size;
                return modular_sdiv(*operands[0], *operands[1], sz * 8);
            case IROp::IUDIV:
                sz = expr->code->outputs[0].location->size;
                return modular_udiv(*operands[0], *operands[1], sz * 8);
            case IROp::ISREM:
                sz = expr->code->outputs[0].location->size;
                return modular_srem(*operands[0], *operands[1], sz * 8);
            case IROp::IUREM:
                sz = expr->code->outputs[0].location->size;
                return modular_urem(*operands[0], *operands[1], sz * 8);
            case IROp::AND:
                sz = expr->code->outputs[0].location->size;
                return truncate_to(*operands[0] & *operands[1], sz * 8);
            case IROp::BAND: return truncate_to(*operands[0] & *operands[1], 1);
            case IROp::OR:
                sz = expr->code->outputs[0].location->size;
                return truncate_to(*operands[0] | *operands[1], sz * 8);
            case IROp::BOR: return truncate_to(*operands[0] | *operands[1], 1);
            case IROp::XOR:
                sz = expr->code->outputs[0].location->size;
                return truncate_to(*operands[0] ^ *operands[1], sz * 8);
            case IROp::BXOR: return truncate_to(*operands[0] ^ *operands[1], 1);
            case IROp::LSL:
                sz = expr->code->outputs[0].location->size;
                return truncate_to(*operands[0] << *operands[1], sz * 8);
            case IROp::LSR:
                sz = expr->code->outputs[0].location->size;
                return truncate_to(*operands[0] >> *operands[1], sz * 8);
            case IROp::ASR:
                sz = expr->code->outputs[0].location->size;
                return ashr(*operands[0], *operands[1], sz * 8);
            case IROp::CONCAT:
                sz = expr->code->outputs[0].location->size;
                return truncate_to(
                    (*operands[0] << expr->code->inputs[1].location->size * 8)
                        | *operands[1],
                    sz * 8);
            case IROp::EQ: return *operands[0] == *operands[1] ? 1 : 0;
            case IROp::NEQ: return *operands[0] != *operands[1] ? 1 : 0;
            case IROp::ISLT:
                return modular_slt(*operands[0],
                                   *operands[1],
                                   expr->code->inputs[0].location->size * 8)
                           ? 1
                           : 0;
            case IROp::ILT: return *operands[0] < *operands[1] ? 1 : 0; break;
            case IROp::ISLEQ:
                return modular_slt(*operands[0],
                                   *operands[1],
                                   expr->code->inputs[0].location->size * 8)
                               || *operands[0] == *operands[1]
                           ? 1
                           : 0;
            case IROp::ILEQ: return *operands[0] <= *operands[1] ? 1 : 0;
            case IROp::ICARRY: {
                auto tmp =
                    modular_add(*operands[0],
                                *operands[1],
                                expr->code->inputs[0].location->size * 8);
                return tmp < *operands[0] || tmp < *operands[1] ? 1 : 0;
            }
            case IROp::IADDOV: {
                auto tmp =
                    modular_add(*operands[0],
                                *operands[1],
                                expr->code->inputs[0].location->size * 8);
                return msb(*operands[0],
                           expr->code->inputs[0].location->size * 8)
                                   == msb(*operands[1],
                                          expr->code->inputs[1].location->size
                                              * 8)
                               && msb(*operands[0],
                                      expr->code->inputs[0].location->size * 8)
                                      != msb(
                                          tmp,
                                          expr->code->inputs[0].location->size
                                              * 8)
                           ? 1
                           : 0;
            }
            case IROp::ISUBOV: {
                auto tmp =
                    modular_sub(*operands[0],
                                *operands[1],
                                expr->code->inputs[0].location->size * 8);
                return msb(*operands[0],
                           expr->code->inputs[0].location->size * 8)
                                   != msb(*operands[1],
                                          expr->code->inputs[1].location->size
                                              * 8)
                               && msb(*operands[1],
                                      expr->code->inputs[1].location->size * 8)
                                      == msb(
                                          tmp,
                                          expr->code->inputs[0].location->size
                                              * 8)
                           ? 1
                           : 0;
            }
            case IROp::IZEXT: return *operands[0];
            case IROp::ISEXT:
                sz = expr->code->outputs[0].location->size;
                return sext(*operands[0],
                            expr->code->inputs[0].location->size * 8,
                            sz * 8);
            case IROp::SUBPART:
                return truncate_to(*operands[0] >> (*operands[1] * 8),
                                   (*operands[2] - *operands[1] + 1) * 8);
            case IROp::PHI: {
                for (std::size_t i = 1; i < operands.size(); ++i)
                    if (operands[i] != operands[0]) return std::nullopt;
                return *operands[0];
            }
            default: throw RuntimeError("undefined");
            }
        }
        return std::nullopt;
    }
    static auto eval_expr_global(IRExpr *e,
                          const BinaryImage *image,
                          const std::unordered_map<AbstractLocation*,
                                                   std::unordered_set<std::uint64_t>> &global_v)
        -> std::optional<std::uint64_t>
    {
        if (e->kind == IRExprKind::Variable)
        {
            IRVariableExpr *expr = static_cast<IRVariableExpr *>(e);
            if (expr->aloc.location->space == AbstractAddressSpace::Constant)
            {
                return expr->aloc.location->addr();
            }
            else
            {
                return std::nullopt;
            }
        }
        else if (e->kind == IRExprKind::Operation)
        {
            IROperationExpr *expr = static_cast<IROperationExpr *>(e);
            std::vector<std::optional<std::uint64_t>> operands;
            for (const auto &o : expr->operands)
            {
                operands.push_back(eval_expr_global(o.get(), image, global_v));
            }
            if ((expr->op == IROp::LOAD || expr->op == IROp::ASSIGN)
                && !operands[0].has_value())
            {
                return std::nullopt;
            }
            for (const auto &o : operands)
            {
                if (!o.has_value()) return std::nullopt;
            }
            std::size_t sz = 0;
            switch (expr->op)
            {
            case IROp::LOAD:
                sz = expr->code->outputs[0].location->size;
                for (const auto &g : global_v)
                {
                    if (g.first->stride == 0 && g.first->size == sz
                        && g.first->lower_bound == *operands[0]
                        && g.second.size() == 1)
                        return *g.second.begin();
                }
                if (image == nullptr) return std::nullopt;
                try
                {
                    if (sz == 1)
                        return image->get_byte_at(*operands[0]);
                    else if (sz == 2)
                        return image->get_word_at(*operands[0]);
                    else if (sz == 4)
                        return image->get_dword_at(*operands[0]);
                    else if (sz == 8)
                        return image->get_qword_at(*operands[0]);
                    else
                        throw RuntimeError("bad width");
                }
                catch (RuntimeError e)
                {
                    return std::nullopt;
                }
                break;
            case IROp::ASSIGN: return *operands[0];
            case IROp::INEG:
                sz = expr->code->outputs[0].location->size;
                return truncate_to(-*operands[0], sz * 8);
            case IROp::NOT:
                sz = expr->code->outputs[0].location->size;
                return truncate_to(~*operands[0], sz * 8);
            case IROp::BNOT: return truncate_to(~*operands[0], 1);
            case IROp::IADD:
                sz = expr->code->outputs[0].location->size;
                return modular_add(*operands[0], *operands[1], sz * 8);
            case IROp::ISUB:
                sz = expr->code->outputs[0].location->size;
                return modular_sub(*operands[0], *operands[1], sz * 8);
            case IROp::IMUL:
                sz = expr->code->outputs[0].location->size;
                return modular_mul(*operands[0], *operands[1], sz * 8);
            case IROp::ISDIV:
                sz = expr->code->outputs[0].location->size;
                return modular_sdiv(*operands[0], *operands[1], sz * 8);
            case IROp::IUDIV:
                sz = expr->code->outputs[0].location->size;
                return modular_udiv(*operands[0], *operands[1], sz * 8);
            case IROp::ISREM:
                sz = expr->code->outputs[0].location->size;
                return modular_srem(*operands[0], *operands[1], sz * 8);
            case IROp::IUREM:
                sz = expr->code->outputs[0].location->size;
                return modular_urem(*operands[0], *operands[1], sz * 8);
            case IROp::AND:
                sz = expr->code->outputs[0].location->size;
                return truncate_to(*operands[0] & *operands[1], sz * 8);
            case IROp::BAND: return truncate_to(*operands[0] & *operands[1], 1);
            case IROp::OR:
                sz = expr->code->outputs[0].location->size;
                return truncate_to(*operands[0] | *operands[1], sz * 8);
            case IROp::BOR: return truncate_to(*operands[0] | *operands[1], 1);
            case IROp::XOR:
                sz = expr->code->outputs[0].location->size;
                return truncate_to(*operands[0] ^ *operands[1], sz * 8);
            case IROp::BXOR: return truncate_to(*operands[0] ^ *operands[1], 1);
            case IROp::LSL:
                sz = expr->code->outputs[0].location->size;
                return truncate_to(*operands[0] << *operands[1], sz * 8);
            case IROp::LSR:
                sz = expr->code->outputs[0].location->size;
                return truncate_to(*operands[0] >> *operands[1], sz * 8);
            case IROp::ASR:
                sz = expr->code->outputs[0].location->size;
                return ashr(*operands[0], *operands[1], sz * 8);
            case IROp::CONCAT:
                sz = expr->code->outputs[0].location->size;
                return truncate_to(
                    (*operands[0] << expr->code->inputs[1].location->size * 8)
                        | *operands[1],
                    sz * 8);
            case IROp::EQ: return *operands[0] == *operands[1] ? 1 : 0;
            case IROp::NEQ: return *operands[0] != *operands[1] ? 1 : 0;
            case IROp::ISLT:
                return modular_slt(*operands[0],
                                   *operands[1],
                                   expr->code->inputs[0].location->size * 8)
                           ? 1
                           : 0;
            case IROp::ILT: return *operands[0] < *operands[1] ? 1 : 0; break;
            case IROp::ISLEQ:
                return modular_slt(*operands[0],
                                   *operands[1],
                                   expr->code->inputs[0].location->size * 8)
                               || *operands[0] == *operands[1]
                           ? 1
                           : 0;
            case IROp::ILEQ: return *operands[0] <= *operands[1] ? 1 : 0;
            case IROp::ICARRY: {
                auto tmp =
                    modular_add(*operands[0],
                                *operands[1],
                                expr->code->inputs[0].location->size * 8);
                return tmp < *operands[0] || tmp < *operands[1] ? 1 : 0;
            }
            case IROp::IADDOV: {
                auto tmp =
                    modular_add(*operands[0],
                                *operands[1],
                                expr->code->inputs[0].location->size * 8);
                return msb(*operands[0],
                           expr->code->inputs[0].location->size * 8)
                                   == msb(*operands[1],
                                          expr->code->inputs[1].location->size
                                              * 8)
                               && msb(*operands[0],
                                      expr->code->inputs[0].location->size * 8)
                                      != msb(
                                          tmp,
                                          expr->code->inputs[0].location->size
                                              * 8)
                           ? 1
                           : 0;
            }
            case IROp::ISUBOV: {
                auto tmp =
                    modular_sub(*operands[0],
                                *operands[1],
                                expr->code->inputs[0].location->size * 8);
                return msb(*operands[0],
                           expr->code->inputs[0].location->size * 8)
                                   != msb(*operands[1],
                                          expr->code->inputs[1].location->size
                                              * 8)
                               && msb(*operands[1],
                                      expr->code->inputs[1].location->size * 8)
                                      == msb(
                                          tmp,
                                          expr->code->inputs[0].location->size
                                              * 8)
                           ? 1
                           : 0;
            }
            case IROp::IZEXT: return *operands[0];
            case IROp::ISEXT:
                sz = expr->code->outputs[0].location->size;
                return sext(*operands[0],
                            expr->code->inputs[0].location->size * 8,
                            sz * 8);
            case IROp::SUBPART:
                return truncate_to(*operands[0] >> (*operands[1] * 8),
                                   (*operands[2] - *operands[1] + 1) * 8);
            case IROp::PHI: {
                for (std::size_t i = 1; i < operands.size(); ++i)
                    if (operands[i] != operands[0]) return std::nullopt;
                return *operands[0];
            }
            default: throw RuntimeError("undefined");
            }
        }
        return std::nullopt;
    }
    static auto to_z3_expr(
        const VersionedAbstractLocation &var,
        std::unordered_map<std::string, VersionedAbstractLocation> &var_map,
        z3::context &ctx) -> z3::expr
    {
        if (var.location->space == AbstractAddressSpace::Constant)
        {
            return ctx.bv_val(var.location->addr(), var.location->size * 8);
        }
        else
        {
            std::string id = var.identifier();
            var_map.insert(std::make_pair(id, var));
            return ctx.bv_const(id.c_str(), var.location->size * 8);
        }
    }
    static auto to_z3_expr(
        IRExpr *e,
        std::unordered_map<std::string, VersionedAbstractLocation> &var_map,
        z3::context &ctx) -> z3::expr
    {
        if (e->kind == IRExprKind::Variable)
        {
            IRVariableExpr *expr = static_cast<IRVariableExpr *>(e);
            if (expr->aloc.location->space == AbstractAddressSpace::Constant)
            {
                return ctx.bv_val(expr->aloc.location->addr(),
                                  expr->aloc.location->size * 8);
            }
            else
            {
                std::string id = expr->aloc.identifier();
                var_map.insert(std::make_pair(id, expr->aloc));
                return ctx.bv_const(id.c_str(), expr->aloc.location->size * 8);
            }
        }
        else if (e->kind == IRExprKind::Operation)
        {
            IROperationExpr *expr = static_cast<IROperationExpr *>(e);
            std::vector<z3::expr> operands;
            for (const auto &o : expr->operands)
            {
                operands.push_back(to_z3_expr(o.get(), var_map, ctx));
            }
            switch (expr->op)
            {
            case IROp::LOAD: {
                // note that we can't model the constraint of load's addr, so we see load as var
                std::string id = expr->code->outputs[0].identifier();
                var_map.insert(std::make_pair(id, expr->code->outputs[0]));
                return ctx.bv_const(id.c_str(),
                                    expr->code->outputs[0].location->size * 8);
            }
            case IROp::ASSIGN: return operands[0];
            case IROp::INEG: return -operands[0];
            case IROp::NOT: return ~operands[0];
            case IROp::BNOT: {
                if (!operands[0].is_bool())
                    return operands[0]
                           == ctx.bv_val(0, operands[0].get_sort().bv_size());
                return !operands[0];
            }
            case IROp::IADD: return operands[0] + operands[1];
            case IROp::ISUB: return operands[0] - operands[1];
            case IROp::IMUL: return operands[0] * operands[1];
            case IROp::ISDIV: return operands[0] / operands[1];
            case IROp::IUDIV: return z3::udiv(operands[0], operands[1]);
            case IROp::ISREM: return z3::srem(operands[0], operands[1]);
            case IROp::IUREM: return z3::urem(operands[0], operands[1]);
            case IROp::AND: return operands[0] & operands[1];
            case IROp::BAND: {
                if (!operands[0].is_bool())
                    operands[0] =
                        !(operands[0]
                          == ctx.bv_val(0, operands[0].get_sort().bv_size()));
                if (!operands[1].is_bool())
                    operands[1] =
                        !(operands[1]
                          == ctx.bv_val(0, operands[1].get_sort().bv_size()));
                return operands[0] & operands[1];
            }
            case IROp::OR: return operands[0] | operands[1];
            case IROp::BOR: {
                if (!operands[0].is_bool())
                    operands[0] =
                        !(operands[0]
                          == ctx.bv_val(0, operands[0].get_sort().bv_size()));
                if (!operands[1].is_bool())
                    operands[1] =
                        !(operands[1]
                          == ctx.bv_val(0, operands[1].get_sort().bv_size()));
                return operands[0] | operands[1];
            }
            case IROp::XOR: return operands[0] ^ operands[1];
            case IROp::BXOR: {
                if (!operands[0].is_bool())
                    operands[0] =
                        !(operands[0]
                          == ctx.bv_val(0, operands[0].get_sort().bv_size()));
                if (!operands[1].is_bool())
                    operands[1] =
                        !(operands[1]
                          == ctx.bv_val(0, operands[1].get_sort().bv_size()));
                return operands[0] ^ operands[1];
            }
            case IROp::LSL: return z3::shl(operands[0], operands[1]);
            case IROp::LSR: return z3::lshr(operands[0], operands[1]);
            case IROp::ASR: return z3::ashr(operands[0], operands[1]);
            case IROp::CONCAT: return z3::concat(operands[0], operands[1]);
            case IROp::EQ: {
                if (operands[0].is_bool() && !operands[1].is_bool())
                    operands[0] = z3::ite(
                        operands[0],
                        ctx.bv_val(1, operands[1].get_sort().bv_size()),
                        ctx.bv_val(0, operands[1].get_sort().bv_size()));
                else if (!operands[0].is_bool() && operands[1].is_bool())
                    operands[1] = z3::ite(
                        operands[1],
                        ctx.bv_val(1, operands[0].get_sort().bv_size()),
                        ctx.bv_val(0, operands[0].get_sort().bv_size()));
                return operands[0] == operands[1];
            }
            case IROp::NEQ: {
                if (operands[0].is_bool() && !operands[1].is_bool())
                    operands[0] = z3::ite(
                        operands[0],
                        ctx.bv_val(1, operands[1].get_sort().bv_size()),
                        ctx.bv_val(0, operands[1].get_sort().bv_size()));
                else if (!operands[0].is_bool() && operands[1].is_bool())
                    operands[1] = z3::ite(
                        operands[1],
                        ctx.bv_val(1, operands[0].get_sort().bv_size()),
                        ctx.bv_val(0, operands[0].get_sort().bv_size()));
                return operands[0] != operands[1];
            }
            case IROp::ISLT: return z3::slt(operands[0], operands[1]);
            case IROp::ILT: return z3::ult(operands[0], operands[1]);
            case IROp::ISLEQ: return z3::sle(operands[0], operands[1]);
            case IROp::ILEQ: return z3::ule(operands[0], operands[1]);
            case IROp::ICARRY:
                return !z3::bvadd_no_overflow(operands[0], operands[1], false);
            case IROp::IADDOV:
                return !z3::bvadd_no_overflow(operands[0], operands[1], true);
            case IROp::ISUBOV:
                return !z3::bvsub_no_overflow(operands[0], operands[1]);
            case IROp::IZEXT:
                return z3::zext(operands[0],
                                (expr->code->outputs[0].location->size
                                 - expr->code->inputs[0].location->size)
                                    * 8);
            case IROp::ISEXT:
                return z3::sext(operands[0],
                                (expr->code->outputs[0].location->size
                                 - expr->code->inputs[0].location->size)
                                    * 8);
            case IROp::SUBPART:
                return operands[0].extract(
                    operands[1],
                    operands[2] - operands[1]
                        + ctx.bv_val(1,
                                     expr->code->inputs[2].location->size * 8));
            default: throw RuntimeError("undefined");
            }
        }
        throw RuntimeError("undefined");
    }
    static auto same_expr(IRExpr *l, IRExpr *r) -> bool
    {
        if (l->kind != r->kind) return false;
        if (l->kind == IRExprKind::Variable)
        {
            IRVariableExpr *lexpr = static_cast<IRVariableExpr *>(l);
            IRVariableExpr *rexpr = static_cast<IRVariableExpr *>(r);
            if (lexpr->aloc.version != rexpr->aloc.version) return false;
            if (lexpr->aloc.location->space != rexpr->aloc.location->space)
                return false;
            if (lexpr->aloc.location->space == AbstractAddressSpace::Constant)
                return lexpr->aloc.location->addr()
                           == rexpr->aloc.location->addr()
                       && lexpr->aloc.location->size
                              == rexpr->aloc.location->size;
            return lexpr->aloc.location == rexpr->aloc.location;
        }
        else
        {
            IROperationExpr *lexpr = static_cast<IROperationExpr *>(l);
            IROperationExpr *rexpr = static_cast<IROperationExpr *>(r);
            if (lexpr->op != rexpr->op
                || lexpr->operands.size() != rexpr->operands.size())
                return false;
            for (std::size_t i = 0; i < lexpr->operands.size(); ++i)
            {
                if (!same_expr(lexpr->operands[i].get(),
                               rexpr->operands[i].get()))
                    return false;
            }
            return true;
        }
        return false;
    }
    static auto same_constant_shape_expr(IRExpr *l, IRExpr *r) -> bool
    {
        if (l->kind != r->kind) return false;
        if (l->kind == IRExprKind::Variable)
        {
            IRVariableExpr *lexpr = static_cast<IRVariableExpr *>(l);
            IRVariableExpr *rexpr = static_cast<IRVariableExpr *>(r);
            if (lexpr->aloc.location->space != rexpr->aloc.location->space)
                return false;
            if (lexpr->aloc.location->space == AbstractAddressSpace::Constant)
                return lexpr->aloc.location->addr()
                           == rexpr->aloc.location->addr()
                       && lexpr->aloc.location->size
                              == rexpr->aloc.location->size;
            return true;
        }
        else
        {
            IROperationExpr *lexpr = static_cast<IROperationExpr *>(l);
            IROperationExpr *rexpr = static_cast<IROperationExpr *>(r);
            if (lexpr->op != rexpr->op
                || lexpr->operands.size() != rexpr->operands.size())
                return false;
            for (std::size_t i = 0; i < lexpr->operands.size(); ++i)
            {
                if (!same_constant_shape_expr(lexpr->operands[i].get(),
                               rexpr->operands[i].get()))
                    return false;
            }
            return true;
        }
        return false;
    }
    static auto is_constant_expr(IRExpr *e) -> bool
    {
        // note that constant expression may not be evaluated to a constant, e.g. a LOAD from constant address
        if (e->kind == IRExprKind::Variable)
            return static_cast<IRVariableExpr *>(e)->aloc.location->space
                   == AbstractAddressSpace::Constant;

        IROperationExpr *expr = static_cast<IROperationExpr *>(e);
        for (std::size_t i = 0; i < expr->operands.size(); ++i)
        {
            if (!is_constant_expr(expr->operands[i].get())) return false;
        }
        return true;
    }
    static auto op_count(IRExpr *e) -> std::size_t
    {
        if (e->kind == IRExprKind::Variable) return 0;

        IROperationExpr *expr = static_cast<IROperationExpr *>(e);
        std::size_t count     = 1;
        for (std::size_t i = 0; i < expr->operands.size(); ++i)
        {
            count += op_count(expr->operands[i].get());
        }
        return count;
    }
};
}  // namespace amber
#endif