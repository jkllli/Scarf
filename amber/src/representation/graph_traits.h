#ifndef AMBER_ANALYSIS_GRAPH_TRAITS_H
#define AMBER_ANALYSIS_GRAPH_TRAITS_H

#include <concepts>
#include <ranges>
#include <type_traits>

namespace amber
{
// compilers don't support full C++20, so we don't use concepts (ICE)
template <typename _G>
struct graph_traits
{
    // we require that vertex_type is hashable, comparable
    using vertex_type = typename _G::vertex_type;
    // we require those are ranges of vertex_type
    static auto vertices(_G &g) { return g.vertices(); }
    static auto vertices(const _G &g) { return g.vertices(); }
    static auto preds(const _G &g, const vertex_type &v) { return g.preds(v); }
    static auto succs(const _G &g, const vertex_type &v) { return g.succs(v); }
};
}  // namespace amber

#endif