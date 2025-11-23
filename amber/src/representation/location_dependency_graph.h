#ifndef AMBER_ANALYSIS_LOCATION_DEPENDENCY_GRAPH_H
#define AMBER_ANALYSIS_LOCATION_DEPENDENCY_GRAPH_H

#include <z3++.h>
#include "abstract_location.h"
#include <unordered_map>
#include <unordered_set>
#include <ranges>

namespace amber
{
class LocationDependencyGraph
{
  public:
    enum Relation
    {
        R_Unknown        = 0x0,
        R_NonOverlapping = 0x1,
        R_Including      = 0x2,
        R_Overlapping    = 0x3,
        R_Alias          = 0x4,
    };
    struct Vertex
    {
        friend class LocationDependencyGraph;
        friend auto operator<<(std::ostream &os,
                               const LocationDependencyGraph &g)
            -> std::ostream &;

        Vertex(const AbstractLocation *loc) : loc(loc) {}

        const AbstractLocation *loc;

      private:
        std::unordered_map<const AbstractLocation *,
                           std::underlying_type_t<Relation>>
            succs;
        std::unordered_map<const AbstractLocation *,
                           std::underlying_type_t<Relation>>
            preds;
    };

  public:
    LocationDependencyGraph() {}
    LocationDependencyGraph(const LocationDependencyGraph &) = delete;
    LocationDependencyGraph(LocationDependencyGraph &&)      = default;
    auto operator=(const LocationDependencyGraph &)
        -> LocationDependencyGraph & = delete;
    auto operator=(LocationDependencyGraph &&)
        -> LocationDependencyGraph & = default;

    auto add_location(AbstractLocation *l) -> void
    {
        if (l->space == AbstractAddressSpace::Constant
            || l->space == AbstractAddressSpace::Label
            || l->space == AbstractAddressSpace::Temporary)
            return;

        if (!_vertices.contains(l->space))
        {
            _vertices.insert(std::make_pair(
                l->space,
                std::unordered_map<const AbstractLocation *, Vertex>()));
        }
        if (!_vertices[l->space].contains(l))
        {
            _vertices[l->space].insert(std::make_pair(l, Vertex(l)));
            Vertex &l_v = _vertices[l->space].at(l);
            for (auto &v : _vertices[l->space])
            {
                if (v.first == l) continue;
                if (v.first->pool != l->pool) continue;
                if (overlapping(l, v.first))
                {
                    if (including(l, v.first))
                        link(l_v, v.second, R_Including);
                    else if (including(v.first, l))
                        link(v.second, l_v, R_Including);
                    else
                    {
                        link(l_v, v.second, R_Overlapping);
                        link(v.second, l_v, R_Overlapping);
                    }
                }
            }
        }
    }
    auto remove_location(AbstractLocation *l) -> void
    {
        if (l->space == AbstractAddressSpace::Constant
            || l->space == AbstractAddressSpace::Label
            || l->space == AbstractAddressSpace::Temporary)
            return;
        if (!_vertices.contains(l->space)) return;
        std::unordered_map<const AbstractLocation *, Vertex> &map =
            _vertices[l->space];
        auto it = map.find(l);
        if (it == map.end()) return;
        for (auto &s : it->second.succs)
        {
            map.at(s.first).preds.erase(it->first);
        }
        for (auto &s : it->second.preds)
        {
            map.at(s.first).succs.erase(it->first);
        }
        map.erase(it);
    }
    auto relation(const AbstractLocation *from,
                  const AbstractLocation *to) const
        -> std::underlying_type_t<Relation>
    {
        if (from->space != to->space || from->pool != to->pool)
            return R_NonOverlapping;
        if (from->space == AbstractAddressSpace::Constant
            || from->space == AbstractAddressSpace::Label
            || from->space == AbstractAddressSpace::Temporary)
            return R_NonOverlapping;
        auto map_it = _vertices.find(from->space);
        if (map_it == _vertices.end()) return R_Unknown;
        const std::unordered_map<const AbstractLocation *, Vertex> &map =
            map_it->second;
        auto f_it = map.find(from);
        if (f_it == map.end()) return R_Unknown;
        auto e_it = f_it->second.succs.find(to);
        if (e_it == f_it->second.succs.end())
            return R_NonOverlapping;
        else
            return e_it->second;
    }
    auto succs(const AbstractLocation *loc) const -> std::ranges::ref_view<
        const std::unordered_map<const AbstractLocation *,
                                 std::underlying_type_t<Relation>>>
    {
        static const std::unordered_map<const AbstractLocation *,
                                        std::underlying_type_t<Relation>>
            empty;
        if (loc->space == AbstractAddressSpace::Constant
            || loc->space == AbstractAddressSpace::Label
            || loc->space == AbstractAddressSpace::Temporary)
            return std::views::all(empty);
        auto map_it = _vertices.find(loc->space);
        if (map_it == _vertices.end()) return std::views::all(empty);
        const std::unordered_map<const AbstractLocation *, Vertex> &map =
            map_it->second;
        auto f_it = map.find(loc);
        if (f_it == map.end()) return std::views::all(empty);
        return std::views::all(f_it->second.succs);
    }
    auto succ_count(const AbstractLocation *loc) const -> std::size_t
    {
        if (loc->space == AbstractAddressSpace::Constant
            || loc->space == AbstractAddressSpace::Label
            || loc->space == AbstractAddressSpace::Temporary)
            return 0;
        auto map_it = _vertices.find(loc->space);
        if (map_it == _vertices.end()) return 0;
        const std::unordered_map<const AbstractLocation *, Vertex> &map =
            map_it->second;
        auto f_it = map.find(loc);
        if (f_it == map.end()) return 0;
        return f_it->second.succs.size();
    }
    auto preds(const AbstractLocation *loc) const -> std::ranges::ref_view<
        const std::unordered_map<const AbstractLocation *,
                                 std::underlying_type_t<Relation>>>
    {
        static const std::unordered_map<const AbstractLocation *,
                                        std::underlying_type_t<Relation>>
            empty;
        if (loc->space == AbstractAddressSpace::Constant
            || loc->space == AbstractAddressSpace::Label
            || loc->space == AbstractAddressSpace::Temporary)
            return std::views::all(empty);
        auto map_it = _vertices.find(loc->space);
        if (map_it == _vertices.end()) return std::views::all(empty);
        const std::unordered_map<const AbstractLocation *, Vertex> &map =
            map_it->second;
        auto f_it = map.find(loc);
        if (f_it == map.end()) return std::views::all(empty);
        return std::views::all(f_it->second.preds);
    }
    auto pred_count(const AbstractLocation *loc) const -> std::size_t
    {
        if (loc->space == AbstractAddressSpace::Constant
            || loc->space == AbstractAddressSpace::Label
            || loc->space == AbstractAddressSpace::Temporary)
            return 0;
        auto map_it = _vertices.find(loc->space);
        if (map_it == _vertices.end()) return 0;
        const std::unordered_map<const AbstractLocation *, Vertex> &map =
            map_it->second;
        auto f_it = map.find(loc);
        if (f_it == map.end()) return 0;
        return f_it->second.preds.size();
    }
    auto clear() -> void { _vertices.clear(); }
    auto clone() -> LocationDependencyGraph
    {
        LocationDependencyGraph g;
        g._vertices = _vertices;
        return g;
    }

    friend auto operator<<(std::ostream &os, const LocationDependencyGraph &g)
        -> std::ostream &
    {
        // dump nodes
        for (const auto &m : g._vertices)
        {
            for (const auto &v : m.second)
            {
                os << std::hex << "node"
                   << reinterpret_cast<std::size_t>(v.first);
                os << " [ label=\"" << v.first->identifier();
                os << "\", shape=\"circle\" ];\n";
            }
        }
        // link nodes
        for (auto &m : g._vertices)
        {
            for (const auto &v : m.second)
            {
                for (const auto &to : v.second.succs)
                {
                    os << std::hex << "node"
                       << reinterpret_cast<std::size_t>(v.first) << " -> "
                       << "node" << reinterpret_cast<std::size_t>(to.first)
                       << " [";
                    std::underlying_type_t<LocationDependencyGraph::Relation>
                        rel = to.second;
                    if (rel == LocationDependencyGraph::R_Including)
                        os << "color=\"blue\"";
                    else if (rel == LocationDependencyGraph::R_Overlapping)
                        os << "color=\"red\"";
                    os << "];\n";
                }
            }
        }
        return os;
    }

  private:
    auto including(const AbstractLocation *l, const AbstractLocation *r) -> bool
    {
        // fast check
        if (l->stride == 0 && r->stride == 0 || l->stride == l->size)
        {
            return l->lower_bound <= r->lower_bound
                   && r->upper_bound + r->size <= l->upper_bound + l->size;
        }
        if (r->stride == 0 && l->size == r->size
            && (l->lower_bound == r->lower_bound
                || l->upper_bound == r->lower_bound))
        {
            return true;
        }
        // s1[a,b]w1
        // s2[c,d]w2
        z3::context ctx;
        z3::expr s1 = ctx.int_val(l->stride);
        z3::expr a  = ctx.int_val(l->lower_bound);
        z3::expr b  = ctx.int_val(l->upper_bound);
        z3::expr w1 = ctx.int_val(l->size);
        z3::expr s2 = ctx.int_val(r->stride);
        z3::expr c  = ctx.int_val(r->lower_bound);
        z3::expr d  = ctx.int_val(r->upper_bound);
        z3::expr w2 = ctx.int_val(r->size);
        z3::expr x  = ctx.int_const("x");
        z3::expr y  = ctx.int_const("y");
        z3::solver s(ctx);
        s.add(!((a + s1 * x <= c + s2 * y)
                && (c + s2 * y + w2 - 1 <= a + s1 * x + w1 - 1)));
        return s.check() == z3::sat ? false : true;
    }
    auto overlapping(const AbstractLocation *l, const AbstractLocation *r)
        -> bool
    {
        // fast check
        if (l->stride == 0 && r->stride == 0)
        {
            return l->lower_bound <= r->lower_bound
                   && r->lower_bound <= l->lower_bound + l->size;
        }
        // s1[a,b]w1
        // s2[c,d]w2
        z3::context ctx;
        z3::expr s1 = ctx.int_val(l->stride);
        z3::expr a  = ctx.int_val(l->lower_bound);
        z3::expr b  = ctx.int_val(l->upper_bound);
        z3::expr w1 = ctx.int_val(l->size);
        z3::expr s2 = ctx.int_val(r->stride);
        z3::expr c  = ctx.int_val(r->lower_bound);
        z3::expr d  = ctx.int_val(r->upper_bound);
        z3::expr w2 = ctx.int_val(r->size);
        z3::expr x  = ctx.int_const("x");
        z3::expr y  = ctx.int_const("y");
        z3::solver s(ctx);
        s.add((a + s1 * x <= c + s2 * y)
              && (c + s2 * y <= a + s1 * x + w1 - 1));
        return s.check() == z3::sat ? true : false;
    }
    auto link(Vertex &from, Vertex &to, std::underlying_type_t<Relation> rel)
        -> void
    {
        from.succs.insert(std::make_pair(to.loc, rel));
        to.preds.insert(std::make_pair(from.loc, rel));
    }

  private:
    std::unordered_map<std::size_t,
                       std::unordered_map<const AbstractLocation *, Vertex>>
        _vertices;
};
}  // namespace amber
#endif