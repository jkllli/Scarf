#ifndef AMBER_ANALYSIS_INSTRUCTION_H
#define AMBER_ANALYSIS_INSTRUCTION_H

#include <vector>
#include <string>
#include <ranges>
#include "micro_code.h"

namespace amber
{
class Function;
class Instruction
{
  public:
    Instruction(Function *f,
                std::uint64_t a,
                std::uint64_t f_a,
                const std::string &t)
        : func(f), address(a), fallthrough_address(f_a), raw_text(t)
    {}
    Instruction(const Instruction &other)
        : func(other.func),
          address(other.address),
          fallthrough_address(other.fallthrough_address),
          raw_text(other.raw_text)
    {
        for (const auto &c : other._micro_codes)
        {
            _micro_codes.emplace_back(std::make_unique<MicroCode>(*c));
            const_cast<Instruction *&>(_micro_codes.back()->instr) = this;
        }
    }
    template <typename... _Args>
    auto add_micro_code(_Args &&...args) -> void
    {
        _micro_codes.emplace_back(std::make_unique<MicroCode>(this, std::forward<_Args>(args)...));
    }
    auto clear_micro_codes() -> void { _micro_codes.clear(); }
    auto micro_code(std::size_t i) { return _micro_codes[i].get(); }
    auto micro_code_size() { return _micro_codes.size(); }
    auto micro_codes()
    {
        return std::views::all(_micro_codes)
               | std::views::transform(
                   [](std::unique_ptr<MicroCode> &v) -> MicroCode * {
                       return v.get();
                   });
    }
    auto dump_raw(std::ostream &os) const -> std::ostream &
    {
        os << "0x" << std::hex << address << ": " << raw_text << "\\n";
        return os;
    }

    friend auto operator<<(std::ostream &os, const Instruction &i)
        -> std::ostream &
    {
        os << "0x" << std::hex << i.address << ": " << i.raw_text << "\\n";
        for (const auto &code : i._micro_codes) os << *code << "\\n";
        return os;
    }

    Function *const func;
    const std::uint64_t address;
    const std::uint64_t fallthrough_address;
    const std::string raw_text;

  private:
    std::vector<std::unique_ptr<MicroCode>> _micro_codes;
};
}  // namespace amber
#endif