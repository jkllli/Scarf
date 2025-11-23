#ifndef AMBER_ANALYSIS_CALL_GRAPH_H
#define AMBER_ANALYSIS_CALL_GRAPH_H

#include "function.h"
#include <unordered_map>
#include <unordered_set>
namespace amber
{
class CallGraph
{
  public:
    enum EdgeLabel
    {
        E_Direct   = 0x1,
        E_Indirect = 0x2,
    };
    struct Edge
    {
        std::underlying_type_t<EdgeLabel> label;
        std::unordered_set<Function *> callees;
    };
    struct Vertex
    {
        friend class CallGraph;

      public:
        Vertex(Function *f) : function(f) {}

      private:
        Function *function = nullptr;
        std::unordered_map<const MicroCode *, Edge> callsites;
        std::unordered_set<const MicroCode *> callers;
    };

    auto add_function(Function *f) -> void
    {
        if (_vertex_map.contains(f)) return;

        _vertex_map.insert(std::make_pair(f, Vertex(f)));
    }
    auto remove_function(Function *f) -> void
    {
        auto it = _vertex_map.find(f);
        if (it == _vertex_map.end()) return;
        for (const auto &caller : it->second.callers) unlink(caller, f);
        for (const auto &callsite : it->second.callsites)
            for (const auto &callee : callsite.second.callees)
                unlink(callsite.first, callee);

        _vertex_map.erase(f);
    }
    auto link(const MicroCode *callsite,
              Function *callee,
              std::underlying_type_t<EdgeLabel> lb) -> void
    {
        auto it    = _vertex_map.find(callsite->instr->func);
        auto it_ee = _vertex_map.find(callee);
        if (it == _vertex_map.end() || it_ee == _vertex_map.end()) return;
        if (!it->second.callsites.contains(callsite))
        {
            Edge e;
            e.label = lb;
            e.callees.insert(callee);
            it->second.callsites.insert(std::make_pair(callsite, e));
        }
        else
        {
            it->second.callsites[callsite].callees.insert(callee);
            it->second.callsites[callsite].label = lb;
        }
        it_ee->second.callers.insert(callsite);
    }
    auto unlink(const MicroCode *callsite, Function *callee) -> void
    {
        auto it    = _vertex_map.find(callsite->instr->func);
        auto it_ee = _vertex_map.find(callsite->instr->func);
        if (it == _vertex_map.end() || it_ee == _vertex_map.end()) return;
        it->second.callsites[callsite].callees.erase(callee);
        it_ee->second.callers.erase(callsite);
    }
    auto linked(const MicroCode *callsite, Function *callee) -> bool
    {
        auto it_ee = _vertex_map.find(callsite->instr->func);
        if (it_ee == _vertex_map.end()) return false;
        return it_ee->second.callers.contains(callsite);
    }
    auto edge_label(const MicroCode *callsite)
        -> std::underlying_type_t<EdgeLabel> &
    {
        return _vertex_map.at(callsite->instr->func).callsites[callsite].label;
    }
    auto edge_label(const MicroCode *callsite) const
        -> std::underlying_type_t<EdgeLabel>
    {
        return _vertex_map.at(callsite->instr->func)
            .callsites.at(callsite)
            .label;
    }
    auto add_callsite(const MicroCode *callsite) -> void
    {
        _vertex_map.at(callsite->instr->func).callsites.insert(
            std::make_pair(callsite, Edge()));
    }
    auto remove_callsite(const MicroCode *callsite) -> void
    {
        for (const auto &callee :
             _vertex_map.at(callsite->instr->func).callsites[callsite].callees)
        {
            _vertex_map.at(callee).callers.erase(callsite);
        }
        _vertex_map.at(callsite->instr->func).callsites.erase(callsite);
    }
    auto callsites(Function *f) const
    {
        return std::views::keys(_vertex_map.at(f).callsites);
    }
    auto callees(const MicroCode *callsite) const
    {
        return std::views::all(_vertex_map.at(callsite->instr->func)
                                   .callsites.at(callsite)
                                   .callees);
    }
    auto callers(Function *f) const
    {
        return std::views::all(_vertex_map.at(f).callers);
    }
    auto clear() -> void { _vertex_map.clear(); }

    friend auto operator<<(std::ostream &os, const CallGraph &g)
        -> std::ostream &
    {
        os << "digraph { subgraph cluster{\n";
        os << "\tlabel=\"Call Graph\";\n";
        // dump nodes
        for (const auto &v : g._vertex_map)
        {
            Function *func = v.first;
            os << std::hex << "node" << reinterpret_cast<std::size_t>(func);
            os << " [label=\"FUNC_0x" << func->entry_point
               << "\" shape=\"circle\" ];\n";
        }
        // link nodes
        for (const auto &v : g._vertex_map)
        {
            Function *func = v.first;
            for (const auto &callsite : g.callsites(func))
            {
                for (const auto &callee : g.callees(callsite))
                {
                    os << std::hex << "node"
                       << reinterpret_cast<std::size_t>(func) << " -> "
                       << "node" << reinterpret_cast<std::size_t>(callee)
                       << " [";
                    if (g.edge_label(callsite) == CallGraph::E_Direct)
                        os << "color=\"blue\"";
                    else if (g.edge_label(callsite) == CallGraph::E_Indirect)
                        os << "color=\"red\"";
                    os << " label=\"0x" << callsite->instr->address << "\"];\n";
                }
            }
        }
        os << "}}\n";
        return os;
    }

  private:
    std::unordered_map<Function *, Vertex> _vertex_map;
};
}  // namespace amber
#endif