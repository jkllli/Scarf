#ifndef AMBER_ANALYSIS_DFS_H
#define AMBER_ANALYSIS_DFS_H

#include "graph_traits.h"
#include <unordered_map>
#include <stack>
#include <memory>
#include <vector>
#include <numeric>
#include <deque>
#include "../error_handling.h"

namespace amber
{
// Efficient chaotic iteration strategies with widenings
// https://link.springer.com/chapter/10.1007/BFb0039704
template <typename _Graph>
class WeakTopologicalOrdering
{
    using traits      = graph_traits<_Graph>;
    using vertex_type = typename traits::vertex_type;

  private:
    struct Element
    {
        enum Type
        {
            LParen,
            Vertex,
            RParen,
        };
        Element(Type t_) : t(t_) {}
        Element(const vertex_type &v_) : t(Vertex), v(v_) {}

        Type t;
        vertex_type v = {};
    };

    struct DecompositionContext
    {
        std::unordered_map<vertex_type, std::size_t> DFN;
        std::size_t NUM = 0;
        std::stack<vertex_type> S;
    };

    auto partition(const vertex_type &root) -> void
    {
        DecompositionContext ctx;
        for (const auto &v : traits::vertices(_graph))
        {
            ctx.DFN.insert(std::make_pair(v, 0));
        }
        visit(root, _ordering, ctx);
    }
    auto component(const vertex_type &vertex, DecompositionContext &ctx)
        -> std::deque<Element>
    {
        std::deque<Element> par;
        for (const auto &succ : traits::succs(_graph, vertex))
        {
            if (ctx.DFN.at(succ) == 0)
            {
                visit(succ, par, ctx);
            }
        }
        par.push_front(Element(vertex));
        par.push_front(Element(Element::LParen));
        par.push_back(Element(Element::RParen));
        return par;
    }
    auto visit(const vertex_type &vertex,
               std::deque<Element> &par,
               DecompositionContext &ctx) -> std::size_t
    {
        std::size_t head, min;
        bool loop = false;
        ctx.S.push(vertex);
        ctx.NUM += 1;
        head = ctx.DFN[vertex] = ctx.NUM;
        for (const auto &succ : traits::succs(_graph, vertex))
        {
            auto succ_dfn = ctx.DFN.at(succ);
            if (succ_dfn == 0)
            {
                min = visit(succ, par, ctx);
            }
            else
                min = succ_dfn;
            if (min <= head)
            {
                head = min;
                loop = true;
            }
        }
        if (head == ctx.DFN.at(vertex))
        {
            ctx.DFN[vertex]     = std::numeric_limits<std::size_t>::max();
            vertex_type element = ctx.S.top();
            ctx.S.pop();
            if (loop)
            {
                while (element != vertex)
                {
                    ctx.DFN[element] = 0;
                    element          = ctx.S.top();
                    ctx.S.pop();
                }
                auto c = component(vertex, ctx);
                par.insert(par.begin(), c.begin(), c.end());
            }
            else
            {
                par.push_front(Element(vertex));
            }
        }
        return head;
    }

  public:
    WeakTopologicalOrdering(_Graph &g) : _graph(g) {}

    auto construct(const vertex_type &root) -> void { partition(root); }

    auto ordering() const -> const std::deque<Element> & { return _ordering; }

  private:
    _Graph &_graph;
    std::deque<Element> _ordering;
};
}  // namespace amber

#endif