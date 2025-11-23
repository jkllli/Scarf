#ifndef AMBER_ANALYSIS_CFG_RECOVERY_LIB_HINTS_H
#define AMBER_ANALYSIS_CFG_RECOVERY_LIB_HINTS_H

#include "../../representation/program.h"
#include <unordered_set>
#include <unordered_map>
#include <vector>

namespace amber::cfg_recovery
{
// actually, this should also need OS/ABI version info, however, since we only support the standard Linux binary currently, we assume OS/ABI is System V/0
class LibraryHints
{
    static std::unordered_map<
        Architecture,
        std::unordered_map<std::string, AbstractLocation *>>
        _arch_registers;

  public:
    static auto init(Architecture arch,
                          const std::vector<AbstractLocation *> regs) -> void
    {
        std::unordered_map<std::string, AbstractLocation *> reg_map;
        for (const auto &r : regs) reg_map[r->mnemonic] = r;
        _arch_registers[arch] = reg_map;
    }
    static auto set(Architecture arch, const std::string &name, Function *func)
        -> void;
    static auto callbacks(Architecture arch, const std::string &name)
        -> std::unordered_set<const AbstractLocation*>;
};
}  // namespace amber::cfg_recovery
#endif