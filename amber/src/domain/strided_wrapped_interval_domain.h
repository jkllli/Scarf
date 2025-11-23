#ifndef AMBER_ANALYSIS_STRIDED_WRAPPED_INTERVAL_DOMAIN_H
#define AMBER_ANALYSIS_STRIDED_WRAPPED_INTERVAL_DOMAIN_H

#include "wrapped_interval_domain.h"

namespace amber
{
// a poset
// strided wrapped interval s[l,u], width is given by parameter
// the stride means the distance (module width)
// if you want to implement new operations, remember to correctly handle singleton, includes, contains, they are different with the ones of WrappedIntervalDomain
class StridedWrappedIntervalDomain
{
  public:
    // TODO: use 128-bit int_t to support width <= 64
    using int_t = std::uint64_t;

  private:
    //
    static auto wrapped_leq(int_t a, int_t b, int_t x, std::size_t w) -> bool
    {
        // a <= b w.r.t. x iff (a-x) <= (b-x)
        return modular_sub(a, x, w) <= modular_sub(b, x, w);
    }
    static auto common_lower_bound(int_t s,
                                   int_t begin,
                                   int_t end,
                                   int_t o_s,
                                   int_t o_begin,
                                   std::size_t w) -> std::pair<bool, int_t>
    {
        //     s[begin,end]:  |  |  |  |  |  |
        // o_s[o_begin,end]:|   |   |   |   |
        // try to find:            ^
        begin   = truncate_to(begin, w);
        s       = truncate_to(s, w);
        o_begin = truncate_to(o_begin, w);
        o_s     = truncate_to(o_s, w);
        end     = truncate_to(end, w);
        int_t x = begin;
        while (wrapped_leq(x, end, begin, w))
        {
            if (modular_sub(x, o_begin, w) % o_s == 0)
                return std::make_pair(true, x);
            x = modular_add(x, s, w);
        }
        return std::make_pair(false, 0);
    }
    auto intersect(const StridedWrappedIntervalDomain &other) const
        -> std::vector<StridedWrappedIntervalDomain>
    {
        if (_width != other._width) throw RuntimeError("bad interval");
        if (bottom() || other.bottom()) return {};
        if (top() || *this == other) return { other };  // handle strong equal
        if (other.top()) return { *this };
        if (_lower_bound == other._lower_bound
            && _upper_bound == other._upper_bound)  // handle weak equal
            return { create_interval(std::lcm(_stride, other._stride),
                                     _lower_bound,
                                     _upper_bound,
                                     _width) };
        if (singleton() && other.singleton()) return {};
        if (singleton())
            if (other.contains(_lower_bound))
                return { *this };
            else
                return {};
        if (other.singleton())
            if (contains(other._lower_bound))
                return { other };
            else
                return {};

        auto a = _lower_bound;
        auto b = _upper_bound;
        auto c = other._lower_bound;
        auto d = other._upper_bound;
        // use wrapped interval to check the overlap
        bool a_in_t              = wrapped_leq(a, d, c, _width);
        bool b_in_t              = wrapped_leq(b, d, c, _width);
        bool c_in_r              = wrapped_leq(c, b, a, _width);
        bool d_in_r              = wrapped_leq(d, b, a, _width);
        std::uint64_t new_stride = std::lcm(_stride, other._stride);
        // case b
        if (a_in_t && b_in_t && c_in_r && d_in_r)
        {
            std::vector<StridedWrappedIntervalDomain> result;
            auto lb_ad =
                common_lower_bound(_stride, a, d, other._stride, c, _width);
            if (lb_ad.first)
                result.push_back(
                    create_interval(new_stride, lb_ad.first, d, _width));
            auto lb_cb =
                common_lower_bound(other._stride, c, b, _stride, a, _width);
            if (lb_cb.first)
                result.push_back(
                    create_interval(new_stride, lb_cb.first, b, _width));
            return result;
        }
        // case a
        if (a_in_t && b_in_t)
        {
            auto lb =
                common_lower_bound(_stride, a, b, other._stride, c, _width);
            if (lb.first)
                return { create_interval(new_stride, lb.second, b, _width) };
            else
                return {};
        }
        if (c_in_r && d_in_r)
        {
            auto lb =
                common_lower_bound(other._stride, c, d, _stride, a, _width);
            if (lb.first)
                return { create_interval(new_stride, lb.second, d, _width) };
            else
                return {};
        }
        // case c
        if (a_in_t && d_in_r && !b_in_t && !c_in_r)
        {
            auto lb =
                common_lower_bound(_stride, a, d, other._stride, c, _width);
            if (lb.first)
                return { create_interval(new_stride, lb.second, d, _width) };
            else
                return {};
        }
        if (b_in_t && c_in_r && !a_in_t && !d_in_r)
        {
            auto lb =
                common_lower_bound(other._stride, c, b, _stride, a, _width);
            if (lb.first)
                return { create_interval(new_stride, lb.second, b, _width) };
            else
                return {};
        }

        return {};
    }
    auto nsplit() const -> std::vector<StridedWrappedIntervalDomain>
    {
        int_t north_lb =
            truncate_to(static_cast<int_t>(-1), _width) >> 1;  // 01^(w-1)
        int_t north_ub = truncate_to(~north_lb, _width);       // 10^(w-1)
        int_t south_lb = truncate_to(static_cast<int_t>(-1), _width);  // 1^w
        int_t south_ub = truncate_to(static_cast<int_t>(0), _width);   // 0^w
        if (bottom()) return {};
        if (top())
            return { create_interval(1, south_ub, north_lb, _width),
                     create_interval(1, north_ub, south_lb, _width) };
        if (singleton()) return { *this };

        WrappedIntervalDomain s = WrappedIntervalDomain::create_interval(
            _lower_bound, _upper_bound, _width);
        WrappedIntervalDomain np =
            WrappedIntervalDomain::create_interval(north_lb, north_ub, _width);
        if (!s.includes(np))
            return { *this };
        else
        {
            std::vector<StridedWrappedIntervalDomain> result;
            // across the north pole
            // note that we need to calculate the new lb
            result.push_back(
                create_interval(_stride, _lower_bound, north_lb, _width));
            std::uint64_t dis = modular_sub(_upper_bound, north_ub, _width);
            result.push_back(create_interval(
                _stride,
                modular_sub(_upper_bound, (dis / _stride) * _stride, _width),
                _upper_bound,
                _width));
            return result;
        }
    }
    auto ssplit() const -> std::vector<StridedWrappedIntervalDomain>
    {
        int_t north_lb =
            truncate_to(static_cast<int_t>(-1), _width) >> 1;  // 01^(w-1)
        int_t north_ub = truncate_to(~north_lb, _width);       // 10^(w-1)
        int_t south_lb = truncate_to(static_cast<int_t>(-1), _width);  // 1^w
        int_t south_ub = truncate_to(static_cast<int_t>(0), _width);   // 0^w
        if (bottom()) return {};
        if (top())
            return { create_interval(1, south_ub, north_lb, _width),
                     create_interval(1, north_ub, south_lb, _width) };
        if (singleton()) return { *this };

        WrappedIntervalDomain s = WrappedIntervalDomain::create_interval(
            _lower_bound, _upper_bound, _width);
        WrappedIntervalDomain sp =
            WrappedIntervalDomain::create_interval(south_lb, south_ub, _width);
        if (!s.includes(sp))
            return { *this };
        else
        {
            std::vector<StridedWrappedIntervalDomain> result;
            // across the south pole
            // note that we need to calculate the new lb
            result.push_back(
                create_interval(_stride, _lower_bound, south_lb, _width));
            std::uint64_t dis = modular_sub(_upper_bound, south_ub, _width);
            result.push_back(create_interval(
                _stride,
                modular_sub(_upper_bound, (dis / _stride) * _stride, _width),
                _upper_bound,
                _width));
            return result;
        }
    }
    auto cut() const -> std::vector<StridedWrappedIntervalDomain>
    {
        std::vector<StridedWrappedIntervalDomain> result;
        auto splited = nsplit();
        for (const auto &i : splited)
        {
            auto tmp = i.ssplit();
            for (const auto &j : tmp) result.push_back(j);
        }
        return result;
    }
    auto remove_zero() const -> std::vector<StridedWrappedIntervalDomain>
    {
        int_t neg_one = truncate_to(static_cast<int_t>(-1), _width);  // 1^w
        int_t one     = truncate_to(static_cast<int_t>(1), _width);  // 0^(w-1)1
        int_t zero    = truncate_to(static_cast<int_t>(0), _width);  // 0^w
        if (bottom()) return {};
        if (top()) return { create_interval(1, one, neg_one, _width) };
        if (singleton())
        {
            if (_lower_bound == 0)
                return {};
            else
                return { *this };
        }

        bool cross_zero = wrapped_leq(0, _upper_bound, _lower_bound, _width);
        if (!cross_zero)
            return { *this };
        else
        {
            std::vector<StridedWrappedIntervalDomain> result;
            // across the zero
            if (_lower_bound == 0)
            {
                std::uint64_t dis = modular_sub(_upper_bound, one, _width);
                result.push_back(create_interval(
                    _stride,
                    modular_sub(
                        _upper_bound, (dis / _stride) * _stride, _width),
                    _upper_bound,
                    _width));
            }
            else if (_upper_bound == 0)
            {
                result.push_back(
                    create_interval(_stride, _lower_bound, neg_one, _width));
            }
            else
            {
                result.push_back(
                    create_interval(_stride, _lower_bound, neg_one, _width));
                std::uint64_t dis = modular_sub(_upper_bound, one, _width);
                result.push_back(create_interval(
                    _stride,
                    modular_sub(
                        _upper_bound, (dis / _stride) * _stride, _width),
                    _upper_bound,
                    _width));
            }
            return result;
        }
    }
    static auto udiv(const StridedWrappedIntervalDomain &s,
                     const StridedWrappedIntervalDomain &t)
        -> StridedWrappedIntervalDomain
    {
        // assume width is same, not top or bottom, t !contains 0
        return create_interval(
            1,
            modular_udiv(s._lower_bound, t._upper_bound, s._width),
            modular_udiv(s._upper_bound, t._lower_bound, s._width),
            s._width);
    }
    static auto sdiv(const StridedWrappedIntervalDomain &s,
                     const StridedWrappedIntervalDomain &t)
        -> StridedWrappedIntervalDomain
    {
        // assume width is same, not top or bottom, t !contains 0
        auto msb_a = msb(s._lower_bound, s._width);
        auto msb_c = msb(t._lower_bound, s._width);
        if (msb_a == 0 && msb_c == 0)
        {
            return create_interval(
                1,
                modular_sdiv(s._lower_bound, t._upper_bound, s._width),
                modular_sdiv(s._upper_bound, t._lower_bound, s._width),
                s._width);
        }
        if (msb_a == 1 && msb_c == 1)
        {
            return create_interval(
                1,
                modular_sdiv(s._upper_bound, t._lower_bound, s._width),
                modular_sdiv(s._lower_bound, t._upper_bound, s._width),
                s._width);
        }
        if (msb_a == 0 && msb_c == 1)
        {
            return create_interval(
                1,
                modular_sdiv(s._upper_bound, t._upper_bound, s._width),
                modular_sdiv(s._lower_bound, t._lower_bound, s._width),
                s._width);
        }
        if (msb_a == 1 && msb_c == 0)
        {
            return create_interval(
                1,
                modular_sdiv(s._lower_bound, t._lower_bound, s._width),
                modular_sdiv(s._upper_bound, t._upper_bound, s._width),
                s._width);
        }
        throw RuntimeError("undefined case");
    }
    auto trunc(std::size_t new_width) const -> StridedWrappedIntervalDomain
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
            && a_trunc <= b_trunc)  // small
            return create_interval(
                truncate_to(_stride, new_width), a_trunc, b_trunc, new_width);
        if (truncate_to(ashr(a, new_width, _width) + 1, _width)
                == truncate_to(ashr(b, new_width, _width), _width)
            && !(a_trunc <= b_trunc))  // small
            return create_interval(
                truncate_to(_stride, new_width), a_trunc, b_trunc, new_width);

        // overflow
        int_t zero_cnt = ntz(_stride, _width);
        if (zero_cnt >= new_width)
        {
            // all the truncated values are the same (since stride don't touch it)
            return create_singleton(a_trunc, new_width);
        }
        else
        {
            // since the interval is too big, it must cover all the values of which some least bits are the same (since stride don't touch it)
            int_t lb         = a & ((static_cast<int_t>(1) << zero_cnt) - 1);
            int_t new_stride = (static_cast<int_t>(1) << zero_cnt);
            int_t ub = modular_sub(lb, static_cast<int_t>(1), new_width);
            return create_interval(new_stride, lb, ub, new_width);
        }

        return create_top(new_width);
    }

  public:
    static auto create_bottom(std::size_t width) -> StridedWrappedIntervalDomain
    {
        StridedWrappedIntervalDomain si(width);
        si._bt          = -1;
        si._stride      = 0;
        si._lower_bound = 0;
        si._upper_bound = 0;
        return si;
    }
    static auto create_top(std::size_t width) -> StridedWrappedIntervalDomain
    {
        StridedWrappedIntervalDomain si(width);
        si._bt          = 1;
        si._stride      = 0;
        si._lower_bound = 0;
        si._upper_bound = 0;
        return si;
    }
    static auto create_singleton(int_t v, std::size_t width)
        -> StridedWrappedIntervalDomain
    {
        StridedWrappedIntervalDomain si(width);
        si._bt          = 0;
        si._stride      = 0;
        si._lower_bound = truncate_to(v, width);
        si._upper_bound = truncate_to(v, width);
        return si;
    }
    static auto create_interval(int_t s, int_t lb, int_t ub, std::size_t w)
        -> StridedWrappedIntervalDomain
    {
        StridedWrappedIntervalDomain si(w);
        si._bt          = 0;
        si._stride      = truncate_to(s, w);
        si._lower_bound = truncate_to(lb, w);
        si._upper_bound = truncate_to(ub, w);
        if (si._lower_bound == si._upper_bound)
        {
            si._stride = 0;
        }
        else if (si._lower_bound
                     == modular_add(si._upper_bound, static_cast<int_t>(1), w)
                 && si._stride == 1)
        {
            si._lower_bound = 0;
            si._upper_bound = truncate_to(static_cast<int_t>(-1), w);
        }
        else
        {
            // make sure that ub is lb + ks
            int_t dis =
                modular_sub(si._upper_bound, si._lower_bound, si._width);
            if (dis % si._stride != 0)
            {
                si._upper_bound = modular_add(si._lower_bound,
                                              (dis / si._stride) * si._stride,
                                              si._width);
            }
            if (si._lower_bound == si._upper_bound)
            {
                si._stride = 0;
            }
        }
        return si;
    }

  private:
    //
    StridedWrappedIntervalDomain(std::size_t width) : _width(width) {}

  public:
    auto stride() const -> int_t
    {
        if (bottom()) throw RuntimeError("invalid value");
        if (top()) return 1;
        return _stride;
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
    auto top() const -> bool
    {
        if (_bt > 0) return true;
        if (_stride == 1
            && modular_add(_upper_bound, static_cast<int_t>(1), _width)
                   == _lower_bound)
            return true;
        return false;
    }
    auto set_bottom()
    {
        _bt          = -1;
        _stride      = 0;
        _lower_bound = 0;
        _upper_bound = 0;
    }
    auto set_top()
    {
        _bt          = 1;
        _stride      = 0;
        _lower_bound = 0;
        _upper_bound = 0;
    }
    //
    auto operator==(const StridedWrappedIntervalDomain &) const
        -> bool = default;
    auto operator<=(const StridedWrappedIntervalDomain &other) const -> bool
    {
        return other.includes(*this);
    }
    //
    auto singleton() const -> bool
    {
        if (_lower_bound == _upper_bound && _stride != 0)
            throw RuntimeError("bad interval");
        return _lower_bound == _upper_bound && _stride == 0;
    }
    auto cardinality() const -> int_t
    {
        if (bottom()) return 0;
        if (top())
            return truncate_to(static_cast<int_t>(-1),
                               _width);  // 2^w - 1
        if (singleton()) return 1;

        return modular_add(modular_sub(_upper_bound, _lower_bound, _width),
                           static_cast<int_t>(1),
                           _width)
               / _stride;
    }
    // membership
    auto contains(int_t v) const -> bool
    {
        if (bottom()) return false;
        if (top()) return true;
        v = truncate_to(v, _width);
        if (singleton()) return _lower_bound == v;

        return wrapped_leq(v, _upper_bound, _lower_bound, _width)
               && modular_sub(v, _lower_bound, _width) % _stride == 0;
    }
    // weak ordering
    auto includes(const StridedWrappedIntervalDomain &other) const -> bool
    {
        if (_width != other._width) throw RuntimeError("bad interval");
        if (other.bottom() || top() || *this == other)
            return true;  // handle strong equal
        if (other.top() || bottom()) return false;
        if (other.singleton()) return contains(other._lower_bound);
        if (singleton()) return false;

        WrappedIntervalDomain r = WrappedIntervalDomain::create_interval(
            _lower_bound, _upper_bound, _width);
        WrappedIntervalDomain t = WrappedIntervalDomain::create_interval(
            other._lower_bound, other._upper_bound, other._width);
        if (!r.includes(t)) return false;
        // case a
        if (contains(other._lower_bound) && contains(other._upper_bound)
            && other._stride % _stride == 0)  // handle weak equal
            return true;
        return false;
    }
    // pseudo-join, not monotone
    auto over_join(const StridedWrappedIntervalDomain &other) const
        -> StridedWrappedIntervalDomain
    {
        if (_width != other._width) throw RuntimeError("bad interval");
        if (includes(other)) return *this;
        if (other.includes(*this)) return other;
        if (_lower_bound == other._lower_bound
            && _upper_bound == other._upper_bound)  // handle weak equal
            return create_interval(std::gcd(_stride, other._stride),
                                   _lower_bound,
                                   _upper_bound,
                                   _width);

        // r=s_r[a,b]w, t=s_t[c,d]w
        auto a = _lower_bound;
        auto b = _upper_bound;
        auto c = other._lower_bound;
        auto d = other._upper_bound;
        // use wrapped interval to check the overlap
        bool a_in_t      = wrapped_leq(a, d, c, _width);
        bool b_in_t      = wrapped_leq(b, d, c, _width);
        bool c_in_r      = wrapped_leq(c, b, a, _width);
        bool d_in_r      = wrapped_leq(d, b, a, _width);
        int_t new_stride = std::gcd(_stride, other._stride);
        // case b
        if (a_in_t && b_in_t && c_in_r && d_in_r)
            return create_top(_width);  // maybe calc stride better?
        // case a
        if (c_in_r && d_in_r)
        {
            int_t dis = modular_sub(c, a, _width);
            if (other.singleton())
                return create_interval(std::gcd(_stride, dis), a, b, _width);
            else
                return create_interval(std::gcd(new_stride, dis), a, b, _width);
        }
        if (a_in_t && b_in_t)
        {
            int_t dis = modular_sub(a, c, _width);
            if (singleton())
                return create_interval(
                    std::gcd(other._stride, dis), c, d, _width);
            else
                return create_interval(std::gcd(new_stride, dis), c, d, _width);
        }
        // case c
        if (b_in_t && c_in_r)
            return create_interval(
                std::gcd(new_stride, modular_sub(c, a, _width)), a, d, _width);
        if (d_in_r && a_in_t)
            return create_interval(
                std::gcd(new_stride, modular_sub(a, c, _width)), c, b, _width);
        // case d
        StridedWrappedIntervalDomain s_cb = create_interval(
            std::gcd(new_stride, modular_sub(a, c, _width)), c, b, _width);
        StridedWrappedIntervalDomain s_ad = create_interval(
            std::gcd(new_stride, modular_sub(c, a, _width)), a, d, _width);
        return s_ad.cardinality() < s_cb.cardinality()
                       || (s_ad.cardinality() == s_cb.cardinality() && a <= c)
                   ? s_ad
                   : s_cb;

        throw RuntimeError("undefined case");
    }
    auto join(const StridedWrappedIntervalDomain &other) const
        -> StridedWrappedIntervalDomain
    {
        return over_join(other);
    }
    auto over_meet(const StridedWrappedIntervalDomain &other) const
        -> StridedWrappedIntervalDomain
    {
        if (_width != other._width) throw RuntimeError("bad interval");
        if (includes(other)) return other;
        if (other.includes(*this)) return *this;
        if (_lower_bound == other._lower_bound
            && _upper_bound == other._upper_bound)  // handle weak equal
            return create_interval(std::lcm(_stride, other._stride),
                                   _lower_bound,
                                   _upper_bound,
                                   _width);
        if (singleton() || other.singleton()) return create_bottom(_width);

        // r=s_r[a,b]w, t=s_t[c,d]w
        auto a = _lower_bound;
        auto b = _upper_bound;
        auto c = other._lower_bound;
        auto d = other._upper_bound;
        // use wrapped interval to check the overlap
        bool a_in_t      = wrapped_leq(a, d, c, _width);
        bool b_in_t      = wrapped_leq(b, d, c, _width);
        bool c_in_r      = wrapped_leq(c, b, a, _width);
        bool d_in_r      = wrapped_leq(d, b, a, _width);
        int_t new_stride = std::lcm(_stride, other._stride);
        // case d
        if (!a_in_t && !b_in_t && !c_in_r && !d_in_r)
            return create_bottom(_width);
        // case c
        if (b_in_t && c_in_r && !a_in_t && !d_in_r)
        {
            auto lb =
                common_lower_bound(other._stride, c, b, _stride, a, _width);
            if (lb.first)
                return create_interval(new_stride, lb.second, b, _width);
            else
                return create_bottom(_width);
        }
        if (d_in_r && a_in_t && !c_in_r && !b_in_t)
        {
            auto lb =
                common_lower_bound(_stride, a, d, other._stride, c, _width);
            if (lb.first)
                return create_interval(new_stride, lb.second, d, _width);
            else
                return create_bottom(_width);
        }
        // case b
        if (a_in_t && b_in_t && c_in_r && d_in_r)
        {
            if (cardinality() < other.cardinality()
                || (cardinality() == cardinality() && a <= c))
                return *this;
            else
                return other;
        }
        // case a
        if (c_in_r && d_in_r)
        {
            auto lb =
                common_lower_bound(other._stride, c, d, _stride, a, _width);
            if (lb.first)
                return create_interval(new_stride, lb.second, d, _width);
            else
                return create_bottom(_width);
        }
        if (a_in_t && b_in_t)
        {
            auto lb =
                common_lower_bound(_stride, a, b, other._stride, c, _width);
            if (lb.first)
                return create_interval(new_stride, lb.second, b, _width);
            else
                return create_bottom(_width);
        }

        throw RuntimeError("undefined case");
    }
    auto meet(const StridedWrappedIntervalDomain &other) const
        -> StridedWrappedIntervalDomain
    {
        return over_meet(other);
    }
    auto widening(const StridedWrappedIntervalDomain &other) const
        -> StridedWrappedIntervalDomain
    {
        if (_width != other._width) throw RuntimeError("bad interval");
        // [u,v].[x,y]
        if (bottom()) return other;
        if (other.bottom()) return *this;
        if (top() || other.top()) return create_top(_width);
        if (wrapped_leq(other._lower_bound, _upper_bound, _lower_bound, _width)
            && wrapped_leq(
                other._upper_bound, _upper_bound, _lower_bound, _width))
            return *this;
        if (cardinality() >= (static_cast<int_t>(1) << (_width - 1)))
            return create_top(_width);

        auto u = _lower_bound;
        auto v = _upper_bound;
        auto x = other._lower_bound;
        auto y = other._upper_bound;
        if (wrapped_leq(u, y, x, _width) && wrapped_leq(v, y, x, _width))
            return other.over_join(create_interval(
                other._stride,
                x,
                modular_add(
                    modular_sub(modular_add(x, 2 * v, _width), 2 * u, _width),
                    static_cast<int_t>(1),
                    _width),
                _width));
        StridedWrappedIntervalDomain joined = over_join(other);
        if (joined.bottom() || joined.top()) return create_top(_width);
        if (joined._lower_bound == u && joined._upper_bound == y)
        {
            return joined.over_join(
                create_interval(_stride,
                                u,
                                modular_add(modular_sub(2 * v, u, _width),
                                            static_cast<int_t>(1),
                                            _width),
                                _width));
        }
        if (joined._lower_bound == x && joined._upper_bound == v)
        {
            return joined.over_join(
                create_interval(_stride,
                                modular_sub(modular_sub(2 * u, v, _width),
                                            static_cast<int_t>(1),
                                            _width),
                                v,
                                _width));
        }
        return create_top(_width);
    }
    auto narrowing(const StridedWrappedIntervalDomain &other) const
        -> StridedWrappedIntervalDomain
    {
        return over_meet(other);
    }
    // generalized-join, not monotone
    static auto generalized_over_join(
        const std::vector<StridedWrappedIntervalDomain> &S)
        -> StridedWrappedIntervalDomain
    {
        if (S.empty()) throw RuntimeError("bad join");
        std::size_t width = S[0]._width;
        for (const auto &s : S)
            if (s._width != width) throw RuntimeError("bad width");

        std::vector<StridedWrappedIntervalDomain> _S;
        for (const auto &s : S)
        {
            if (s.top()) return create_top(width);
            if (!s.bottom()) _S.push_back(s);
        }
        if (_S.size() == 0) return create_bottom(width);
        if (_S.size() == 1) return _S[0];
        if (_S.size() == 2) return _S[0].over_join(_S[1]);

        std::sort(_S.begin(),
                  _S.end(),
                  [](const StridedWrappedIntervalDomain &lhs,
                     const StridedWrappedIntervalDomain &rhs) -> bool {
                      return lhs.lower_bound() < rhs.lower_bound();
                  });
        StridedWrappedIntervalDomain z = create_bottom(width);
        for (std::size_t i = 0; i < _S.size(); ++i)
        {
            StridedWrappedIntervalDomain z_i = create_bottom(width);
            for (std::size_t j = 0; j < _S.size(); ++j)
            {
                z_i = z_i.over_join(_S[(i + j) % _S.size()]);
            }
            if (z.bottom() || z_i.cardinality() < z.cardinality()) z = z_i;
        }
        return z;
    }
    static auto
        generalized_join(const std::vector<StridedWrappedIntervalDomain> &S)
            -> StridedWrappedIntervalDomain
    {
        return generalized_over_join(S);
    }
    // generalized-meet, not monotone
    static auto
        generalized_over_meet(std::vector<StridedWrappedIntervalDomain> S)
            -> StridedWrappedIntervalDomain
    {
        if (S.empty()) throw RuntimeError("bad meet");
        std::size_t width = S[0]._width;
        for (const auto &s : S)
            if (s._width != width) throw RuntimeError("bad width");

        if (S.size() == 1) return S[0];

        std::sort(S.begin(),
                  S.end(),
                  [](const StridedWrappedIntervalDomain &lhs,
                     const StridedWrappedIntervalDomain &rhs) -> bool {
                      return lhs.cardinality() < rhs.cardinality();
                  });
        return S[0].over_meet(S[1]);
    }
    static auto
        generalized_meet(const std::vector<StridedWrappedIntervalDomain> &S)
            -> StridedWrappedIntervalDomain
    {
        return generalized_over_meet(S);
    }
    // integer arithmetic
    auto int_add(const StridedWrappedIntervalDomain &other) const
        -> StridedWrappedIntervalDomain
    {
        if (_width != other._width) throw RuntimeError("bad interval");
        if (bottom() || other.bottom()) return create_bottom(_width);
        if (top() || other.top()) return create_top(_width);
        if (cardinality() + other.cardinality()
            <= create_top(_width).cardinality())
            return create_interval(
                std::gcd(_stride, other._stride),
                modular_add(_lower_bound, other._lower_bound, _width),
                modular_add(_upper_bound, other._upper_bound, _width),
                _width);
        return create_top(_width);
    }
    auto int_sub(const StridedWrappedIntervalDomain &other) const
        -> StridedWrappedIntervalDomain
    {
        if (_width != other._width) throw RuntimeError("bad interval");
        if (bottom() || other.bottom()) return create_bottom(_width);
        if (top() || other.top()) return create_top(_width);
        if (cardinality() + other.cardinality()
            <= create_top(_width).cardinality())
            return create_interval(
                std::gcd(_stride, other._stride),
                modular_sub(_lower_bound, other._upper_bound, _width),
                modular_sub(_upper_bound, other._lower_bound, _width),
                _width);
        return create_top(_width);
    }
    auto int_mul(const StridedWrappedIntervalDomain &other) const
        -> StridedWrappedIntervalDomain
    {
        if (_width != other._width) throw RuntimeError("bad interval");
        //if (_width * 2 > sizeof(int_t) * 8) throw RuntimeError("bad width");
        if (_width * 2 > sizeof(int_t) * 8) return create_top(_width);

        int_t top_card = create_top(_width).cardinality();
        std::vector<StridedWrappedIntervalDomain> S;
        auto cut_r = cut();
        auto cut_t = other.cut();
        for (const auto &u : cut_r)
        {
            for (const auto &v : cut_t)
            {
                auto a                            = u._lower_bound;
                auto b                            = u._upper_bound;
                auto c                            = v._lower_bound;
                auto d                            = v._upper_bound;
                StridedWrappedIntervalDomain u_wi = create_top(_width);
                int_t u_stride                    = 0;
                if (v.singleton() && u.singleton())
                    u_stride = 0;
                else if (v.singleton())
                    u_stride = u._stride * c;
                else if (u.singleton())
                    u_stride = a * v._stride;
                else
                    u_stride = std::gcd(u._stride, v._stride);
                if (b * d - a * c < top_card)
                    u_wi = create_interval(u_stride,
                                           modular_mul(a, c, _width),
                                           modular_mul(b, d, _width),
                                           _width);

                StridedWrappedIntervalDomain s_wi = create_top(_width);
                auto msb_a                        = msb(a, _width);
                auto msb_b                        = msb(b, _width);
                auto msb_c                        = msb(c, _width);
                auto msb_d                        = msb(d, _width);
                int_t s_stride                    = 0;
                if (v.singleton() && u.singleton())
                    s_stride = 0;
                else if (v.singleton())
                {
                    if (msb_c == 0)
                        s_stride = u._stride * c;
                    else
                        s_stride =
                            u._stride
                            * modular_sub(static_cast<int_t>(0), c, _width);
                }
                else if (u.singleton())
                {
                    if (msb_a == 0)
                        s_stride = a * v._stride;
                    else
                        s_stride = modular_sub(static_cast<int_t>(0), a, _width)
                                   * v._stride;
                }
                else
                    s_stride = std::gcd(u._stride, v._stride);
                if (msb_a == msb_b && msb_b == msb_c && msb_c == msb_d
                    && b * d - a * c < top_card)
                    s_wi = create_interval(s_stride,
                                           modular_mul(a, c, _width),
                                           modular_mul(b, d, _width),
                                           _width);
                if (msb_a == msb_b && msb_b == 1 && msb_c == msb_d && msb_d == 0
                    && b * c - a * d < top_card)
                    s_wi = create_interval(s_stride,
                                           modular_mul(a, d, _width),
                                           modular_mul(b, c, _width),
                                           _width);
                if (msb_a == msb_b && msb_b == 0 && msb_c == msb_d && msb_d == 1
                    && a * d - b * c < top_card)
                    s_wi = create_interval(s_stride,
                                           modular_mul(b, c, _width),
                                           modular_mul(a, d, _width),
                                           _width);
                auto intersection = u_wi.intersect(s_wi);
                for (const auto &m : intersection) S.push_back(m);
            }
        }
        if (S.empty()) return create_bottom(_width);
        return generalized_over_join(S);
    }
    auto int_udiv(const StridedWrappedIntervalDomain &other) const
        -> StridedWrappedIntervalDomain
    {
        if (_width != other._width) throw RuntimeError("bad interval");

        std::vector<StridedWrappedIntervalDomain> S;
        auto ssplit_r = ssplit();
        auto ssplit_t = other.ssplit();
        for (const auto &u : ssplit_r)
            for (const auto &v_z : ssplit_t)
                for (const auto &v : v_z.remove_zero()) S.push_back(udiv(u, v));

        if (S.empty()) return create_bottom(_width);
        return generalized_over_join(S);
    }
    auto int_sdiv(const StridedWrappedIntervalDomain &other) const
        -> StridedWrappedIntervalDomain
    {
        if (_width != other._width) throw RuntimeError("bad interval");

        std::vector<StridedWrappedIntervalDomain> S;
        auto cut_r = cut();
        auto cut_t = other.cut();
        for (const auto &u : cut_r)
            for (const auto &v_z : cut_t)
                for (const auto &v : v_z.remove_zero()) S.push_back(sdiv(u, v));

        if (S.empty()) return create_bottom(_width);
        return generalized_over_join(S);
    }
    auto int_urem(const StridedWrappedIntervalDomain &other) const
        -> StridedWrappedIntervalDomain
    {
        if (_width != other._width) throw RuntimeError("bad interval");

        std::vector<StridedWrappedIntervalDomain> S;
        auto ssplit_r = ssplit();
        auto ssplit_t = other.ssplit();
        for (const auto &u : ssplit_r)
            for (const auto &v_z : ssplit_t)
                for (const auto &v : v_z.remove_zero())
                {
                    StridedWrappedIntervalDomain udv = udiv(u, v);
                    if (udv.cardinality() == 1)
                    {
                        S.push_back(u.int_sub(udv.int_mul(v)));
                    }
                    else
                    {
                        S.push_back(create_interval(1,
                                                    static_cast<int_t>(0),
                                                    v._upper_bound - 1,
                                                    _width));
                    }
                }
        if (S.empty()) return create_bottom(_width);
        return generalized_over_join(S);
    }
    auto int_srem(const StridedWrappedIntervalDomain &other) const
        -> StridedWrappedIntervalDomain
    {
        if (_width != other._width) throw RuntimeError("bad interval");

        std::vector<StridedWrappedIntervalDomain> S;
        auto ssplit_r = ssplit();
        auto ssplit_t = other.ssplit();
        for (const auto &u : ssplit_r)
            for (const auto &v_z : ssplit_t)
                for (const auto &v : v_z.remove_zero())
                {
                    StridedWrappedIntervalDomain udv = sdiv(u, v);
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
                            S.push_back(create_interval(1,
                                                        static_cast<int_t>(0),
                                                        v._upper_bound - 1,
                                                        _width));
                        else if (msb_u == 1 && msb_v == 1)
                            S.push_back(create_interval(1,
                                                        v._lower_bound + 1,
                                                        static_cast<int_t>(0),
                                                        _width));
                        else if (msb_u == 0 && msb_v == 1)
                            S.push_back(create_interval(1,
                                                        static_cast<int_t>(0),
                                                        -v._lower_bound - 1,
                                                        _width));
                        else if (msb_u == 1 && msb_v == 0)
                            S.push_back(create_interval(1,
                                                        -v._upper_bound + 1,
                                                        static_cast<int_t>(0),
                                                        _width));
                    }
                }

        if (S.empty()) return create_bottom(_width);
        return generalized_over_join(S);
    }
    auto int_neg() const -> StridedWrappedIntervalDomain
    {
        StridedWrappedIntervalDomain zero =
            create_singleton(static_cast<int_t>(0), _width);
        return zero.int_sub(*this);
    }
    // bit manipulation
    auto bit_neg() const -> StridedWrappedIntervalDomain
    {
        if (bottom()) return create_bottom(_width);
        if (top()) return create_top(_width);

        std::vector<StridedWrappedIntervalDomain> S;
        auto ssplited = ssplit();
        for (const auto &u : ssplited)
        {
            S.push_back(create_interval(_stride,
                                        truncate_to(~u._upper_bound, _width),
                                        truncate_to(~u._lower_bound, _width),
                                        _width));
        }

        if (S.empty()) return create_bottom(_width);
        return generalized_over_join(S);
    }
    auto bit_or(const StridedWrappedIntervalDomain &other) const
        -> StridedWrappedIntervalDomain
    {
        if (_width != other._width) throw RuntimeError("bad interval");

        std::vector<StridedWrappedIntervalDomain> S;
        auto ssplit_s = ssplit();
        auto ssplit_t = other.ssplit();
        for (const auto &u : ssplit_s)
        {
            for (auto &v : ssplit_t)
            {
                if (u.singleton() && v.singleton())
                {
                    S.push_back(create_singleton(
                        truncate_to(u._lower_bound | v._lower_bound, _width),
                        _width));
                }
                else if (u.singleton() && u._lower_bound == 0)
                    S.push_back(v);
                else if (u.singleton()
                         && u._lower_bound
                                == truncate_to(static_cast<int_t>(-1), _width))
                    S.push_back(u);
                else if (v.singleton() && v._lower_bound == 0)
                    S.push_back(u);
                else if (v.singleton()
                         && v._lower_bound
                                == truncate_to(static_cast<int_t>(-1), _width))
                    S.push_back(v);
                else
                {
                    int_t t = std::min(ntz(u._stride, _width),
                                       ntz(v._stride, _width));
                    if (u.singleton())
                        t = ntz(v._stride, _width);
                    else if (v.singleton())
                        t = ntz(u._stride, _width);
                    int_t new_stride = static_cast<int_t>(1) << t;
                    int_t m          = new_stride - 1;
                    int_t k  = (u._lower_bound & m) | (v._lower_bound & m);
                    int_t lb = interval_min_or(u._lower_bound & ~m,
                                               u._upper_bound & ~m,
                                               v._lower_bound & ~m,
                                               v._upper_bound & ~m,
                                               _width);
                    int_t ub = interval_max_or(u._lower_bound & ~m,
                                               u._upper_bound & ~m,
                                               v._lower_bound & ~m,
                                               v._upper_bound & ~m,
                                               _width);
                    // need to split at south pole, since we assume that lb < ub (as unsigned)
                    S.push_back(create_interval(
                        new_stride, (lb & ~m) | k, (ub & ~m) | k, _width));
                }
            }
        }

        if (S.empty()) return create_bottom(_width);
        return generalized_over_join(S);
    }
    auto bit_and(const StridedWrappedIntervalDomain &other) const
        -> StridedWrappedIntervalDomain
    {
        // a & b = ~(~a|~b)
        return bit_neg().bit_or(other.bit_neg()).bit_neg();
    }
    auto bit_xor(const StridedWrappedIntervalDomain &other) const
        -> StridedWrappedIntervalDomain
    {
        // a ^ b = ~(~a|b)|~(a|~b)
        return bit_neg().bit_or(other).bit_neg().bit_or(
            bit_or(other.bit_neg()).bit_neg());
    }
    auto int_sext(std::size_t new_width) const -> StridedWrappedIntervalDomain
    {
        if (new_width < _width) throw RuntimeError("bad extend");
        if (_width == new_width) return *this;
        if (bottom()) return create_bottom(new_width);
        // not continuous at north pole
        auto nsplit_s = nsplit();
        std::vector<StridedWrappedIntervalDomain> S;
        for (const auto &u : nsplit_s)
        {
            S.push_back(
                create_interval(u._stride,
                                sext(u._lower_bound, u._width, new_width),
                                sext(u._upper_bound, u._width, new_width),
                                new_width));
        }
        if (S.empty()) return create_bottom(new_width);
        return generalized_over_join(S);
    }
    auto int_zext(std::size_t new_width) const -> StridedWrappedIntervalDomain
    {
        if (new_width < _width) throw RuntimeError("bad extend");
        if (_width == new_width) return *this;
        if (bottom()) return create_bottom(new_width);
        // not continuous at south pole
        auto ssplit_s = ssplit();
        std::vector<StridedWrappedIntervalDomain> S;
        for (const auto &u : ssplit_s)
        {
            S.push_back(
                create_interval(u._stride,
                                zext(u._lower_bound, u._width, new_width),
                                zext(u._upper_bound, u._width, new_width),
                                new_width));
        }
        if (S.empty()) return create_bottom(new_width);
        return generalized_over_join(S);
    }
    auto bit_lsl(const StridedWrappedIntervalDomain &other) const
        -> StridedWrappedIntervalDomain
    {
        if (bottom() || other.bottom()) return create_bottom(_width);
        if (other.top()) return create_top(_width);

        auto fixed_lsl = [this](const StridedWrappedIntervalDomain &u,
                                int_t k) -> StridedWrappedIntervalDomain {
            // this can't be bottom
            if (k == 0) return *this;
            if (k >= _width) return create_bottom(_width);  // undefined
            return create_interval(u._stride << k,
                                   u._lower_bound << k,
                                   u._upper_bound << k,
                                   _width);
        };

        auto ssplited = ssplit();
        std::vector<StridedWrappedIntervalDomain> S;
        for (int_t shift_cnt = other._lower_bound;
             wrapped_leq(shift_cnt,
                         other._upper_bound,
                         other._lower_bound,
                         other._width);
             shift_cnt = modular_add(shift_cnt, other._stride, other._width))
        {
            if (shift_cnt <= _width)
            {
                for (const auto &u : ssplited)
                    S.push_back(fixed_lsl(u, shift_cnt));
            }
            if (shift_cnt == other._upper_bound) break;
        }
        if (S.empty()) return create_bottom(_width);
        return generalized_over_join(S);
    }
    auto bit_lsr(const StridedWrappedIntervalDomain &other) const
        -> StridedWrappedIntervalDomain
    {
        if (bottom() || other.bottom()) return create_bottom(_width);
        if (other.top()) return create_top(_width);

        auto fixed_lsr = [this](const StridedWrappedIntervalDomain &u,
                                int_t k) -> StridedWrappedIntervalDomain {
            // this can't be bottom
            if (k == 0) return *this;
            if (k >= _width) return create_bottom(_width);  // undefined

            auto zero_cnt    = ntz(u._stride, u._width);
            int_t new_stride = zero_cnt >= k ? u._stride >> k : 1;
            return create_interval(
                new_stride, u._lower_bound >> k, u._upper_bound >> k, _width);
        };

        auto ssplited = ssplit();
        std::vector<StridedWrappedIntervalDomain> S;
        for (int_t shift_cnt = other._lower_bound;
             wrapped_leq(shift_cnt,
                         other._upper_bound,
                         other._lower_bound,
                         other._width);
             shift_cnt = modular_add(shift_cnt, other._stride, other._width))
        {
            if (shift_cnt <= _width)
            {
                for (const auto &u : ssplited)
                    S.push_back(fixed_lsr(u, shift_cnt));
            }
            if (shift_cnt == other._upper_bound) break;
        }
        if (S.empty()) return create_bottom(_width);
        return generalized_over_join(S);
    }
    auto bit_asr(const StridedWrappedIntervalDomain &other) const
        -> StridedWrappedIntervalDomain
    {
        if (bottom() || other.bottom()) return create_bottom(_width);
        if (other.top()) return create_top(_width);

        auto fixed_asr = [this](const StridedWrappedIntervalDomain &u,
                                int_t k) -> StridedWrappedIntervalDomain {
            // this can't be bottom
            if (k == 0) return *this;
            if (k >= _width) return create_bottom(_width);  // undefined

            auto zero_cnt    = ntz(u._stride, u._width);
            int_t new_stride = zero_cnt >= k ? u._stride >> k : 1;
            return create_interval(new_stride,
                                   ashr(u._lower_bound, k, _width),
                                   ashr(u._upper_bound, k, _width),
                                   _width);
        };

        auto nsplited = nsplit();
        std::vector<StridedWrappedIntervalDomain> S;
        for (int_t shift_cnt = other._lower_bound;
             wrapped_leq(shift_cnt,
                         other._upper_bound,
                         other._lower_bound,
                         other._width);
             shift_cnt = modular_add(shift_cnt, other._stride, other._width))
        {
            if (shift_cnt <= _width)
            {
                for (const auto &u : nsplited)
                    S.push_back(fixed_asr(u, shift_cnt));
            }
            if (shift_cnt == other._upper_bound) break;
        }
        if (S.empty()) return create_bottom(_width);
        return generalized_over_join(S);
    }
    auto bit_subpart(std::size_t a, std::size_t b) const
        -> StridedWrappedIntervalDomain
    {
        std::size_t new_width = b - a + 1;
        if (new_width > _width || b >= _width) throw RuntimeError("bad width");
        if (bottom()) return create_bottom(new_width);
        if (top()) return create_top(new_width);

        if (a == 0) return trunc(new_width);

        StridedWrappedIntervalDomain sh = create_singleton(a, _width);
        return bit_lsr(sh).trunc(new_width);
    }
    auto bit_concat(const StridedWrappedIntervalDomain &other) const
        -> StridedWrappedIntervalDomain
    {
        std::size_t new_width = _width + other._width;
        if (new_width * 2 > sizeof(int_t) * 8) throw RuntimeError("bad width");

        // we can directly change the width, since we make sure that the unused high bits are all zero
        StridedWrappedIntervalDomain tmp_s =
            create_interval(_stride, _lower_bound, _upper_bound, new_width);
        StridedWrappedIntervalDomain tmp_t = create_interval(
            other._stride, other._lower_bound, other._upper_bound, new_width);
        StridedWrappedIntervalDomain sh =
            create_singleton(other._width, new_width);
        return tmp_s.bit_lsl(sh).bit_or(tmp_t);
    }
    // compare operations
    auto int_eq(const StridedWrappedIntervalDomain &other) const -> BoolDomain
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
    auto int_neq(const StridedWrappedIntervalDomain &other) const -> BoolDomain
    {
        return int_eq(other).l_not();
    }
    auto int_slt(const StridedWrappedIntervalDomain &other) const -> BoolDomain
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
    auto int_lt(const StridedWrappedIntervalDomain &other) const -> BoolDomain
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
    auto int_sleq(const StridedWrappedIntervalDomain &other) const -> BoolDomain
    {
        return int_eq(other).l_or(int_slt(other));
    }
    auto int_leq(const StridedWrappedIntervalDomain &other) const -> BoolDomain
    {
        return int_eq(other).l_or(int_lt(other));
    }
    auto int_icarry(const StridedWrappedIntervalDomain &other) const
        -> BoolDomain
    {
        if (_width != other._width) throw RuntimeError("bad interval");
        if (bottom() || other.bottom()) return BoolDomain::create_bottom();
        if (top() || other.top()) return BoolDomain::create_top();

        //if (_width * 2 > sizeof(int_t) * 8) throw RuntimeError("bad width");
        if (_width * 2 > sizeof(int_t) * 8) throw BoolDomain::create_top();
        StridedWrappedIntervalDomain tmp_s =
            create_interval(_stride, _lower_bound, _upper_bound, _width + 1);
        StridedWrappedIntervalDomain tmp_t = create_interval(other._stride,
                                                             other._lower_bound,
                                                             other._upper_bound,
                                                             other._width + 1);
        StridedWrappedIntervalDomain res   = tmp_s.int_add(tmp_t);
        auto msb_a                         = msb(res._lower_bound, _width + 1);
        auto msb_b                         = msb(res._upper_bound, _width + 1);
        if (msb_a == 1 && msb_b == 1)
            return BoolDomain::create_value(true);
        else if (msb_a == 0 && msb_b == 0)
            return BoolDomain::create_value(false);
        else
            return BoolDomain::create_top();
    }
    auto int_iaddov(const StridedWrappedIntervalDomain &other) const
        -> BoolDomain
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
                    StridedWrappedIntervalDomain uv = u.int_add(v);
                    auto msb_a = msb(uv._lower_bound, _width);
                    auto msb_b = msb(uv._upper_bound, _width);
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
    auto int_isubov(const StridedWrappedIntervalDomain &other) const
        -> BoolDomain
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
                    StridedWrappedIntervalDomain uv = u.int_sub(v);
                    auto msb_a = msb(uv._lower_bound, _width);
                    auto msb_b = msb(uv._upper_bound, _width);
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

    friend auto operator<<(std::ostream &os,
                           const StridedWrappedIntervalDomain &d)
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
        os << std::dec << d._stride << std::hex << "[0x" << d._lower_bound
           << ", 0x" << d._upper_bound << "]" << std::dec << d._width;
        return os;
    }

  private:
    int _bt            = 1;
    int_t _stride      = 0;
    int_t _lower_bound = 0;
    int_t _upper_bound = 0;
    std::size_t _width;
};
}  // namespace amber
#endif