#ifndef AMBER_ANALYSIS_EXPRESSION_H
#define AMBER_ANALYSIS_EXPRESSION_H

#include "ir.h"

namespace amber
{
enum class IRExprKind
{
    Variable,
    Operation,
};
class IRExpr
{
  public:
    IRExpr(IRExprKind k) : kind(k) {}

    friend auto operator<<(std::ostream &os, const IRExpr &e) -> std::ostream &
    {
        e.dump(os);
        return os;
    }

    virtual auto dump(std::ostream &os) const -> void = 0;

    const IRExprKind kind;
};
class IRVariableExpr : public IRExpr
{
  public:
    IRVariableExpr(const VersionedAbstractLocation &v)
        : IRExpr(IRExprKind::Variable), aloc(v)
    {}

    virtual auto dump(std::ostream &os) const -> void;

    VersionedAbstractLocation aloc;
};
class IROperationExpr : public IRExpr
{
  public:
    IROperationExpr(const IRCode *c, IROp op)
        : IRExpr(IRExprKind::Operation), code(c), op(op)
    {}

    virtual auto dump(std::ostream &os) const -> void;

    const IRCode *const code;
    const IROp op;
    std::vector<std::unique_ptr<IRExpr>> operands;
};
}  // namespace amber
#endif