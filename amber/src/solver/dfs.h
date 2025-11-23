#ifndef AMBER_ANALYSIS_DFS_H
#define AMBER_ANALYSIS_DFS_H

#include "../representation/graph_traits.h"
#include <unordered_map>

namespace amber
{
template <typename _Graph>
class DFSVisitor
{
    using traits      = graph_traits<_Graph>;
    using vertex_type = typename traits::vertex_type;

  public:
    ~DFSVisitor() = default;

    virtual auto visit_vertex(const vertex_type &v) -> void {}
    virtual auto leave_vertex(const vertex_type &v) -> void {}
    virtual auto tree_edge(const vertex_type &from, const vertex_type &to)
        -> void
    {}
    virtual auto back_edge(const vertex_type &v, const vertex_type &to) -> void
    {}
    virtual auto forward_edge(const vertex_type &v, const vertex_type &to)
        -> void
    {}
    virtual auto cross_edge(const vertex_type &v, const vertex_type &to) -> void
    {}
};

template <typename _Graph>
class DFSIterator
{
    using traits      = graph_traits<_Graph>;
    using vertex_type = typename traits::vertex_type;

  private:
    auto do_dfs(const vertex_type &u) -> void
    {
        std::size_t u_start = _time;
        _start[u]           = _time;
        _time += 1;
        _visitor.visit_vertex(u);
        for (const auto &v : traits::succs(_graph, u))
        {
            if (!_start.contains(v))
            {
                _visitor.tree_edge(u, v);
                do_dfs(v);
            }
            else
            {
                std::size_t v_start = _start[v];
                if (_end.contains(v))
                {
                    if (u_start < v_start)
                        _visitor.forward_edge(u, v);
                    else
                        _visitor.cross_edge(u, v);
                }
                else
                {
                    _visitor.back_edge(u, v);
                }
            }
        }
        _end[u] = _time;
        _time += 1;
    }
    auto clear_context()
    {
        _time = 0;
        _start.clear();
        _end.clear();
    }

  public:
    DFSIterator(_Graph &g, DFSVisitor<_Graph> &v) : _graph(g), _visitor(v)
    {
        clear_context();
    }

    auto iterate() -> void
    {
        clear_context();
        for (const auto &u : traits::vertices(_graph))
        {
            if (!_start.contains(u)) do_dfs(u);
        }
    }
    auto iterate(const vertex_type &u) -> void
    {
        clear_context();
        do_dfs(u);
    }

  private:
    _Graph &_graph;
    DFSVisitor<_Graph> &_visitor;
    std::size_t _time;
    std::unordered_map<vertex_type, std::size_t> _start;
    std::unordered_map<vertex_type, std::size_t> _end;
};
}  // namespace amber

#endif