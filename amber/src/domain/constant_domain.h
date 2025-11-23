#ifndef AMBER_ANALYSIS_CONSTANT_DOMAIN_H
#define AMBER_ANALYSIS_CONSTANT_DOMAIN_H

#include <iostream>
#include <limits>
#include <vector>

namespace amber
{
// a complete lattice
template <typename _T>
class ConstantDomain
{
  public:
    static auto create_bottom() -> ConstantDomain
    {
        ConstantDomain c;
        c._bt = -1;
        return c;
    }
    static auto create_top() -> ConstantDomain
    {
        ConstantDomain c;
        c._bt = 1;
        return c;
    }
    static auto create_value(const _T &c) -> ConstantDomain
    {
        ConstantDomain cd;
        cd._bt    = 0;
        cd._value = c;
        return cd;
    }

  public:
    auto value() const -> const _T &
    {
        if (top() || bottom()) throw RuntimeError("invalid value");
        return _value;
    }
    //
    auto bottom() const -> bool { return _bt < 0; }
    auto top() const -> bool { return _bt > 0; }
    auto set_bottom()
    {
        _bt    = -1;
        _value = _T();
    }
    auto set_top()
    {
        _bt    = 1;
        _value = _T();
    }
    //
    auto operator==(const ConstantDomain &other) const -> bool = default;
    auto operator<=(const ConstantDomain &other) const -> bool
    {
        if (bottom() || other.top()) return true;
        if (top() || other.bottom()) return false;
        return false;
    }
    //
    auto join(const ConstantDomain &other) const -> ConstantDomain
    {
        if (bottom()) return other;
        if (other.bottom()) return *this;
        if (top() || other.top()) return create_top();
        if (*this == other) return *this;
        return create_top();
    }
    auto meet(const ConstantDomain &other) const -> ConstantDomain
    {
        if (bottom() || other.bottom()) return create_bottom();
        if (top()) return other;
        if (other.top()) return *this;
        if (*this == other) return *this;
        return create_bottom();
    }
    //
    auto widening(const ConstantDomain &other) const -> ConstantDomain
    {
        return join(other);
    }
    auto narrowing(const ConstantDomain &other) const -> ConstantDomain
    {
        return meet(other);
    }
    //
    static auto generalized_join(const std::vector<ConstantDomain> &S)
        -> ConstantDomain
    {
        ConstantDomain c = create_bottom();
        for (const auto &s : S) c = c.join(s);
        return c;
    }
    static auto generalized_meet(const std::vector<ConstantDomain> &S)
        -> ConstantDomain
    {
        ConstantDomain c = create_top();
        for (const auto &s : S) c = c.meet(s);
        return c;
    }

    friend auto operator<<(std::ostream &os, const ConstantDomain &d)
        -> std::ostream &
    {
        switch (d._bt)
        {
        case -1: os << "Bot"; break;
        case 1: os << "Top"; break;
        default: os << d._value; break;
        }
        return os;
    }

  private:
    int _bt = 1;
    _T _value;
};
}  // namespace amber
#endif