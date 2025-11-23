#ifndef AMBER_ANALYSIS_FUNCTION_H
#define AMBER_ANALYSIS_FUNCTION_H

#include "cfg.h"
#include "micro_cfg.h"
#include <unordered_set>
#include <ranges>
#include <memory>
#include "instruction.h"
#include <map>
#include <algorithm>

namespace amber
{
class Namespace;
class Function
{
  public:
    Function(Namespace *space, std::uint64_t entry_point)
        : space(space), entry_point(entry_point)
    {
        std::ostringstream oss;
        oss << "FUNC_0x" << std::hex << entry_point;
        const_cast<std::string &>(name) = oss.str();
    }

    auto add_instruction(std::unique_ptr<Instruction> &&i) -> void
    {
        const_cast<Function *&>(i->func) = this;
        _instrs.insert(std::make_pair(i->address, std::move(i)));
    }
    auto remove_instruction(std::uint64_t addr) -> void { _instrs.erase(addr); }
    auto contains_instruction(std::uint64_t addr) const -> bool
    {
        return _instrs.contains(addr);
    }
    auto instruction(std::uint64_t addr) -> Instruction *
    {
        auto it = _instrs.find(addr);
        if (it == _instrs.end()) return nullptr;
        return it->second.get();
    }
    auto instruction(std::uint64_t addr) const -> const Instruction *
    {
        auto it = _instrs.find(addr);
        if (it == _instrs.end()) return nullptr;
        return it->second.get();
    }
    auto instructions() const { return std::views::values(_instrs); }
    auto instruction_count() const { return _instrs.size(); }

    auto dump_micro_cfg(std::ostream &os) const -> std::ostream &
    {
        os << "digraph { subgraph cluster{\n";
        os << "\tlabel=\"PROC_0x" << std::hex << entry_point << "\";\n";
        os << micro_cfg << "}}\n";
        return os;
    }

    auto dump_cfg(std::ostream &os) const -> std::ostream &
    {
        os << "digraph { subgraph cluster{\n";
        os << "\tlabel=\"FUNC_0x" << std::hex << entry_point << "\";\n";
        os << *cfg_partition << "}}\n";
        return os;
    }

    auto dump_summary(std::ostream &os) const -> std::ostream &
    {
        os << name << ":\n";
        os << std::hex << "\tentry point: 0x" << entry_point << "\n";
        os << std::dec << "\tinstruction count: " << instruction_count()
           << "\n";
        os << "\tnot_return: " << (not_return ? "true" : "false") << "\n";
        os << "\tparameters:";
        std::vector<const AbstractLocation *> tmp;
        for (const auto &v : parameters) tmp.push_back(v);
        std::sort(
            tmp.begin(),
            tmp.end(),
            [](const AbstractLocation *l, const AbstractLocation *r) -> bool {
                return l->identifier() < r->identifier();
            });
        for (const auto &v : tmp) os << " " << v->identifier();
        os << '\n';
        os << "\treturn_values:";
        tmp.clear();
        for (const auto &v : return_values) tmp.push_back(v);
        std::sort(
            tmp.begin(),
            tmp.end(),
            [](const AbstractLocation *l, const AbstractLocation *r) -> bool {
                return l->identifier() < r->identifier();
            });
        for (const auto &v : tmp) os << " " << v->identifier();
        os << '\n';
        return os;
    }

  public:
    Namespace *const space;
    const std::uint64_t entry_point;
    const std::string name;
    MicroCFG micro_cfg;
    CFG::Partition *cfg_partition;
    const std::int64_t sp_offset = 0;
    const bool not_return        = true;
    const bool can_inline        = false;
    const bool intrinsic         = false;
    const std::unordered_set<const AbstractLocation *> parameters;
    const std::unordered_set<const AbstractLocation *> return_values;
    AbstractLocationPool aloc_pool;

  private:
    std::map<std::uint64_t, std::unique_ptr<Instruction>> _instrs;
};
}  // namespace amber
#endif