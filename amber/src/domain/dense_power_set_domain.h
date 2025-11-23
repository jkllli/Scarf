#ifndef AMBER_ANALYSIS_DENSE_POWER_SET_DOMAIN_H
#define AMBER_ANALYSIS_DENSE_POWER_SET_DOMAIN_H

#include <iostream>
#include <limits>
#include <vector>
#include "../error_handling.h"
#include <boost/dynamic_bitset/dynamic_bitset.hpp>

namespace amber
{
// a complete lattice
class DensePowerSetDomain
{
  public:
    static auto create_bottom(std::size_t card) -> DensePowerSetDomain
    {
        DensePowerSetDomain c(card);
        c.set_bottom();
        return c;
    }
    static auto create_top(std::size_t card) -> DensePowerSetDomain
    {
        DensePowerSetDomain c(card);
        c.set_top();
        return c;
    }
    static auto create_empty_set(std::size_t card) -> DensePowerSetDomain
    {
        DensePowerSetDomain cd(card);
        cd._bt = 0;
        cd._set.resize(card);
        return cd;
    }
    template <typename _FirstIt, typename _LastIt>
    static auto create_set(_FirstIt &&first, _LastIt &&last, std::size_t card)
        -> DensePowerSetDomain
    {
        DensePowerSetDomain cd(card);
        cd._bt = 0;
        cd._set.resize(card);
        for (; first != last; ++first) cd._set.set(*first);
        cd.normalize();
        return cd;
    }

  private:
    auto normalize() -> void
    {
        if (_bt != 0) _set.clear();
        // only need to normalize top
        if (_bt == 0 && _cardinality == _set.count())
        {
            _bt = 1;
            _set.clear();
        }
    }
    static auto create_set(const boost::dynamic_bitset<> &bs, std::size_t card)
        -> DensePowerSetDomain
    {
        DensePowerSetDomain cd(card);
        cd._bt  = 0;
        cd._set = bs;
        cd.normalize();
        return cd;
    }

  private:
    DensePowerSetDomain(std::size_t card) : _cardinality(card) {}

  public:
    auto cardinality() const -> std::size_t { return _cardinality; }
    auto contains(std::size_t i) const -> bool
    {
        if (bottom()) return false;
        if (top()) return true;
        return _set[i];
    }
    auto add_element(std::size_t i)
    {
        if (top()) return;
        if (bottom())
        {
            _bt = 0;
            _set.resize(_cardinality);
            _set.set(i);
            return;
        }
        _set.set(i);
        normalize();
    }
    //
    auto bottom() const -> bool { return _bt < 0; }
    auto top() const -> bool { return _bt > 0; }
    auto set_bottom() -> void
    {
        _bt = -1;
        _set.clear();
    }
    auto set_top() -> void
    {
        _bt = 1;
        _set.clear();
    }
    //
    auto operator==(const DensePowerSetDomain &other) const -> bool = default;
    auto operator<=(const DensePowerSetDomain &other) const -> bool
    {
        if (_cardinality != other._cardinality)
            throw RuntimeError("bad universe");
        if (bottom() || other.top()) return true;
        if (top() || other.bottom()) return false;
        return _set.is_subset_of(other._set);
    }
    //
    auto join(const DensePowerSetDomain &other) const -> DensePowerSetDomain
    {
        if (_cardinality != other._cardinality)
            throw RuntimeError("bad universe");
        if (bottom()) return other;
        if (other.bottom()) return *this;
        if (top() || other.top()) return create_top(_cardinality);
        return create_set(_set | other._set, _cardinality);
    }
    auto meet(const DensePowerSetDomain &other) const -> DensePowerSetDomain
    {
        if (_cardinality != other._cardinality)
            throw RuntimeError("bad universe");
        if (bottom() || other.bottom()) return create_bottom(_cardinality);
        if (top()) return other;
        if (other.top()) return *this;
        return create_set(_set & other._set, _cardinality);
    }
    //
    auto widening(const DensePowerSetDomain &other) const -> DensePowerSetDomain
    {
        return join(other);
    }
    auto narrowing(const DensePowerSetDomain &other) const
        -> DensePowerSetDomain
    {
        return meet(other);
    }
    //
    static auto generalized_join(const std::vector<DensePowerSetDomain> &S)
        -> DensePowerSetDomain
    {
        if (S.empty()) throw RuntimeError("bad join");
        for (const auto &s : S)
            if (s._cardinality != S[0]._cardinality)
                throw RuntimeError("bad universe");
        DensePowerSetDomain c = create_bottom(S[0]._cardinality);
        for (const auto &s : S) c = c.join(s);
        return c;
    }
    static auto generalized_meet(const std::vector<DensePowerSetDomain> &S)
        -> DensePowerSetDomain
    {
        if (S.empty()) throw RuntimeError("bad meet");
        for (const auto &s : S)
            if (s._cardinality != S[0]._cardinality)
                throw RuntimeError("bad universe");
        DensePowerSetDomain c = create_top(S[0]._cardinality);
        for (const auto &s : S) c = c.meet(s);
        return c;
    }

    friend auto operator<<(std::ostream &os, const DensePowerSetDomain &d)
        -> std::ostream &
    {
        switch (d._bt)
        {
        case -1: os << "Bot"; break;
        case 1: os << "Top"; break;
        default: os << d._set; break;
        }
        return os;
    }

  private:
    int _bt = 1;
    boost::dynamic_bitset<> _set;
    std::size_t _cardinality;
};
}  // namespace amber
#endif