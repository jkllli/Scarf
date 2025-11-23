#ifndef AMBER_ANALYSIS_DISASSEMBLER_H
#define AMBER_ANALYSIS_DISASSEMBLER_H

#include "../representation/instruction.h"
#include "../binary_image/binary_image.h"
#include <optional>
#include <memory>
#include <ranges>
#include <map>
#include <string>
#include <vector>
#include <tuple>
#include "../error_handling.h"

namespace amber
{
class Disassembler
{
  public:
    virtual ~Disassembler() = default;

    auto disassemble_at(const BinaryImage &img,
                        AbstractLocationPool &pool,
                        std::uint64_t addr) -> std::unique_ptr<Instruction>
    {
        std::uint64_t phy_addr = physical_address(img, addr);
        if (!img.executable(phy_addr, 1))
            return nullptr;  // illegal instruction

        return disassemble(img, pool, addr);
    }

    virtual auto physical_address(const BinaryImage &img, std::uint64_t addr)
        -> std::uint64_t = 0;
    virtual auto registers(const BinaryImage &img, AbstractLocationPool &pool)
        -> std::vector<AbstractLocation *> = 0;

  protected:
    virtual auto disassemble(const BinaryImage &img,
                             AbstractLocationPool &pool,
                             std::uint64_t addr)
        -> std::unique_ptr<Instruction> = 0;
};
}  // namespace amber
#endif