#ifndef AMBER_ANALYSIS_BOOL_DOMAIN_H
#define AMBER_ANALYSIS_BOOL_DOMAIN_H

#include <iostream>
#include <vector>

namespace amber
{
// a complete lattice
class BoolDomain
{
  public:
    enum Value
    {
        Bottom,
        True,
        False,
        Top,
    };

  public:
    static auto create_bottom() -> BoolDomain { return BoolDomain(Bottom); }
    static auto create_top() -> BoolDomain { return BoolDomain(Top); }
    static auto create_value(bool v) -> BoolDomain
    {
        return BoolDomain(v ? True : False);
    }

  private:
    BoolDomain(Value v) : _value(v) {}

  public:
    auto value() const -> Value { return _value; }
    //
    auto bottom() const -> bool { return _value == Bottom; }
    auto top() const -> bool { return _value == Top; }
    auto set_bottom() -> void { _value = Bottom; }
    auto set_top() -> void { _value = Top; }
    //
    auto operator==(const BoolDomain &) const -> bool = default;
    auto operator<=(const BoolDomain &other) const -> bool
    {
        if (bottom() || other.top()) return true;
        if (top() || other.bottom()) return false;
        return _value == other._value;
    }
    //
    auto join(const BoolDomain &other) const -> BoolDomain
    {
        if (bottom()) return other;
        if (other.bottom()) return *this;
        if (top() || other.top()) return create_top();
        if (_value == other._value)
            return BoolDomain(_value);
        else
            return create_top();
    }
    auto meet(const BoolDomain &other) const -> BoolDomain
    {
        if (bottom() || other.bottom()) return create_bottom();
        if (top()) return other;
        if (other.top()) return *this;
        if (_value == other._value)
            return BoolDomain(_value);
        else
            return create_bottom();
    }
    auto widening(const BoolDomain &other) const -> BoolDomain
    {
        return join(other);
    }
    auto narrowing(const BoolDomain &other) const -> BoolDomain
    {
        return meet(other);
    }
    static auto generalized_join(const std::vector<BoolDomain> &S) -> BoolDomain
    {
        BoolDomain b = create_bottom();
        for (const auto &s : S) b = b.join(s);
        return b;
    }
    static auto generalized_meet(const std::vector<BoolDomain> &S) -> BoolDomain
    {
        BoolDomain b = create_top();
        for (const auto &s : S) b = b.meet(s);
        return b;
    }
    //
    auto l_not() const -> BoolDomain
    {
        switch (_value)
        {
        case Bottom:
        case Top: return *this;
        case True: return BoolDomain(False);
        case False: return BoolDomain(True);
        }
        return create_bottom();
    }
    auto l_and(const BoolDomain &other) const -> BoolDomain
    {
        if (bottom() || other.bottom()) return create_bottom();
        if (_value == False || other._value == False)
            return BoolDomain(False);
        else if (_value == True && other._value == True)
            return BoolDomain(True);
        else
            return create_top();
    }
    auto l_or(const BoolDomain &other) const -> BoolDomain
    {
        if (bottom() || other.bottom()) return create_bottom();
        if (_value == True || other._value == True)
            return BoolDomain(True);
        else if (_value == False && other._value == False)
            return BoolDomain(False);
        else
            return create_top();
    }
    auto l_xor(const BoolDomain &other) const -> BoolDomain
    {
        if (bottom() || other.bottom()) return create_bottom();
        if (top() || other.top()) return create_top();
        if (_value == other._value)
            return BoolDomain(False);
        else
            return BoolDomain(True);
    }
    auto equal_to(const BoolDomain &other) const -> BoolDomain
    {
        if (bottom() || other.bottom()) return create_bottom();
        if (top() || other.top()) return create_top();
        if (_value == other._value)
            return BoolDomain(True);
        else
            return BoolDomain(False);
    }
    auto not_equal_to(const BoolDomain &other) const -> BoolDomain
    {
        return equal_to(other).l_not();
    }

    friend auto operator<<(std::ostream &os, const BoolDomain &d)
        -> std::ostream &
    {
        switch (d._value)
        {
        case BoolDomain::Bottom: os << "Bot"; break;
        case BoolDomain::Top: os << "Top"; break;
        case BoolDomain::False: os << "F"; break;
        case BoolDomain::True: os << "T"; break;
        }
        return os;
    }

  private:
    Value _value = Top;
};
}  // namespace amber
#endif