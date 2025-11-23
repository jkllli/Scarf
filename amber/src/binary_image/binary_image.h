#ifndef AMBER_ANALYSIS_BINARY_IMAGE_H
#define AMBER_ANALYSIS_BINARY_IMAGE_H

#include <string>
#include <vector>
#include <cstdint>
#include <cstddef>

namespace amber
{
enum class Architecture
{
    Unknown,
    ARM,
    AARCH64,
    X86,
    X8664,
    MIPS32,
    MIPS64,
    RISCV32,
    RISCV64,
};

enum class Endianness
{
    Unknown,
    Big,
    Little,
};

enum class OperatingSystem
{
    Unknown,
    Linux,
};

enum class Compiler
{
    Unknown,
    GCC,
    Clang,
};

enum class Language
{
    Unknown,
    C,
    CPP,
};

class BinaryImage
{
  public:
    static auto get_address_size_by_arch(Architecture a) -> std::size_t
    {
        switch (a)
        {
        case Architecture::ARM:
        case Architecture::X86:
        case Architecture::MIPS32:
        case Architecture::RISCV32: return 4;
        case Architecture::AARCH64:
        case Architecture::X8664:
        case Architecture::MIPS64:
        case Architecture::RISCV64: return 8;
        default: return 0;
        }
    }

  public:
    BinaryImage(const std::string &p) : path(p) {}
    virtual ~BinaryImage() = default;
    //
    virtual auto get_byte_at(std::uint64_t addr) const-> std::uint8_t     = 0;
    virtual auto get_word_at(std::uint64_t addr) const -> std::uint16_t    = 0;
    virtual auto get_dword_at(std::uint64_t addr) const -> std::uint32_t   = 0;
    virtual auto get_qword_at(std::uint64_t addr) const -> std::uint64_t   = 0;
    virtual auto get_address_at(std::uint64_t addr) const -> std::uint64_t = 0;
    virtual auto get_bytes_at(std::uint64_t addr, std::size_t sz) const
        -> std::vector<std::uint8_t> = 0;
    //
    virtual auto executable(std::uint64_t addr, std::size_t sz) const -> bool = 0;
    virtual auto readable(std::uint64_t addr, std::size_t sz) const -> bool = 0;
    virtual auto writable(std::uint64_t addr, std::size_t sz) const -> bool = 0;
    //
    virtual auto dump_meta_info(std::ostream &os) const -> std::ostream &;

  public:
    // meta info
    const Architecture arch  = Architecture::Unknown;
    const Endianness endian  = Endianness::Unknown;
    const OperatingSystem os = OperatingSystem::Unknown;
    const Compiler compiler  = Compiler::Unknown;
    const Language lang      = Language::Unknown;
    const std::string path;
    // calculated from meta info
    const std::size_t address_size = 0;
};
}  // namespace amber
#endif