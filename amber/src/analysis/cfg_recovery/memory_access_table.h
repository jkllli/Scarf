#ifndef AMBER_ANALYSIS_CFG_RECOVERY_MEMORY_ACCESS_TABLE_H
#define AMBER_ANALYSIS_CFG_RECOVERY_MEMORY_ACCESS_TABLE_H

#include "../../representation/ir.h"
#include "../../representation/abstract_location.h"
#include <unordered_map>
#include <vector>
#include <ranges>

namespace amber::cfg_recovery
{
class MemoryAccessTable
{
  public:
    auto query(const IRCode *c) const -> const std::vector<AbstractLocation *> &
    {
        static std::vector<AbstractLocation *> empty;
        auto it = _table.find(c);
        if (it == _table.end())
            return empty;
        else
            return it->second;
    }
    auto update(const IRCode *c, const std::vector<AbstractLocation *> &v)
        -> void
    {
        _table[c] = v;
    }
    auto all() const { return std::views::all(_table); }

  private:
    std::unordered_map<const IRCode *, std::vector<AbstractLocation *>> _table;
};
}  // namespace amber::cfg_recovery
#endif