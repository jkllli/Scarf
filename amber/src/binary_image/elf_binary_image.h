#ifndef AMBER_ANALYSIS_ELF_BINARY_IMAGE_H
#define AMBER_ANALYSIS_ELF_BINARY_IMAGE_H

#include "binary_image.h"
#include <unordered_map>
#include <unordered_set>
#include <ranges>
#include "../error_handling.h"

namespace amber
{
namespace detail
{
struct ELFHeader
{
    std::uint8_t ei_magic[4];
    std::uint8_t ei_class;
    std::uint8_t ei_data;
    std::uint8_t ei_version;
    std::uint8_t ei_osabi;
    std::uint8_t ei_abiversion;
    std::uint8_t ei_pad[7];
    std::uint16_t e_type;
    std::uint16_t e_machine;
    std::uint32_t e_version;
    std::uint64_t e_entry;
    std::uint64_t e_phoff;
    std::uint64_t e_shoff;
    std::uint32_t e_flags;
    std::uint16_t e_ehsize;
    std::uint16_t e_phentsize;
    std::uint16_t e_phnum;
    std::uint16_t e_shentsize;
    std::uint16_t e_shnum;
    std::uint16_t e_shstrndx;
};
struct ELFProgramHeader
{
    std::uint32_t p_type;
    std::uint32_t p_flags;
    std::uint64_t p_offset;
    std::uint64_t p_vaddr;
    std::uint64_t p_paddr;
    std::uint64_t p_filesz;
    std::uint64_t p_memsz;
    std::uint64_t p_align;
};
struct ELFSectionHeader
{
    std::uint32_t sh_name;
    std::uint32_t sh_type;
    std::uint64_t sh_flags;
    std::uint64_t sh_addr;
    std::uint64_t sh_offset;
    std::uint64_t sh_size;
    std::uint32_t sh_link;
    std::uint32_t sh_info;
    std::uint64_t sh_addralign;
    std::uint64_t sh_entsize;
};
}  // namespace detail
class ELFBinaryImage : public BinaryImage
{
    auto solve_toplevel_functions() -> void;
    auto solve_dynamic_functions() -> void;

  public:
    ELFBinaryImage(const std::string &path);
    virtual ~ELFBinaryImage() = default;
    //
    virtual auto get_byte_at(std::uint64_t addr) const -> std::uint8_t;
    virtual auto get_word_at(std::uint64_t addr) const -> std::uint16_t;
    virtual auto get_dword_at(std::uint64_t addr) const -> std::uint32_t;
    virtual auto get_qword_at(std::uint64_t addr) const -> std::uint64_t;
    virtual auto get_address_at(std::uint64_t addr) const -> std::uint64_t;
    virtual auto get_bytes_at(std::uint64_t addr, std::size_t sz) const
        -> std::vector<std::uint8_t>;
    //
    virtual auto executable(std::uint64_t addr, std::size_t sz) const -> bool;
    virtual auto readable(std::uint64_t addr, std::size_t sz) const -> bool;
    virtual auto writable(std::uint64_t addr, std::size_t sz) const -> bool;
    //
    virtual auto dump_meta_info(std::ostream &os) const -> std::ostream &;
    //
    auto size() const -> std::size_t { return _bytes.size(); }
    auto bytes() const { return _bytes.data(); }
    //
    auto toplevel_functions() { return std::views::all(_toplevel_functions); }
    auto dynamic_functions() { return std::views::all(_dynamic_functions); }

  private:
    auto access_vaddr(std::uint64_t addr, std::size_t sz) const
        -> std::pair<const std::uint8_t *, std::size_t>
    {
        for (const auto &seg : _segments)
        {
            if (seg.p_vaddr <= addr && seg.p_vaddr + seg.p_memsz >= addr + sz
                && seg.p_type == 0x1)
            {
                std::uint64_t offset = seg.p_offset + addr - seg.p_vaddr;
                if (offset >= seg.p_offset + seg.p_filesz)
                    return std::make_pair(nullptr, sz);
                else if (offset + sz <= seg.p_offset + seg.p_filesz)
                    return std::make_pair(_bytes.data() + offset, 0);
                else
                    return std::make_pair(_bytes.data() + offset,
                                          offset + sz - seg.p_offset
                                              - seg.p_filesz);
            }
        }
        throw RuntimeError("bad access");
    }

  private:
    detail::ELFHeader _header;
    std::vector<std::uint8_t> _bytes;
    std::vector<detail::ELFProgramHeader> _segments;
    std::unordered_map<std::string, detail::ELFSectionHeader> _sections;
    std::unordered_set<std::uint64_t> _toplevel_functions;
    std::unordered_map<std::uint64_t, std::string> _dynamic_functions;
};
}  // namespace amber
#endif