#ifndef AMBER_ANALYSIS_FIXED_WIDTH_INTEGER_H
#define AMBER_ANALYSIS_FIXED_WIDTH_INTEGER_H

#include <cstdint>
#include <cstddef>
#include <utility>
#include "../error_handling.h"

namespace amber
{
template <typename _Int>
struct utype2stype;
template <>
struct utype2stype<std::uint64_t>
{
    using type = std::int64_t;
};
// fixed width 2's comp arithmetic
template <typename _Int>
auto truncate_to(_Int v, std::size_t w) -> _Int
{
    if (w == sizeof(_Int) * 8)
        return v;
    else
        return v & (static_cast<_Int>(-1) >> (sizeof(_Int) * 8 - w));
}
template <typename _Int>
auto modular_sub(_Int l, _Int r, std::size_t w) -> _Int
{
    return truncate_to(truncate_to(l, w) - truncate_to(r, w), w);
}
template <typename _Int>
auto modular_add(_Int l, _Int r, std::size_t w) -> _Int
{
    return truncate_to(truncate_to(l, w) + truncate_to(r, w), w);
}
template <typename _Int>
auto modular_mul(_Int l, _Int r, std::size_t w) -> _Int
{
    return truncate_to(truncate_to(l, w) * truncate_to(r, w), w);
}
template <typename _Int>
auto ntz(_Int v, std::size_t w) -> _Int
{
    v                   = truncate_to(v, w);
    _Int mask           = 1;
    std::size_t shifted = 0;
    _Int cnt            = 0;
    while (shifted < w)
    {
        if ((v & mask) == 0)
            ++cnt;
        else
            break;
        ++shifted;
        mask = mask << 1;
    }
    return cnt;
}
template <typename _Int>
auto msb(_Int v, std::size_t w) -> _Int
{
    return (v >> (w - 1)) & 0x1;
}
template <typename _Int>
auto zext(_Int v, std::size_t src_w, std::size_t dest_w) -> _Int
{
    if (src_w > dest_w) throw RuntimeError("bad width");
    return truncate_to(v, src_w);
}
template <typename _Int>
auto sext(_Int v, std::size_t src_w, std::size_t dest_w) -> _Int
{
    if (src_w > dest_w) throw RuntimeError("bad width");
    v = truncate_to(v, src_w);
    if (src_w == sizeof(_Int) * 8 || src_w == dest_w) return v;
    if (msb(v, src_w) == 0)
        return v;
    else
        return v
               | ((static_cast<_Int>(-1)
                   >> (sizeof(_Int) * 8 - (dest_w - src_w)))
                  << src_w);
}
template <typename _Int>
auto ashr(_Int v, std::size_t cnt, std::size_t w) -> _Int
{
    if (cnt > w) throw RuntimeError("bad shift");
    v          = truncate_to(v, w);
    _Int v_msb = msb(v, w);
    if (cnt == 0) return v;
    if (cnt == w) return v_msb ? truncate_to(static_cast<_Int>(-1), w) : 0;
    if (v_msb == 0)
        return v >> cnt;
    else
        return truncate_to((v >> cnt) | (static_cast<_Int>(-1) << (w - cnt)),
                           w);
}
template <typename _Int>
auto modular_udiv(_Int l, _Int r, std::size_t w) -> _Int
{
    return truncate_to(truncate_to(l, w) / truncate_to(r, w), w);
}
template <typename _Int>
auto modular_sdiv(_Int l, _Int r, std::size_t w) -> _Int
{
    using t = utype2stype<_Int>::type;
    return truncate_to(static_cast<t>(sext(l, w, sizeof(t) * 8))
                           / static_cast<t>(sext(r, w, sizeof(t) * 8)),
                       w);
}
template <typename _Int>
auto modular_urem(_Int l, _Int r, std::size_t w) -> _Int
{
    return truncate_to(truncate_to(l, w) % truncate_to(r, w), w);
}
template <typename _Int>
auto modular_srem(_Int l, _Int r, std::size_t w) -> _Int
{
    using t = utype2stype<_Int>::type;
    return truncate_to(static_cast<t>(sext(l, w, sizeof(t) * 8))
                           % static_cast<t>(sext(r, w, sizeof(t) * 8)),
                       w);
}
template <typename _Int>
auto modular_slt(_Int l, _Int r, std::size_t w) -> bool
{
    using t = utype2stype<_Int>::type;
    return static_cast<t>(sext(l, w, sizeof(t) * 8))
           < static_cast<t>(sext(r, w, sizeof(t) * 8));
}
template <typename _Int>
auto interval_min_or(_Int a, _Int b, _Int c, _Int d, _Int w) -> _Int
{
    // hacker's delight P75
    _Int m, temp;
    a = truncate_to(a, w);
    b = truncate_to(b, w);
    c = truncate_to(c, w);
    d = truncate_to(d, w);
    m = static_cast<_Int>(1) << (w - 1);
    while (m != 0)
    {
        if (~a & c & m)
        {
            temp = truncate_to((a | m) & -m, w);
            if (temp <= b)
            {
                a = temp;
                break;
            }
        }
        else if (a & ~c & m)
        {
            temp = truncate_to((c | m) & -m, w);
            if (temp <= d)
            {
                c = temp;
                break;
            }
        }
        m = m >> 1;
    }
    return truncate_to(a | c, w);
}
template <typename _Int>
auto interval_max_or(_Int a, _Int b, _Int c, _Int d, std::size_t w) -> _Int
{
    // hacker's delight P76
    _Int m, temp;
    a = truncate_to(a, w);
    b = truncate_to(b, w);
    c = truncate_to(c, w);
    d = truncate_to(d, w);
    m = static_cast<_Int>(1) << (w - 1);
    while (m != 0)
    {
        if (b & d & m)
        {
            temp = truncate_to((b - m) | (m - 1), w);
            if (temp >= a)
            {
                b = temp;
                break;
            }
            temp = truncate_to((d - m) | (m - 1), w);
            if (temp >= c)
            {
                d = temp;
                break;
            }
        }
        m = m >> 1;
    }
    return truncate_to(b | d, w);
}
}  // namespace amber
#endif