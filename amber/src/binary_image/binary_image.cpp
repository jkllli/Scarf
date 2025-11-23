#include "binary_image.h"
#include <unordered_map>
#include <string_view>
#include <iostream>
namespace amber
{
static std::unordered_map<Architecture, std::string_view> arch2str = {
    { Architecture::Unknown, "unknown" }, { Architecture::ARM, "arm" },
    { Architecture::AARCH64, "aarch64" }, { Architecture::X86, "x86" },
    { Architecture::X8664, "x86-64" },    { Architecture::MIPS32, "mips32" },
    { Architecture::MIPS64, "mips64" },   { Architecture::RISCV32, "riscv32" },
    { Architecture::RISCV64, "riscv64" },
};
static std::unordered_map<Endianness, std::string_view> endian2str = {
    { Endianness::Unknown, "unknown" },
    { Endianness::Big, "be" },
    { Endianness::Little, "le" }
};
static std::unordered_map<OperatingSystem, std::string_view> os2str = {
    { OperatingSystem::Unknown, "unknown" },
    { OperatingSystem::Linux, "linux" },
};
static std::unordered_map<Compiler, std::string_view> compiler2str = {
    { Compiler::Unknown, "unknown" },
    { Compiler::GCC, "gcc" },
    { Compiler::Clang, "clang" },
};
static std::unordered_map<Language, std::string_view> lang2str = {
    { Language::Unknown, "unknown" },
    { Language::C, "c" },
    { Language::CPP, "c++" },
};
auto BinaryImage::dump_meta_info(std::ostream &os) const -> std::ostream &
{
    os << "Path: " << path << '\n';
    os << "Architecture: " << arch2str[arch] << '\n';
    os << "Endianness: " << endian2str[endian] << '\n';
    os << "OperatingSystem: " << os2str[this->os] << '\n';
    os << "Compiler: " << compiler2str[compiler] << '\n';
    os << "Language: " << lang2str[lang] << '\n';
    os << "Address Size: " << std::dec << address_size << "Bs\n";
    return os;
}
}  // namespace amber