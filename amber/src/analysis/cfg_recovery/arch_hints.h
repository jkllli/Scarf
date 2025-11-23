#ifndef AMBER_ANALYSIS_CFG_RECOVERY_ARCH_HINTS_H
#define AMBER_ANALYSIS_CFG_RECOVERY_ARCH_HINTS_H

#include "../../representation/program.h"
#include <unordered_set>
#include <queue>
#include <vector>
#include <optional>

namespace amber::cfg_recovery
{
class ArchitectureHints
{
    static const std::unordered_set<std::string> arm_func_writable_regs;

    static std::unordered_map<Architecture, ArchitectureHints> _arch_hints;

  public:
    static auto init(Architecture arch,
                     const std::vector<AbstractLocation *> regs) -> void
    {
        ArchitectureHints hints;
        if (arch == Architecture::ARM)
        {
            for (const auto &reg : regs)
            {
                if (reg->mnemonic == "sp") hints.sp = reg;
                if (reg->mnemonic == "lr") hints.lr = reg;
                if (arm_func_writable_regs.contains(reg->mnemonic))
                    hints.func_writable_regs.insert(reg);
            }
        }
        _arch_hints[arch] = hints;
    }
    static auto get(Architecture arch) -> const ArchitectureHints &
    {
        return _arch_hints.at(arch);
    }

    AbstractLocation *sp = nullptr;
    AbstractLocation *lr = nullptr;
    std::unordered_set<const AbstractLocation *> func_writable_regs;
};
}  // namespace amber::cfg_recovery
#endif