#include "arch_hints.h"

namespace amber::cfg_recovery
{
std::unordered_map<Architecture, ArchitectureHints>
    ArchitectureHints::_arch_hints;
const std::unordered_set<std::string>
    ArchitectureHints::arm_func_writable_regs = { "r0",  "r1", "r2",  "r3",
                                                  "r4",  "r5", "r6",  "r7",
                                                  "r8",  "r9", "r10", "r11",
                                                  "r12", "sp", "lr" };
}