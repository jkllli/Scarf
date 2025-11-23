#ifndef AMBER_ANALYSIS_CFG_H
#define AMBER_ANALYSIS_CFG_H

#include "ir.h"
#include "instruction.h"
#include <unordered_map>
#include <deque>

namespace amber
{
/*
    control flow graph
*/
class CFG
{
  public:
    enum VertexType
    {
        V_BasicBlock,
        V_Entry,
        V_Exit,
        V_Call,
        V_CallReturn,
    };
    enum EdgeLabel  // make this compatible to the definition of RawCFG
    {
        E_Trivial        = 0x1,
        E_Branch         = 0x2,
        E_IndirectBranch = 0x3,
        E_CallToReturn   = 0x4,
        E_Call           = 0x5,
        E_Return         = 0x6,
        E_TypeMask       = 0xF,
        E_CondTrue       = 0x1000,
        E_CondFalse      = 0x2000,
        E_CondMask       = 0xF000,
    };
    struct Partition;
    struct Vertex
    {
        friend class CFG;
        friend auto operator<<(std::ostream &os, const Partition &part)
            -> std::ostream &;

        Vertex(Partition *p, VertexType t) : part(p), type(t) {}

        template <typename... Args>
        auto add_back_code(Args &&...args) -> void
        {
            _codes.emplace_back(
                std::make_unique<IRCode>(std::forward<Args>(args)...));
        }
        template <typename... Args>
        auto add_front_code(Args &&...args) -> void
        {
            _codes.emplace_front(
                std::make_unique<IRCode>(std::forward<Args>(args)...));
        }
        template <typename Pred>
        auto remove_codes(Pred &&pred)
        {
            std::deque<std::unique_ptr<IRCode>> new_codes;
            for (auto &code : _codes)
            {
                if (!pred(code.get()))
                {
                    new_codes.push_back(std::move(code));
                }
            }
            _codes = std::move(new_codes);
        }

        auto codes() const
        {
            return std::views::all(_codes)
                   | std::views::transform(
                       [](const std::unique_ptr<IRCode> &v) -> IRCode * {
                           return v.get();
                       });
        }

        Partition *part;
        VertexType type;

      private:
        std::deque<std::unique_ptr<IRCode>> _codes;
        std::unordered_map<Vertex *, std::underlying_type_t<EdgeLabel>> succs;
        std::unordered_set<Vertex *> preds;
    };
    struct Partition
    {
        friend class CFG;
        friend auto operator<<(std::ostream &os, const Partition &part)
            -> std::ostream &;

        Partition(Function *f) : func(f) {}

        auto entry() -> Vertex * { return _vertices[0].get(); }
        auto exit() -> Vertex * { return _vertices[1].get(); }
        auto add_vertex(VertexType type) -> Vertex *
        {
            _vertices.push_back(std::make_unique<Vertex>(this, type));
            return _vertices.back().get();
        }

        auto vertices() const
        {
            return std::views::all(_vertices)
                   | std::views::transform(
                       [](const std::unique_ptr<Vertex> &v) -> Vertex * {
                           return v.get();
                       });
        }

        Function *func;

      private:
        std::vector<std::unique_ptr<Vertex>> _vertices;
        std::unordered_map<Vertex *, std::size_t> _xref_counts;
    };

  public:
    auto add_partition(Function *f) -> Partition *
    {
        auto it = _partitions.find(f);
        if (it != _partitions.end()) return it->second.get();

        auto new_p = std::make_unique<Partition>(f);
        new_p->_vertices.push_back(
            std::make_unique<Vertex>(new_p.get(), V_Entry));
        new_p->_vertices.push_back(
            std::make_unique<Vertex>(new_p.get(), V_Exit));
        Partition *p = new_p.get();
        _partitions.insert(std::make_pair(f, std::move(new_p)));
        return p;
    }
    auto remove_partition(Partition *part) -> void
    {
        clear(part);
        _partitions.erase(part->func);
    }
    auto link(Vertex *from, Vertex *to, std::underlying_type_t<EdgeLabel> lb)
        -> void
    {
        if (!linked(from, to))
        {
            from->succs.insert(std::make_pair(to, lb));
            to->preds.insert(from);
            if (from->part != to->part)
            {
                from->part->_xref_counts.insert(std::make_pair(from, 0));
                from->part->_xref_counts[from] += 1;
                to->part->_xref_counts.insert(std::make_pair(to, 0));
                to->part->_xref_counts[to] += 1;
            }
        }
    }
    auto unlink(Vertex *from, Vertex *to) -> void
    {
        from->succs.erase(to);
        to->preds.erase(from);
        if (from->part != to->part)
        {
            from->part->_xref_counts[from] -= 1;
            if (from->part->_xref_counts[from] == 0)
                from->part->_xref_counts.erase(from);
            to->part->_xref_counts[to] -= 1;
            if (to->part->_xref_counts[to] == 0)
                to->part->_xref_counts.erase(to);
        }
    }
    auto linked(Vertex *from, Vertex *to) -> bool
    {
        return from->succs.contains(to);
    }
    auto edge_label(Vertex *from, Vertex *to)
        -> std::underlying_type_t<EdgeLabel> &
    {
        return from->succs.at(to);
    }
    auto edge_label(Vertex *from, Vertex *to) const
        -> std::underlying_type_t<EdgeLabel>
    {
        auto it = from->succs.find(to);
        if (it != from->succs.end()) return it->second;
        return {};
    }
    auto succs(Vertex *v) const { return std::views::keys(v->succs); }
    auto succ_count(Vertex *v) const { return v->succs.size(); }
    auto preds(Vertex *v) const { return std::views::all(v->preds); }
    auto pred_count(Vertex *v) const { return v->preds.size(); }

    auto clear() -> void { _partitions.clear(); }
    auto clear(Partition *part) -> void
    {
        // unlink all inter-partition edges
        for (auto &xref_v : part->_xref_counts)
        {
            for (auto &in : xref_v.first->preds)
            {
                in->succs.erase(xref_v.first);
            }
            for (auto &out : xref_v.first->succs)
            {
                out.first->preds.erase(xref_v.first);
            }
        }
        part->_vertices.clear();
        part->_vertices.push_back(std::make_unique<Vertex>(part, V_Entry));
        part->_vertices.push_back(std::make_unique<Vertex>(part, V_Exit));
        part->_xref_counts.clear();
    }
    static auto dump_node(std::ostream &os, Vertex *v) -> void
    {
        std::uint64_t addr = 0;
        for (const auto &c : v->_codes)
        {
            if (c->micro_code != nullptr)
            {
                addr = c->micro_code->instr->address;
                break;
            }
        }
        os << std::hex << "node" << reinterpret_cast<std::size_t>(v);
        if (v->type == V_Entry)
            os << " [ label=\"Entry\" shape=\"box\" color=\"blue\" "
                  "fontcolor=\"blue\" ];\n";
        else if (v->type == V_Exit)
            os << " [ label=\"Exit\" shape=\"box\" color=\"green\" "
                  "fontcolor=\"green\" ];\n";
        else if (v->type == V_CallReturn)
            os << " [ label=\"return from 0x" << addr
               << "\" shape=\"box\" color=\"darkgreen\" "
                  "fontcolor=\"darkgreen\" ];\n";
        else
        {
            if (v->type == V_Call)
                os << " [ shape=\"box\" color=\"cyan\" fontcolor "
                      "=\"cyan\" "
                      "label=\"callsite 0x"
                   << addr << "\\n";
            else
                os << " [ shape=\"box\" label=\"BB_0x" << addr << "\\n";
            for (const auto &code : v->_codes)
            {
                os << *code << "\\n";
            }
            os << "\" ];\n";
        }
    }
    static auto dump_edge(std::ostream &os, Vertex *from, Vertex *to) -> void
    {
        os << std::hex << "node" << reinterpret_cast<std::size_t>(from)
           << " -> "
           << "node" << reinterpret_cast<std::size_t>(to) << " [";
        std::underlying_type_t<CFG::EdgeLabel> lb = from->succs[to];
        if ((lb & CFG::E_TypeMask) == CFG::E_Branch)
            os << "color=\"yellow\"";
        else if ((lb & CFG::E_TypeMask) == CFG::E_IndirectBranch)
            os << "color=\"orange\"";
        else if ((lb & CFG::E_TypeMask) == CFG::E_CallToReturn)
            os << "color=\"purple\"";
        else if ((lb & CFG::E_TypeMask) == CFG::E_Call)
            os << "color=\"cyan\"";
        else if ((lb & CFG::E_TypeMask) == CFG::E_Return)
            os << "color=\"darkgreen\"";
        if ((lb & CFG::E_CondMask) == CFG::E_CondTrue)
            os << "label=true";
        else if ((lb & CFG::E_CondMask) == CFG::E_CondFalse)
            os << "label=false";
        os << "];\n";
    }
    friend auto operator<<(std::ostream &os, const Partition &part)
        -> std::ostream &
    {
        // dump nodes
        for (const auto &v : part._vertices) CFG::dump_node(os, v.get());
        // link nodes
        for (const auto &v : part._vertices)
        {
            for (const auto &succ : v->succs)
            {
                if (succ.first->part == v->part)
                    CFG::dump_edge(os, v.get(), succ.first);
            }
        }

        return os;
    }
    friend auto operator<<(std::ostream &os, const CFG &g) -> std::ostream &
    {
        // dump nodes
        for (const auto &p : g._partitions)
        {
            for (const auto &v : p.second->vertices()) CFG::dump_node(os, v);
        }
        // link nodes
        for (const auto &p : g._partitions)
        {
            for (const auto &v : p.second->vertices())
            {
                for (const auto &succ : g.succs(v))
                {
                    CFG::dump_edge(os, v, succ);
                }
            }
        }
        return os;
    }

  private:
    std::unordered_map<Function *, std::unique_ptr<Partition>> _partitions;
};
}  // namespace amber
#endif