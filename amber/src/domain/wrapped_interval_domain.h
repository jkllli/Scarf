#ifndef AMBER_ANALYSIS_WRAPPED_INTERVAL_DOMAIN_H
#define AMBER_ANALYSIS_WRAPPED_INTERVAL_DOMAIN_H

#include <cstdint>
#include <cstddef>
#include <vector>
#include <numeric>
#include <iostream>
#include <algorithm>
#include "../error_handling.h"
#include "../utility/fixed_width_integer.h"
#include "bool_domain.h"
#include "chain_domain.h"

namespace amber
{
// a poset
// wrapped interval [l,u], width is given by parameter
// so, when concern about bit operations or operations on the inverval itself, think the wrapped interval as a ring of bit vectors (unsigned),
// when concern about arithematic operations, think the wrapped interval as a ring of 2's complements (signed)
// this is a pseudo domain
class WrappedIntervalDomain
{
  public:
    // int_t is an integer type that can represent all values of all operations of two fixed-width integers
    // if we want to represent the result of multiplication of two 32-bit integer, we need int_t at least 64 bits
    // analogously, if you want to do 64-bit integer arithmetic, you need int_t at least 128 bits
    // TODO: use 128-bit int_t to support width <= 64
    using int_t = std::uint64_t;

  private:
    //
    static auto wrapped_leq(int_t a, int_t b, int_t x, std::size_t w) -> bool
    {
        // a <= b w.r.t. x iff (a-x) <= (b-x)
        return modular_sub(a, x, w) <= modular_sub(b, x, w);
    }
    static auto gap(const WrappedIntervalDomain &s,
                    const WrappedIntervalDomain &t) -> WrappedIntervalDomain
    {
        if (s._width != t._width) throw RuntimeError("bad interval");
        if (!t.contains(s._upper_bound) && !s.contains(t._lower_bound))
            return create_interval(t._lower_bound, s._upper_bound, s._width)
                .complement();
        return create_bottom(s._width);
    }
    static auto extend(const WrappedIntervalDomain &s,
                       const WrappedIntervalDomain &t) -> WrappedIntervalDomain
    {
        if (s._width != t._width) throw RuntimeError("bad interval");
        if (t.includes(s)) return t;
        if (s.includes(t)) return s;
        if (t.includes(s.complement())) return create_top(s._width);
        return create_interval(s._lower_bound, t._upper_bound, s._width);
    }
    static auto bigger(const WrappedIntervalDomain &s,
                       const WrappedIntervalDomain &t) -> WrappedIntervalDomain
    {
        if (s._width != t._width) throw RuntimeError("bad interval");
        if (t.cardinality() > s.cardinality()) return t;
        return s;
    }
    static auto overlap(const WrappedIntervalDomain &s,
                        const WrappedIntervalDomain &t) -> bool
    {
        if (s._width != t._width) throw RuntimeError("bad interval");
        return s.top() || t.top()
               || wrapped_leq(
                   t._lower_bound, s._upper_bound, s._lower_bound, s._width);
    }
    auto intersect(const WrappedIntervalDomain &other) const
        -> std::vector<WrappedIntervalDomain>
    {
        if (_width != other._width) throw RuntimeError("bad interval");
        if (bottom() || other.bottom()) return {};
        if (top() || *this == other) return { other };
        if (other.top()) return { *this };

        auto a      = _lower_bound;
        auto b      = _upper_bound;
        auto c      = other._lower_bound;
        auto d      = other._upper_bound;
        bool a_in_t = other.contains(a);
        bool b_in_t = other.contains(b);
        bool c_in_s = contains(c);
        bool d_in_s = contains(d);

        // case b
        if (a_in_t && b_in_t && c_in_s && d_in_s)
            return { create_interval(a, d, _width),
                     create_interval(c, b, _width) };
        // case a
        if (a_in_t && b_in_t) return { *this };
        if (c_in_s && d_in_s) return { other };
        // case c
        if (a_in_t && d_in_s && !b_in_t && !c_in_s)
            return { create_interval(a, d, _width) };
        if (b_in_t && c_in_s && !a_in_t && !d_in_s)
            return { create_interval(c, b, _width) };

        return {};
    }
    auto nsplit() const -> std::vector<WrappedIntervalDomain>
    {
        int_t north_lb =
            truncate_to(static_cast<int_t>(-1), _width) >> 1;  // 01^(w-1)
        int_t north_ub = truncate_to(~north_lb, _width);       // 10^(w-1)
        int_t south_lb = truncate_to(static_cast<int_t>(-1), _width);  // 1^w
        int_t south_ub = truncate_to(static_cast<int_t>(0), _width);   // 0^w
        if (bottom()) return {};
        if (top())
            return { create_interval(south_ub, north_lb, _width),
                     create_interval(north_ub, south_lb, _width) };

        WrappedIntervalDomain np = create_interval(north_lb, north_ub, _width);
        if (!includes(np))
            return { *this };
        else
            return { create_interval(_lower_bound, north_lb, _width),
                     create_interval(north_ub, _upper_bound, _width) };
    }
    auto ssplit() const -> std::vector<WrappedIntervalDomain>
    {
        int_t north_lb =
            truncate_to(static_cast<int_t>(-1), _width) >> 1;  // 01^(w-1)
        int_t north_ub = truncate_to(~north_lb, _width);       // 10^(w-1)
        int_t south_lb = truncate_to(static_cast<int_t>(-1), _width);  // 1^w
        int_t south_ub = truncate_to(static_cast<int_t>(0), _width);   // 0^w
        if (bottom()) return {};
        if (top())
            return { create_interval(north_ub, south_lb, _width),
                     create_interval(south_ub, north_lb, _width) };

        WrappedIntervalDomain sp = create_interval(south_lb, south_ub, _width);
        if (!includes(sp))
            return { *this };
        else
            return { create_interval(_lower_bound, south_lb, _width),
                     create_interval(south_ub, _upper_bound, _width) };
    }
    auto cut() const -> std::vector<WrappedIntervalDomain>
    {
        std::vector<WrappedIntervalDomain> result;
        auto splited = nsplit();
        for (const auto &v : splited)
        {
            auto tmp = v.ssplit();
            for (const auto &j : tmp) result.push_back(j);
        }
        return result;
    }
    static auto udiv(const WrappedIntervalDomain &s,
                     const WrappedIntervalDomain &t) -> WrappedIntervalDomain
    {
        // assume width is same, not top or bottom, t !contains 0
        return create_interval(
            modular_udiv(s._lower_bound, t._upper_bound, s._width),
            modular_udiv(s._upper_bound, t._lower_bound, s._width),
            s._width);
    }
    static auto sdiv(const WrappedIntervalDomain &s,
                     const WrappedIntervalDomain &t) -> WrappedIntervalDomain
    {
        // assume width is same, not top or bottom, t !contains 0
        auto msb_a = msb(s._lower_bound, s._width);
        auto msb_c = msb(t._lower_bound, s._width);
        if (msb_a == 0 && msb_c == 0)
        {
            return create_interval(
                modular_sdiv(s._lower_bound, t._upper_bound, s._width),
                modular_sdiv(s._upper_bound, t._lower_bound, s._width),
                s._width);
        }
        if (msb_a == 1 && msb_c == 1)
        {
            return create_interval(
                modular_sdiv(s._upper_bound, t._lower_bound, s._width),
                modular_sdiv(s._lower_bound, t._upper_bound, s._width),
                s._width);
        }
        if (msb_a == 0 && msb_c == 1)
        {
            return create_interval(
                modular_sdiv(s._upper_bound, t._upper_bound, s._width),
                modular_sdiv(s._lower_bound, t._lower_bound, s._width),
                s._width);
        }
        if (msb_a == 1 && msb_c == 0)
        {
            return create_interval(
                modular_sdiv(s._lower_bound, t._lower_bound, s._width),
                modular_sdiv(s._upper_bound, t._upper_bound, s._width),
                s._width);
        }
        throw RuntimeError("undefined case");
    }
    auto trunc(std::size_t new_width) const -> WrappedIntervalDomain
    {
        if (new_width > _width) throw RuntimeError("bad trunc");
        if (bottom()) return create_bottom(new_width);
        if (top()) return create_top(new_width);
        if (_width == new_width) return *this;

        auto a       = _lower_bound;
        auto b       = _upper_bound;
        auto a_trunc = truncate_to(a, new_width);
        auto b_trunc = truncate_to(b, new_width);
        if (ashr(a, new_width, _width) == ashr(b, new_width, _width)
            && a_trunc <= b_trunc)
            return create_interval(a_trunc, b_trunc, new_width);
        if (truncate_to(ashr(a, new_width, _width) + 1, _width)
                == truncate_to(ashr(b, new_width, _width), _width)
            && !(a_trunc <= b_trunc))
            return create_interval(a_trunc, b_trunc, new_width);

        return create_top(new_width);
    }

  public:
    static auto create_bottom(std::size_t width) -> WrappedIntervalDomain
    {
        WrappedIntervalDomain wi(width);
        wi._bt = -1;
        return wi;
    }
    static auto create_top(std::size_t width) -> WrappedIntervalDomain
    {
        WrappedIntervalDomain wi(width);
        wi._bt = 1;
        return wi;
    }
    static auto create_singleton(int_t v, std::size_t width)
        -> WrappedIntervalDomain
    {
        WrappedIntervalDomain wi(width);
        wi._bt          = 0;
        wi._lower_bound = truncate_to(v, width);
        wi._upper_bound = truncate_to(v, width);
        return wi;
    }
    static auto create_interval(int_t lb, int_t ub, std::size_t w)
        -> WrappedIntervalDomain
    {
        WrappedIntervalDomain wi(w);
        wi._bt          = 0;
        wi._lower_bound = truncate_to(lb, w);
        wi._upper_bound = truncate_to(ub, w);
        if (wi._lower_bound
            == modular_add(wi._upper_bound, static_cast<int_t>(1), w))
        {
            wi._lower_bound = 0;
            wi._upper_bound = truncate_to(static_cast<int_t>(-1), w);
        }
        return wi;
    }

  private:
    //
    WrappedIntervalDomain(std::size_t width) : _width(width) {}

  public:
    auto stride() const -> int_t
    {
        if (bottom()) throw RuntimeError("invalid value");
        return 1;
    }
    auto lower_bound() const -> int_t
    {
        if (top() || bottom()) throw RuntimeError("invalid value");
        return _lower_bound;
    }
    auto upper_bound() const -> int_t
    {
        if (top() || bottom()) throw RuntimeError("invalid value");
        return _upper_bound;
    }
    auto width() const -> std::size_t { return _width; }
    //
    auto bottom() const -> bool { return _bt < 0; }
    auto top() const -> bool { return _bt > 0; }
    auto set_bottom()
    {
        _bt          = -1;
        _lower_bound = 0;
        _upper_bound = 0;
    }
    auto set_top()
    {
        _bt          = 1;
        _lower_bound = 0;
        _upper_bound = 0;
    }
    //
    auto operator==(const WrappedIntervalDomain &) const -> bool = default;
    auto operator<=(const WrappedIntervalDomain &other) const -> bool
    {
        return other.includes(*this);
    }
    //
    auto cardinality() const -> int_t
    {
        if (_width + 1 > sizeof(int_t) * 8) throw RuntimeError("bad width");
        if (bottom()) return 0;
        if (top())
            return truncate_to(static_cast<int_t>(-1),
                               _width) + 1;  // 2^w
        return modular_add(modular_sub(_upper_bound, _lower_bound, _width),
                           static_cast<int_t>(1),
                           _width);
    }
    auto complement() const -> WrappedIntervalDomain
    {
        if (bottom()) return create_top(_width);
        if (top()) return create_bottom(_width);
        return create_interval(
            modular_add(_upper_bound, static_cast<int_t>(1), _width),
            modular_sub(_lower_bound, static_cast<int_t>(1), _width),
            _width);
    }
    // membership
    auto contains(int_t v) const -> bool
    {
        if (bottom()) return false;
        if (top()) return true;
        v = truncate_to(v, _width);
        return wrapped_leq(v, _upper_bound, _lower_bound, _width);
    }
    // weak ordering
    auto includes(const WrappedIntervalDomain &other) const -> bool
    {
        if (_width != other._width) throw RuntimeError("bad interval");
        if (other.bottom() || top() || *this == other) return true;
        if (other.top() || bottom()) return false;

        return contains(other._lower_bound) && contains(other._upper_bound)
               && (!other.contains(_lower_bound)
                   || !other.contains(_upper_bound));
    }
    // not monotone
    auto over_join(const WrappedIntervalDomain &other) const
        -> WrappedIntervalDomain
    {
        if (_width != other._width) throw RuntimeError("bad interval");
        // case a
        if (includes(other)) return *this;
        if (other.includes(*this)) return other;

        auto a      = _lower_bound;
        auto b      = _upper_bound;
        auto c      = other._lower_bound;
        auto d      = other._upper_bound;
        bool a_in_t = other.contains(a);
        bool b_in_t = other.contains(b);
        bool c_in_s = contains(c);
        bool d_in_s = contains(d);
        // case b
        if (a_in_t && b_in_t && c_in_s && d_in_s) return create_top(_width);
        // case c
        if (b_in_t && c_in_s) return create_interval(a, d, _width);
        if (d_in_s && a_in_t) return create_interval(c, b, _width);
        // case d
        WrappedIntervalDomain bc = create_interval(b, c, _width);
        WrappedIntervalDomain da = create_interval(d, a, _width);
        if (bc.cardinality() < da.cardinality()
            || (bc.cardinality() == da.cardinality() && a <= c))
            return create_interval(a, d, _width);
        else
            return create_interval(c, b, _width);

        throw RuntimeError("undefined case");
    }
    auto over_meet(const WrappedIntervalDomain &other) const
        -> WrappedIntervalDomain
    {
        if (_width != other._width) throw RuntimeError("bad interval");
        // case a
        if (includes(other)) return other;
        if (other.includes(*this)) return *this;

        auto a      = _lower_bound;
        auto b      = _upper_bound;
        auto c      = other._lower_bound;
        auto d      = other._upper_bound;
        bool a_in_t = other.contains(a);
        bool b_in_t = other.contains(b);
        bool c_in_s = contains(c);
        bool d_in_s = contains(d);
        // case d
        if (!a_in_t && !b_in_t && !c_in_s && !d_in_s)
            return create_bottom(_width);
        // case c
        if (b_in_t && c_in_s && !a_in_t && !d_in_s)
            return create_interval(c, b, _width);
        if (d_in_s && a_in_t && !c_in_s && !b_in_t)
            return create_interval(a, d, _width);
        // case b
        if (cardinality() < other.cardinality()
            || (cardinality() == cardinality() && a <= c))
            return *this;
        else
            return other;

        throw RuntimeError("undefined case");
    }
    auto under_meet(const WrappedIntervalDomain &other) const
        -> WrappedIntervalDomain
    {
        if (_width != other._width) throw RuntimeError("bad interval");
        return complement().over_join(other.complement()).complement();
    }
    auto under_join(const WrappedIntervalDomain &other) const
        -> WrappedIntervalDomain
    {
        if (_width != other._width) throw RuntimeError("bad interval");
        return complement().over_meet(other.complement()).complement();
    }
    //
    auto widening(const WrappedIntervalDomain &other) const
        -> WrappedIntervalDomain
    {
        if (_width != other._width) throw RuntimeError("bad interval");
        // [u,v].[x,y]
        if (bottom()) return other;
        if (other.bottom()) return *this;
        if (top() || other.top()) return create_top(_width);
        if (includes(other)) return *this;
        if (cardinality() >= (static_cast<int_t>(1) << (_width - 1)))
            return create_top(_width);

        auto u = _lower_bound;
        auto v = _upper_bound;
        auto x = other._lower_bound;
        auto y = other._upper_bound;
        if (other.contains(u) && other.contains(v))
            return other.over_join(create_interval(
                x,
                modular_add(
                    modular_sub(modular_add(x, 2 * v, _width), 2 * u, _width),
                    static_cast<int_t>(1),
                    _width),
                _width));
        WrappedIntervalDomain joined = over_join(other);
        if (joined.bottom() || joined.top()) return create_top(_width);
        if (joined._lower_bound == u && joined._upper_bound == y)
        {
            return joined.over_join(
                create_interval(u,
                                modular_add(modular_sub(2 * v, u, _width),
                                            static_cast<int_t>(1),
                                            _width),
                                _width));
        }
        if (joined._lower_bound == x && joined._upper_bound == v)
        {
            return joined.over_join(
                create_interval(modular_sub(modular_sub(2 * u, v, _width),
                                            static_cast<int_t>(1),
                                            _width),
                                v,
                                _width));
        }
        return create_top(_width);
    }
    auto narrowing(const WrappedIntervalDomain &other) const
        -> WrappedIntervalDomain
    {
        return over_meet(other);
    }
    // generalized-join, not monotone
    static auto
        generalized_over_join(const std::vector<WrappedIntervalDomain> &S)
            -> WrappedIntervalDomain
    {
        if (S.empty()) throw RuntimeError("bad join");
        std::size_t width = S[0]._width;
        for (const auto &s : S)
            if (s._width != width) throw RuntimeError("bad width");

        std::vector<WrappedIntervalDomain> _S;
        for (const auto &s : S)
        {
            if (s.top()) return create_top(width);
            if (!s.bottom()) _S.push_back(s);
        }
        if (_S.size() == 0) return create_bottom(width);
        if (_S.size() == 1) return _S[0];
        if (_S.size() == 2) return _S[0].over_join(_S[1]);

        WrappedIntervalDomain f = create_bottom(width);
        WrappedIntervalDomain g = create_bottom(width);

        std::sort(_S.begin(),
                  _S.end(),
                  [](const WrappedIntervalDomain &lhs,
                     const WrappedIntervalDomain &rhs) -> bool {
                      return lhs.lower_bound() < rhs.lower_bound();
                  });
        for (const auto &s : _S)
        {
            if (s.top()
                || wrapped_leq(s._upper_bound, s._lower_bound, 0, s._width))
                f = extend(f, s);
        }
        for (const auto &s : _S)
        {
            g = bigger(g, gap(f, s));
            f = extend(f, s);
        }
        return bigger(g, f.complement()).complement();
    }
    static auto generalized_join(const std::vector<WrappedIntervalDomain> &S)
        -> WrappedIntervalDomain
    {
        return generalized_over_join(S);
    }
    static auto generalized_under_join(std::vector<WrappedIntervalDomain> S)
        -> WrappedIntervalDomain
    {
        if (S.empty()) throw RuntimeError("bad join");
        std::size_t width = S[0]._width;
        for (const auto &s : S)
            if (s._width != width) throw RuntimeError("bad width");

        std::sort(S.begin(),
                  S.end(),
                  [](const WrappedIntervalDomain &lhs,
                     const WrappedIntervalDomain &rhs) -> bool {
                      return lhs.lower_bound() < rhs.lower_bound();
                  });
        if (S.empty()) return create_bottom(width);

        WrappedIntervalDomain f0 = S[0];
        std::size_t i            = 1;
        while (i < S.size() && overlap(f0, S[i]))
        {
            f0 = extend(f0, S[i]);
            i += 1;
        }
        WrappedIntervalDomain f = f0;
        WrappedIntervalDomain p = f;
        while (i < S.size())
        {
            if (overlap(f, S[i]))
                f = extend(f, S[i]);
            else
            {
                p = bigger(p, f);
                f = S[i];
            }
            i += 1;
        }
        if (overlap(f, f0)) f = extend(f, f0);
        return bigger(f, p);
    }
    static auto generalized_over_meet(std::vector<WrappedIntervalDomain> S)
        -> WrappedIntervalDomain
    {
        return generalized_under_join(S).complement();
    }
    static auto generalized_meet(const std::vector<WrappedIntervalDomain> &S)
        -> WrappedIntervalDomain
    {
        return generalized_over_meet(S);
    }
    static auto generalized_under_meet(std::vector<WrappedIntervalDomain> S)
        -> WrappedIntervalDomain
    {
        return generalized_over_join(S).complement();
    }
    auto difference(const WrappedIntervalDomain &other) const
        -> WrappedIntervalDomain
    {
        return over_meet(other.complement());
    }
    // integer arithmetic
    auto int_add(const WrappedIntervalDomain &other) const
        -> WrappedIntervalDomain
    {
        if (_width != other._width) throw RuntimeError("bad interval");
        if (bottom() || other.bottom()) return create_bottom(_width);
        if (top() || other.top()) return create_top(_width);
        if (cardinality() + other.cardinality()
            <= create_top(_width).cardinality())
            return create_interval(
                modular_add(_lower_bound, other._lower_bound, _width),
                modular_add(_upper_bound, other._upper_bound, _width),
                _width);
        return create_top(_width);
    }
    auto int_sub(const WrappedIntervalDomain &other) const
        -> WrappedIntervalDomain
    {
        if (_width != other._width) throw RuntimeError("bad interval");
        if (bottom() || other.bottom()) return create_bottom(_width);
        if (top() || other.top()) return create_top(_width);
        if (cardinality() + other.cardinality()
            <= create_top(_width).cardinality())
            return create_interval(
                modular_sub(_lower_bound, other._upper_bound, _width),
                modular_sub(_upper_bound, other._lower_bound, _width),
                _width);
        return create_top(_width);
    }
    auto int_mul(const WrappedIntervalDomain &other) const
        -> WrappedIntervalDomain
    {
        if (_width != other._width) throw RuntimeError("bad interval");
        if (_width * 2 > sizeof(int_t) * 8) throw RuntimeError("bad width");

        int_t top_card = create_top(_width).cardinality();
        std::vector<WrappedIntervalDomain> S;
        auto cut_s = cut();
        auto cut_t = other.cut();
        for (const auto &u : cut_s)
        {
            for (const auto &v : cut_t)
            {
                auto a                     = u._lower_bound;
                auto b                     = u._upper_bound;
                auto c                     = v._lower_bound;
                auto d                     = v._upper_bound;
                WrappedIntervalDomain u_wi = create_top(_width);
                if (b * d - a * c < top_card)
                    u_wi = create_interval(modular_mul(a, c, _width),
                                           modular_mul(b, d, _width),
                                           _width);

                WrappedIntervalDomain s_wi = create_top(_width);
                auto msb_a                 = msb(a, _width);
                auto msb_b                 = msb(b, _width);
                auto msb_c                 = msb(c, _width);
                auto msb_d                 = msb(d, _width);
                if (msb_a == msb_b && msb_b == msb_c && msb_c == msb_d
                    && b * d - a * c < top_card)
                    s_wi = create_interval(modular_mul(a, c, _width),
                                           modular_mul(b, d, _width),
                                           _width);
                if (msb_a == msb_b && msb_b == 1 && msb_c == msb_d && msb_d == 0
                    && b * c - a * d < top_card)
                    s_wi = create_interval(modular_mul(a, d, _width),
                                           modular_mul(b, c, _width),
                                           _width);
                if (msb_a == msb_b && msb_b == 0 && msb_c == msb_d && msb_d == 1
                    && a * d - b * c < top_card)
                    s_wi = create_interval(modular_mul(b, c, _width),
                                           modular_mul(a, d, _width),
                                           _width);
                auto intersection = u_wi.intersect(s_wi);
                for (const auto &m : intersection) S.push_back(m);
            }
        }
        if (S.empty()) return create_bottom(_width);
        return generalized_over_join(S);
    }
    auto int_udiv(const WrappedIntervalDomain &other) const
        -> WrappedIntervalDomain
    {
        if (_width != other._width) throw RuntimeError("bad interval");

        WrappedIntervalDomain zero = create_interval(
            static_cast<int_t>(0), static_cast<int_t>(0), _width);
        std::vector<WrappedIntervalDomain> S;
        auto ssplit_s = ssplit();
        auto ssplit_t = other.ssplit();
        for (const auto &u : ssplit_s)
        {
            for (auto &v : ssplit_t)
            {
                v = v.difference(zero);
                S.push_back(udiv(u, v));
            }
        }
        if (S.empty()) return create_bottom(_width);
        return generalized_over_join(S);
    }
    auto int_sdiv(const WrappedIntervalDomain &other) const
        -> WrappedIntervalDomain
    {
        if (_width != other._width) throw RuntimeError("bad interval");

        WrappedIntervalDomain zero = create_interval(
            static_cast<int_t>(0), static_cast<int_t>(0), _width);
        std::vector<WrappedIntervalDomain> S;
        auto cut_s = cut();
        auto cut_t = other.cut();
        for (const auto &u : cut_s)
        {
            for (auto &v : cut_t)
            {
                v = v.difference(zero);
                S.push_back(sdiv(u, v));
            }
        }
        if (S.empty()) return create_bottom(_width);
        return generalized_over_join(S);
    }
    auto int_urem(const WrappedIntervalDomain &other) const
        -> WrappedIntervalDomain
    {
        if (_width != other._width) throw RuntimeError("bad interval");

        WrappedIntervalDomain zero = create_interval(
            static_cast<int_t>(0), static_cast<int_t>(0), _width);
        std::vector<WrappedIntervalDomain> S;
        auto ssplit_s = ssplit();
        auto ssplit_t = other.ssplit();
        for (const auto &u : ssplit_s)
        {
            for (auto &v : ssplit_t)
            {
                v                         = v.difference(zero);
                WrappedIntervalDomain udv = udiv(u, v);
                if (udv.cardinality() == 1)
                {
                    S.push_back(u.int_sub(udv.int_mul(v)));
                }
                else
                {
                    S.push_back(create_interval(
                        static_cast<int_t>(0), v._upper_bound - 1, _width));
                }
            }
        }
        if (S.empty()) return create_bottom(_width);
        return generalized_over_join(S);
    }
    auto int_srem(const WrappedIntervalDomain &other) const
        -> WrappedIntervalDomain
    {
        if (_width != other._width) throw RuntimeError("bad interval");

        WrappedIntervalDomain zero = create_interval(
            static_cast<int_t>(0), static_cast<int_t>(0), _width);
        std::vector<WrappedIntervalDomain> S;
        auto ssplit_s = ssplit();
        auto ssplit_t = other.ssplit();
        for (const auto &u : ssplit_s)
        {
            for (auto &v : ssplit_t)
            {
                v                         = v.difference(zero);
                WrappedIntervalDomain udv = sdiv(u, v);
                if (udv.cardinality() == 1)
                {
                    S.push_back(u.int_sub(udv.int_mul(v)));
                }
                else
                {
                    // note that sign(srem(n,k)) == sign(n), and srem is rounding towards zero
                    auto msb_u = msb(u._lower_bound, _width);
                    auto msb_v = msb(v._lower_bound, _width);
                    if (msb_u == 0 && msb_v == 0)
                        S.push_back(create_interval(
                            static_cast<int_t>(0), v._upper_bound - 1, _width));
                    else if (msb_u == 1 && msb_v == 1)
                        S.push_back(create_interval(
                            v._lower_bound + 1, static_cast<int_t>(0), _width));
                    else if (msb_u == 0 && msb_v == 1)
                        S.push_back(create_interval(static_cast<int_t>(0),
                                                    -v._lower_bound - 1,
                                                    _width));
                    else if (msb_u == 1 && msb_v == 0)
                        S.push_back(create_interval(-v._upper_bound + 1,
                                                    static_cast<int_t>(0),
                                                    _width));
                }
            }
        }
        if (S.empty()) return create_bottom(_width);
        return generalized_over_join(S);
    }
    auto int_neg() const -> WrappedIntervalDomain
    {
        WrappedIntervalDomain zero = create_interval(
            static_cast<int_t>(0), static_cast<int_t>(0), _width);
        return zero.int_sub(*this);
    }
    // bit manipulation
    auto bit_neg() const -> WrappedIntervalDomain
    {
        if (bottom()) return create_bottom(_width);
        if (top()) return create_top(_width);

        return create_interval(truncate_to(~_upper_bound, _width),
                               truncate_to(~_lower_bound, _width),
                               _width);
    }
    auto bit_or(const WrappedIntervalDomain &other) const
        -> WrappedIntervalDomain
    {
        if (_width != other._width) throw RuntimeError("bad interval");

        std::vector<WrappedIntervalDomain> S;
        auto ssplit_s = ssplit();
        auto ssplit_t = other.ssplit();
        for (const auto &u : ssplit_s)
        {
            for (auto &v : ssplit_t)
            {
                // need to split at south pole, since we assume that lb < ub (as unsigned)
                S.push_back(create_interval(interval_min_or(u._lower_bound,
                                                            u._upper_bound,
                                                            v._lower_bound,
                                                            v._upper_bound,
                                                            _width),
                                            interval_max_or(u._lower_bound,
                                                            u._upper_bound,
                                                            v._lower_bound,
                                                            v._upper_bound,
                                                            _width),
                                            _width));
            }
        }
        if (S.empty()) return create_bottom(_width);
        return generalized_over_join(S);
    }
    auto bit_and(const WrappedIntervalDomain &other) const
        -> WrappedIntervalDomain
    {
        // a & b = ~(~a|~b)
        return bit_neg().bit_or(other.bit_neg()).bit_neg();
    }
    auto bit_xor(const WrappedIntervalDomain &other) const
        -> WrappedIntervalDomain
    {
        // a ^ b = ~(~a|b)|~(a|~b)
        return bit_neg().bit_or(other).bit_neg().bit_or(
            bit_or(other.bit_neg()).bit_neg());
    }
    auto int_sext(std::size_t new_width) const -> WrappedIntervalDomain
    {
        if (new_width < _width) throw RuntimeError("bad extend");
        if (_width == new_width) return *this;
        if (bottom()) return create_bottom(new_width);
        // not continuous at north pole
        auto nsplit_s = nsplit();
        std::vector<WrappedIntervalDomain> S;
        for (const auto &u : nsplit_s)
        {
            S.push_back(
                create_interval(sext(u._lower_bound, u._width, new_width),
                                sext(u._upper_bound, u._width, new_width),
                                new_width));
        }
        if (S.empty()) return create_bottom(new_width);
        return generalized_over_join(S);
    }
    auto int_zext(std::size_t new_width) const -> WrappedIntervalDomain
    {
        if (new_width < _width) throw RuntimeError("bad extend");
        if (_width == new_width) return *this;
        if (bottom()) return create_bottom(new_width);
        // not continuous at south pole
        auto ssplit_s = ssplit();
        std::vector<WrappedIntervalDomain> S;
        for (const auto &u : ssplit_s)
        {
            S.push_back(
                create_interval(zext(u._lower_bound, u._width, new_width),
                                zext(u._upper_bound, u._width, new_width),
                                new_width));
        }
        if (S.empty()) return create_bottom(new_width);
        return generalized_over_join(S);
    }
    auto bit_lsl(const WrappedIntervalDomain &other) const
        -> WrappedIntervalDomain
    {
        if (bottom() || other.bottom()) return create_bottom(_width);
        if (other.top()) return create_top(_width);

        auto fixed_lsl = [this](int_t k) -> WrappedIntervalDomain {
            // this can't be bottom
            if (k == 0) return *this;
            if (k >= _width) return create_bottom(_width);  // undefined
            auto ab = trunc(_width - k);
            if (ab.top() || ab.bottom())
                return create_interval(
                    static_cast<int_t>(0),
                    truncate_to(static_cast<int_t>(-1), _width) << k,
                    _width);
            return create_interval(
                ab._lower_bound << k, ab._upper_bound << k, _width);
        };

        std::vector<WrappedIntervalDomain> S;
        for (int_t shift_cnt = other._lower_bound;
             wrapped_leq(shift_cnt,
                         other._upper_bound,
                         other._lower_bound,
                         other._width);
             shift_cnt =
                 modular_add(shift_cnt, static_cast<int_t>(1), other._width))
        {
            S.push_back(fixed_lsl(shift_cnt));
            if (shift_cnt == other._upper_bound) break;
        }
        if (S.empty()) return create_bottom(_width);
        return generalized_over_join(S);
    }
    auto bit_lsr(const WrappedIntervalDomain &other) const
        -> WrappedIntervalDomain
    {
        if (bottom() || other.bottom()) return create_bottom(_width);
        if (other.top()) return create_top(_width);

        auto fixed_lsr = [this](int_t k) -> WrappedIntervalDomain {
            // this can't be bottom
            if (k == 0) return *this;
            if (k >= _width) return create_bottom(_width);  // undefined
            WrappedIntervalDomain sp =
                create_interval(truncate_to(static_cast<int_t>(-1), _width),
                                truncate_to(static_cast<int_t>(0), _width),
                                _width);
            if (includes(sp))  // this also handles top
                return create_interval(
                    static_cast<int_t>(0),
                    truncate_to(static_cast<int_t>(-1), _width) >> k,
                    _width);

            return create_interval(
                _lower_bound >> k, _upper_bound >> k, _width);
        };

        std::vector<WrappedIntervalDomain> S;
        for (int_t shift_cnt = other._lower_bound;
             wrapped_leq(shift_cnt,
                         other._upper_bound,
                         other._lower_bound,
                         other._width);
             shift_cnt =
                 modular_add(shift_cnt, static_cast<int_t>(1), other._width))
        {
            S.push_back(fixed_lsr(shift_cnt));
            if (shift_cnt == other._upper_bound) break;
        }
        if (S.empty()) return create_bottom(_width);
        return generalized_over_join(S);
    }
    auto bit_asr(const WrappedIntervalDomain &other) const
        -> WrappedIntervalDomain
    {
        if (bottom() || other.bottom()) return create_bottom(_width);
        if (other.top()) return create_top(_width);

        auto fixed_asr = [this](int_t k) -> WrappedIntervalDomain {
            // this can't be bottom
            if (k == 0) return *this;
            if (k >= _width) return create_bottom(_width);  // undefined

            int_t north_lb =
                truncate_to(static_cast<int_t>(-1), _width) >> 1;  // 01^(w-1)
            int_t north_ub = truncate_to(~north_lb, _width);       // 10^(w-1)
            WrappedIntervalDomain np =
                create_interval(north_lb, north_ub, _width);
            if (includes(np))  // this also handles top
            {
                int_t mask = truncate_to(static_cast<int_t>(-1), _width) >> k;
                return create_interval(~mask, mask, _width);
            }

            return create_interval(ashr(_lower_bound, k, _width),
                                   ashr(_upper_bound, k, _width),
                                   _width);
        };

        std::vector<WrappedIntervalDomain> S;
        for (int_t shift_cnt = other._lower_bound;
             wrapped_leq(shift_cnt,
                         other._upper_bound,
                         other._lower_bound,
                         other._width);
             shift_cnt =
                 modular_add(shift_cnt, static_cast<int_t>(1), other._width))
        {
            S.push_back(fixed_asr(shift_cnt));
            if (shift_cnt == other._upper_bound) break;
        }
        if (S.empty()) return create_bottom(_width);
        return generalized_over_join(S);
    }
    auto bit_subpart(std::size_t a, std::size_t b) const
        -> WrappedIntervalDomain
    {
        std::size_t new_width = b - a + 1;
        if (new_width > _width || b >= _width) throw RuntimeError("bad width");
        if (bottom()) return create_bottom(new_width);
        if (top()) return create_top(new_width);

        if (a == 0) return trunc(new_width);

        WrappedIntervalDomain sh = create_interval(a, a, _width);
        return bit_lsr(sh).trunc(new_width);
    }
    auto bit_concat(const WrappedIntervalDomain &other) const
        -> WrappedIntervalDomain
    {
        std::size_t new_width = _width + other._width;
        if (new_width * 2 > sizeof(int_t) * 8) throw RuntimeError("bad width");

        // we can directly change the width, since we make sure that the unused high bits are all zero
        WrappedIntervalDomain tmp_s =
            create_interval(_lower_bound, _upper_bound, new_width);
        WrappedIntervalDomain tmp_t =
            create_interval(other._lower_bound, other._upper_bound, new_width);
        WrappedIntervalDomain sh = create_singleton(other._width, new_width);
        return tmp_s.bit_lsl(sh).bit_or(tmp_t);
    }
    // compare operations
    auto int_eq(const WrappedIntervalDomain &other) const -> BoolDomain
    {
        if (_width != other._width) throw RuntimeError("bad interval");
        if (bottom() || other.bottom()) return BoolDomain::create_bottom();
        if (top() || other.top()) return BoolDomain::create_top();

        auto intersection = intersect(other);
        if (!intersection.empty())
        {
            if (cardinality() == 1)
                return BoolDomain::create_value(true);
            else
                return BoolDomain::create_top();
        }
        else
            return BoolDomain::create_value(false);
    }
    auto int_neq(const WrappedIntervalDomain &other) const -> BoolDomain
    {
        return int_eq(other).l_not();
    }
    auto int_slt(const WrappedIntervalDomain &other) const -> BoolDomain
    {
        if (_width != other._width) throw RuntimeError("bad interval");
        if (bottom() || other.bottom()) return BoolDomain::create_bottom();
        if (top() || other.top()) return BoolDomain::create_top();

        auto splited_u    = nsplit();
        auto splited_v    = other.nsplit();
        BoolDomain result = BoolDomain::create_bottom();
        int_t pole = truncate_to(static_cast<int_t>(1) << (_width - 1), _width);
        for (const auto &u : splited_u)
        {
            for (const auto &v : splited_v)
            {
                if (wrapped_leq(u._upper_bound, v._lower_bound, pole, _width)
                    && u._upper_bound != v._lower_bound)
                    result.join(BoolDomain::create_value(true));
                if (wrapped_leq(v._upper_bound, u._lower_bound, pole, _width)
                    && u._upper_bound != v._lower_bound)
                    result.join(BoolDomain::create_value(false));
                if (wrapped_leq(v._lower_bound, u._upper_bound, pole, _width))
                {
                    if (cardinality() == 1)
                        result.join(BoolDomain::create_value(false));
                    else
                        result.join(BoolDomain::create_top());
                }
            }
        }
        return result;
    }
    auto int_lt(const WrappedIntervalDomain &other) const -> BoolDomain
    {
        if (_width != other._width) throw RuntimeError("bad interval");
        if (bottom() || other.bottom()) return BoolDomain::create_bottom();
        if (top() || other.top()) return BoolDomain::create_top();

        auto splited_u    = ssplit();
        auto splited_v    = other.ssplit();
        BoolDomain result = BoolDomain::create_bottom();
        int_t pole        = truncate_to(static_cast<int_t>(0), _width);
        for (const auto &u : splited_u)
        {
            for (const auto &v : splited_v)
            {
                if (wrapped_leq(u._upper_bound, v._lower_bound, pole, _width)
                    && u._upper_bound != v._lower_bound)
                    result.join(BoolDomain::create_value(true));
                if (wrapped_leq(v._upper_bound, u._lower_bound, pole, _width)
                    && u._upper_bound != v._lower_bound)
                    result.join(BoolDomain::create_value(false));
                if (wrapped_leq(v._lower_bound, u._upper_bound, pole, _width))
                {
                    if (cardinality() == 1)
                        result.join(BoolDomain::create_value(false));
                    else
                        result.join(BoolDomain::create_top());
                }
            }
        }
        return result;
    }
    auto int_sleq(const WrappedIntervalDomain &other) const -> BoolDomain
    {
        return int_eq(other).l_or(int_slt(other));
    }
    auto int_leq(const WrappedIntervalDomain &other) const -> BoolDomain
    {
        return int_eq(other).l_or(int_lt(other));
    }
    //
    auto int_icarry(const WrappedIntervalDomain &other) const -> BoolDomain
    {
        if (_width != other._width) throw RuntimeError("bad interval");
        if (bottom() || other.bottom()) return BoolDomain::create_bottom();
        if (top() || other.top()) return BoolDomain::create_top();

        if (_width * 2 > sizeof(int_t) * 8) throw RuntimeError("bad width");
        WrappedIntervalDomain tmp_s =
            create_interval(_lower_bound, _upper_bound, _width + 1);
        WrappedIntervalDomain tmp_t = create_interval(
            other._lower_bound, other._upper_bound, other._width + 1);
        WrappedIntervalDomain res = tmp_s.int_add(tmp_t);
        auto msb_a                = msb(res._lower_bound, _width + 1);
        auto msb_b                = msb(res._upper_bound, _width + 1);
        if (msb_a == 1 && msb_b == 1)
            return BoolDomain::create_value(true);
        else if (msb_a == 0 && msb_b == 0)
            return BoolDomain::create_value(false);
        else
            return BoolDomain::create_top();
    }
    auto int_iaddov(const WrappedIntervalDomain &other) const -> BoolDomain
    {
        if (_width != other._width) throw RuntimeError("bad interval");
        if (bottom() || other.bottom()) return BoolDomain::create_bottom();
        if (top() || other.top()) return BoolDomain::create_top();

        auto splited_u    = cut();
        auto splited_v    = other.cut();
        BoolDomain result = BoolDomain::create_bottom();
        for (const auto &u : splited_u)
        {
            // since we use cut, so only need to check lb
            auto msb_u = msb(u._lower_bound, _width);
            for (const auto &v : splited_v)
            {
                auto msb_v = msb(v._lower_bound, _width);
                if (msb_u != msb_v)
                    result.join(BoolDomain::create_value(false));
                else
                {
                    WrappedIntervalDomain uv = u.int_add(v);
                    auto msb_a               = msb(uv._lower_bound, _width);
                    auto msb_b               = msb(uv._upper_bound, _width);
                    if (msb_u == 0 && msb_a == 1 && msb_b == 1)
                        result.join(BoolDomain::create_value(true));
                    else if (msb_u == 0 && msb_a == 0 && msb_b == 0)
                        result.join(BoolDomain::create_value(false));
                    else if (msb_u == 1 && msb_a == 0 && msb_b == 0)
                        result.join(BoolDomain::create_value(true));
                    else if (msb_u == 1 && msb_a == 1 && msb_b == 1)
                        result.join(BoolDomain::create_value(false));
                    else
                        result.join(BoolDomain::create_top());
                }
            }
        }
        return result;
    }
    auto int_isubov(const WrappedIntervalDomain &other) const -> BoolDomain
    {
        if (_width != other._width) throw RuntimeError("bad interval");
        if (bottom() || other.bottom()) return BoolDomain::create_bottom();
        if (top() || other.top()) return BoolDomain::create_top();

        auto splited_u    = cut();
        auto splited_v    = other.cut();
        BoolDomain result = BoolDomain::create_bottom();
        for (const auto &u : splited_u)
        {
            // since we use cut, so only need to check lb
            auto msb_u = msb(u._lower_bound, _width);
            for (const auto &v : splited_v)
            {
                auto msb_v = msb(v._lower_bound, _width);
                if (msb_u == msb_v)
                    result.join(BoolDomain::create_value(false));
                else
                {
                    WrappedIntervalDomain uv = u.int_sub(v);
                    auto msb_a               = msb(uv._lower_bound, _width);
                    auto msb_b               = msb(uv._upper_bound, _width);
                    if (msb_u == 0 && msb_a == 1 && msb_b == 1)
                        result.join(BoolDomain::create_value(true));
                    else if (msb_u == 0 && msb_a == 0 && msb_b == 0)
                        result.join(BoolDomain::create_value(false));
                    else if (msb_u == 1 && msb_a == 0 && msb_b == 0)
                        result.join(BoolDomain::create_value(true));
                    else if (msb_u == 1 && msb_a == 1 && msb_b == 1)
                        result.join(BoolDomain::create_value(false));
                    else
                        result.join(BoolDomain::create_top());
                }
            }
        }
        return result;
    }

    friend auto operator<<(std::ostream &os, const WrappedIntervalDomain &d)
        -> std::ostream &
    {
        if (d.bottom())
        {
            os << "Bot";
            return os;
        }
        if (d.top())
        {
            os << "Top";
            return os;
        }
        os << std::hex << "[0x" << d._lower_bound << ", 0x" << d._upper_bound
           << "]" << std::dec << d._width;
        return os;
    }

  private:
    int _bt            = 1;
    int_t _lower_bound = 0;
    int_t _upper_bound = 0;
    std::size_t _width;
};
}  // namespace amber
#endif