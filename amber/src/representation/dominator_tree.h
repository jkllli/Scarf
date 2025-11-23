#ifndef AMBER_ANALYSIS_DOMINATOR_TREE_H
#define AMBER_ANALYSIS_DOMINATOR_TREE_H

#include <unordered_map>
#include <unordered_set>
#include "program.h"

namespace amber
{
/*
    dominator tree of graph
*/
template <typename _GraphTraits>
class DominatorTree
{
    using graph_traits  = _GraphTraits;
    using graph_type    = typename graph_traits::graph_type;
    using vertex_handle = typename graph_traits::vertex_handle;

  private:
    // calculate dominator tree
    struct LengauerTarjan
    {
        std::unordered_map<vertex_handle, vertex_handle> parent;
        std::unordered_map<vertex_handle, std::size_t> semi;
        std::unordered_map<std::size_t, vertex_handle> vertex;
        std::unordered_map<vertex_handle, std::unordered_set<vertex_handle>>
            bucket;
        std::unordered_map<vertex_handle, vertex_handle> dom;
        std::size_t n;
        std::unordered_map<vertex_handle, vertex_handle> ancestor;
        std::unordered_map<vertex_handle, vertex_handle> label;
        std::unordered_map<vertex_handle, vertex_handle> child;
        std::unordered_map<vertex_handle, std::size_t> size;
    };
    auto lengauer_tarjan_dfs(const graph_type &g,
                             LengauerTarjan &lt,
                             vertex_handle v) -> void
    {
        lt.n            = lt.n + 1;
        lt.semi[v]      = lt.n;
        lt.vertex[lt.n] = v;
        lt.label[v]     = v;
        lt.ancestor[v]  = nullptr;
        lt.child[v]     = nullptr;
        lt.size[v]      = 1;
        for (const auto &w : graph_traits::succs(g, v))
        {
            if (lt.semi[w] == 0)
            {
                lt.parent[w] = v;
                lengauer_tarjan_dfs(g, lt, w);
            }
        }
    }
    auto lengauer_tarjan_compress(LengauerTarjan &lt, vertex_handle v) -> void
    {
        if (lt.ancestor[lt.ancestor[v]] != nullptr)
        {
            lengauer_tarjan_compress(lt, lt.ancestor[v]);
            if (lt.semi[lt.label[lt.ancestor[v]]] < lt.semi[lt.label[v]])
                lt.label[v] = lt.label[lt.ancestor[v]];
            lt.ancestor[v] = lt.ancestor[lt.ancestor[v]];
        }
    }
    auto lengauer_tarjan_eval(LengauerTarjan &lt, vertex_handle v)
        -> vertex_handle
    {
        if (lt.ancestor[v] == nullptr) return lt.label[v];
        lengauer_tarjan_compress(lt, v);
        if (lt.semi[lt.label[lt.ancestor[v]]] >= lt.semi[lt.label[v]])
            return lt.label[v];
        else
            return lt.label[lt.ancestor[v]];
    }
    auto lengauer_tarjan_link(LengauerTarjan &lt,
                              vertex_handle v,
                              vertex_handle w) -> void
    {
        vertex_handle s = w;
        while (lt.semi[lt.label[w]] < lt.semi[lt.label[lt.child[s]]])
        {
            if (lt.size[s] + lt.size[lt.child[lt.child[s]]]
                >= 2 * lt.size[lt.child[s]])
            {
                lt.ancestor[lt.child[s]] = s;
                lt.child[s]              = lt.child[lt.child[s]];
            }
            else
            {
                lt.size[lt.child[s]] = lt.size[s];
                lt.ancestor[s]       = lt.child[s];
                s                    = lt.ancestor[s];
            }
        }
        lt.label[s] = lt.label[w];
        lt.size[v]  = lt.size[v] + lt.size[w];
        if (lt.size[v] < 2 * lt.size[w])
        {
            std::swap(s, lt.child[v]);
        }
        while (s)
        {
            lt.ancestor[s] = v;
            s              = lt.child[s];
        }
    }

  public:
    auto generate(const graph_type &g)
    {
        clear();
        // Lengauer-Tarjan algorithm
        // https://dl.acm.org/doi/pdf/10.1145/357062.357071
        LengauerTarjan lt;
        // step1
        lt.n              = 0;
        lt.size[nullptr]  = 0;
        lt.label[nullptr] = nullptr;
        lt.semi[nullptr]  = 0;
        for (const auto &v : graph_traits::vertices(g))
        {
            lt.semi[v]   = 0;
            lt.bucket[v] = std::unordered_set<vertex_handle>();
        }
        lengauer_tarjan_dfs(g, lt, graph_traits::entry(g));
        for (std::size_t i = lt.n; i >= 2; --i)
        {
            vertex_handle w = lt.vertex[i];
            // step2
            for (auto &v : graph_traits::preds(g, w))
            {
                vertex_handle u = lengauer_tarjan_eval(lt, v);
                if (lt.semi[u] < lt.semi[w]) lt.semi[w] = lt.semi[u];
            }
            lt.bucket[lt.vertex[lt.semi[w]]].insert(w);
            lengauer_tarjan_link(lt, lt.parent[w], w);
            // step3
            for (auto &v : lt.bucket[lt.parent[w]])
            {
                vertex_handle u = lengauer_tarjan_eval(lt, v);
                if (lt.semi[u] < lt.semi[v])
                    lt.dom[v] = u;
                else
                    lt.dom[v] = lt.parent[w];
            }
            lt.bucket[lt.parent[w]].clear();
        }
        // step4
        for (std::size_t i = 2; i <= lt.n; ++i)
        {
            vertex_handle w = lt.vertex[i];
            if (lt.dom[w] != lt.vertex[lt.semi[w]])
                lt.dom[w] = lt.dom[lt.dom[w]];
        }

        // final
        for (const auto &v : graph_traits::vertices(g))
        {
            _succs.insert(
                std::make_pair(v, std::unordered_set<vertex_handle>()));
            _pred.insert(std::make_pair(v, nullptr));
        }
        for (const auto &dom_r : lt.dom)
        {
            // if x = dom(y), then x -> y is an edge
            vertex_handle x = dom_r.second;
            vertex_handle y = dom_r.first;
            _succs[x].insert(y);
            _pred[y] = x;
        }
    }

    auto succs(vertex_handle v) const { return std::views::all(_succs.at(v)); }
    auto succs() const { return std::views::all(_succs); }

    auto dom(vertex_handle x, vertex_handle y) const -> bool
    {
        while (_pred.at(y))
        {
            if (_pred.at(y) == x) return true;
            y = _pred.at(y);
        }
        return false;
    }
    auto sdom(vertex_handle x, vertex_handle y) const -> bool
    {
        // x sdom y iff x dom y and x != y
        if (x == y) return false;
        return dom(x, y);
    };

    auto clear() -> void
    {
        _succs.clear();
        _pred.clear();
    }

  private:
    std::unordered_map<vertex_handle, std::unordered_set<vertex_handle>> _succs;
    std::unordered_map<vertex_handle, vertex_handle> _pred;
};

namespace detail
{
struct function_cfg_dominator_tree_traits
{
    using graph_type    = Function;
    using vertex_handle = CFG::Vertex *;

    static auto vertices(const Function &f) { return f.cfg_partition->vertices(); }
    static auto entry(const Function &f) { return f.cfg_partition->entry(); }
    static auto succs(const Function &f, CFG::Vertex *v)
    {
        return f.space->program->cfg.succs(v);
    }
    static auto preds(const Function &f, CFG::Vertex *v)
    {
        return f.space->program->cfg.preds(v);
    }
};
}  // namespace detail

using CFGPartitionDomTree =
    DominatorTree<detail::function_cfg_dominator_tree_traits>;
}  // namespace amber
#endif