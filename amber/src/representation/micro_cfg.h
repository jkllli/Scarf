#ifndef AMBER_ANALYSIS_MICRO_CFG_H
#define AMBER_ANALYSIS_MICRO_CFG_H

#include "instruction.h"
#include <unordered_map>
#include <unordered_set>
#include <memory>
#include <ranges>
#include "../error_handling.h"

namespace amber
{
// micro code control flow graph, intra-procedural
class MicroCFG
{
  public:
    enum VertexType
    {
        V_BasicBlock,
        V_Entry,
        V_Exit,
    };
    enum EdgeLabel
    {
        E_Fallthrough    = 0x1,
        E_Branch         = 0x2,
        E_IndirectBranch = 0x3,
        E_CallToReturn   = 0x4,
        E_TypeMask       = 0xF,
        E_CondTrue       = 0x1000,
        E_CondFalse      = 0x2000,
        E_CondMask       = 0xF000,
    };
    struct Vertex
    {
        friend class MicroCFG;

        Vertex(VertexType t) : type(t) {}

        VertexType type;
        std::vector<MicroCode *> micro_codes;

      private:
        std::unordered_map<Vertex *, std::underlying_type_t<EdgeLabel>> succs;
        std::unordered_set<Vertex *> preds;
    };

  public:
    MicroCFG()
    {
        _vertices.push_back(std::make_unique<Vertex>(V_Entry));
        _vertices.push_back(std::make_unique<Vertex>(V_Exit));
    }
    MicroCFG(const MicroCFG &)                     = delete;
    MicroCFG(MicroCFG &&)                          = delete;
    auto operator=(const MicroCFG &) -> MicroCFG & = delete;
    auto operator=(MicroCFG &&) -> MicroCFG      & = delete;

    auto entry() -> Vertex * { return _vertices[0].get(); }
    auto entry() const -> const Vertex * { return _vertices[0].get(); }
    auto exit() -> Vertex * { return _vertices[1].get(); }
    auto exit() const -> const Vertex * { return _vertices[1].get(); }
    auto add_basic_block() -> Vertex *
    {
        _vertices.push_back(std::make_unique<Vertex>(V_BasicBlock));
        return _vertices.back().get();
    }
    auto remove_basic_block(Vertex *v) -> void
    {
        if (v->type == V_Entry || v->type == V_Exit)
            throw RuntimeError("illegal deletion");

        for (auto it = _vertices.begin(); it != _vertices.end(); ++it)
        {
            if (it->get() == v)
            {
                std::vector<Vertex *> vs;
                for (const auto &u : v->succs) vs.push_back(u.first);
                for (const auto &u : vs) unlink(v, u);
                vs.clear();
                for (const auto &u : v->preds) vs.push_back(u);
                for (const auto &u : vs) unlink(u, v);
                _vertices.erase(it);
                break;
            }
        }
    }
    auto link(Vertex *from, Vertex *to, std::underlying_type_t<EdgeLabel> lb)
        -> void
    {
        if (!linked(from, to))
        {
            from->succs.insert(std::make_pair(to, lb));
            to->preds.insert(from);
        }
    }
    auto unlink(Vertex *from, Vertex *to) -> void
    {
        from->succs.erase(to);
        to->preds.erase(from);
    }
    auto linked(Vertex *from, Vertex *to) const -> bool
    {
        return from->succs.contains(to);
    }
    auto edge_label(Vertex *from, Vertex *to)
        -> std::underlying_type_t<EdgeLabel> &
    {
        return from->succs[to];
    }
    auto edge_label(Vertex *from, Vertex *to) const
        -> std::underlying_type_t<EdgeLabel>
    {
        auto it = from->succs.find(to);
        if (it != from->succs.end()) return it->second;
        return {};
    }
    auto succs(const Vertex *v) const { return std::views::keys(v->succs); }
    auto succ_count(const Vertex *v) const { return v->succs.size(); }
    auto preds(const Vertex *v) const { return std::views::all(v->preds); }
    auto pred_count(const Vertex *v) const { return v->preds.size(); }
    auto vertices()
    {
        return std::views::all(_vertices)
               | std::views::transform(
                   [](std::unique_ptr<Vertex> &v) -> Vertex * {
                       return v.get();
                   });
    }
    auto clear() -> void
    {
        _vertices.clear();
        _vertices.push_back(std::make_unique<Vertex>(V_Entry));
        _vertices.push_back(std::make_unique<Vertex>(V_Exit));
    }
    auto basic_block_starts_with(const MicroCode *code) const -> Vertex *
    {
        for (const auto &v : _vertices)
        {
            if (v->micro_codes.size() > 0 && v->micro_codes.front() == code)
            {
                return v.get();
            }
        }
        return nullptr;
    }
    auto basic_block_ends_with(const MicroCode *code) const -> Vertex *
    {
        for (const auto &v : _vertices)
        {
            if (v->micro_codes.size() > 0 && v->micro_codes.back() == code)
            {
                return v.get();
            }
        }
        return nullptr;
    }

    friend auto operator<<(std::ostream &os, const MicroCFG &g)
        -> std::ostream &
    {
        // dump nodes
        for (const auto &v : g._vertices)
        {
            os << std::hex << "node" << reinterpret_cast<std::size_t>(v.get());
            if (v->type == V_Entry)
                os << " [ label=\"Entry\" shape=\"box\" color=\"blue\" "
                      "fontcolor=\"blue\" ];\n";
            else if (v->type == V_Exit)
                os << " [ label=\"Exit\" shape=\"box\" color=\"green\" "
                      "fontcolor=\"green\" ];\n";
            else if (v->type == V_BasicBlock)
            {
                os << " [ label=\"";
                v->micro_codes.front()->instr->dump_raw(os);
                for (const auto &c : v->micro_codes)
                {
                    os << *c << "\\n";
                }
                os << "\", shape=\"box\" ];\n";
            }
        }
        // link nodes
        for (auto &from : g._vertices)
        {
            for (auto &to : g.succs(from.get()))
            {
                os << std::hex << "node"
                   << reinterpret_cast<std::size_t>(from.get()) << " -> "
                   << "node" << reinterpret_cast<std::size_t>(to) << " [";
                std::underlying_type_t<MicroCFG::EdgeLabel> lb =
                    g.edge_label(from.get(), to);
                if ((lb & MicroCFG::E_TypeMask) == MicroCFG::E_Branch)
                    os << "color=\"yellow\"";
                else if ((lb & MicroCFG::E_TypeMask)
                         == MicroCFG::E_IndirectBranch)
                    os << "color=\"orange\"";
                else if ((lb & MicroCFG::E_TypeMask)
                         == MicroCFG::E_CallToReturn)
                    os << "color=\"purple\"";
                if ((lb & MicroCFG::E_CondMask) == MicroCFG::E_CondTrue)
                    os << "label=true";
                else if ((lb & MicroCFG::E_CondMask) == MicroCFG::E_CondFalse)
                    os << "label=false";
                os << "];\n";
            }
        }
        return os;
    }

  private:
    std::vector<std::unique_ptr<Vertex>> _vertices;
};
}  // namespace amber
#endif