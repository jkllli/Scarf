#ifndef AMBER_ANALYSIS_TUPLE_H
#define AMBER_ANALYSIS_TUPLE_H

#include <utility>
#include <tuple>
#include <vector>
#include <type_traits>
#include <iostream>

namespace amber
{
template <typename _F, typename... _Ts>
auto for_each(std::tuple<_Ts...> &t, _F &&f) -> void
{
    return std::apply([&f](_Ts &...x) { (..., f(x)); }, t);
}
template <typename _Pred, typename... _Ts>
auto forall(const std::tuple<_Ts...> &t, _Pred &&pred) -> bool
{
    return std::apply(
        [&pred](const _Ts &...x) -> bool { return (... && pred(x)); }, t);
}
template <typename _Pred, typename... _Ts>
auto exists(const std::tuple<_Ts...> &t, _Pred &&pred) -> bool
{
    return std::apply(
        [&pred](const _Ts &...x) -> bool { return (... || pred(x)); }, t);
}
//
namespace detail
{
template <typename _F, typename _T, std::size_t... _Is>
auto pairwise_cmp_impl(_F &&f, _T &&l, _T &&r, std::index_sequence<_Is...>)
    -> bool
{
    return (... && (f(std::get<_Is>(l), std::get<_Is>(r))));
}
}  // namespace detail
template <typename _F, typename... _Ts>
auto pairwise_cmp(const std::tuple<_Ts...> &l,
                  const std::tuple<_Ts...> &r,
                  _F &&f) -> bool
{
    return detail::pairwise_cmp_impl(
        std::forward<_F>(f), l, r, std::make_index_sequence<sizeof...(_Ts)>());
}
namespace detail
{
template <typename _F, typename... _Ts, std::size_t... _Is>
auto pairwise_op_impl(const std::tuple<_Ts...> &l,
                      const std::tuple<_Ts...> &r,
                      _F &&f,
                      std::index_sequence<_Is...>)
{
    return std::tuple(f(std::get<_Is>(l), std::get<_Is>(r))...);
}
}  // namespace detail
template <typename _F, typename... _Ts>
auto pairwise_op(const std::tuple<_Ts...> &l,
                 const std::tuple<_Ts...> &r,
                 _F &&f)
{
    return detail::pairwise_op_impl(
        l, r, std::forward<_F>(f), std::make_index_sequence<sizeof...(_Ts)>());
}
namespace detail
{
template <std::size_t _I, typename... _Ts>
auto generalized_pairwise_op_reshape(const std::vector<std::tuple<_Ts...>> &ts)
{
    std::vector<std::remove_cvref_t<decltype(std::get<_I>(
        std::declval<std::tuple<_Ts...>>()))>>
        v;
    for (const auto &t : ts) v.push_back(std::get<_I>(t));
    return v;
}
template <typename _F, typename... _Ts, std::size_t... _Is>
auto generalized_pairwise_op_impl(const std::vector<std::tuple<_Ts...>> &ts,
                                  _F &&f,
                                  std::index_sequence<_Is...>)
{
    return std::tuple(f(generalized_pairwise_op_reshape<_Is>(ts))...);
}
}  // namespace detail
template <typename _F, typename... _Ts>
auto generalized_pairwise_op(const std::vector<std::tuple<_Ts...>> &ts, _F &&f)
{
    return detail::generalized_pairwise_op_impl(
        ts, std::forward<_F>(f), std::make_index_sequence<sizeof...(_Ts)>());
}
namespace detail
{
template <typename... _Ts, std::size_t... _Is>
auto print_tuple_impl(std::ostream &os,
                      const std::tuple<_Ts...> &t,
                      std::index_sequence<_Is...>)
{
    os << "(";
    (..., (os << (_Is == 0 ? "" : ", ") << std::get<_Is>(t)));
    os << ")";
}
}  // namespace detail
template <typename... _Ts>
auto operator<<(std::ostream &os, const std::tuple<_Ts...> &t) -> std::ostream &
{
    detail::print_tuple_impl(os, t, std::make_index_sequence<sizeof...(_Ts)>());
    return os;
}
template <typename _T1,typename _T2>
auto operator<<(std::ostream &os, const std::pair<_T1,_T2> &t) -> std::ostream &
{
    os << "(" << t.first << ", " << t.second << ")";
    return os;
}
}  // namespace amber
#endif