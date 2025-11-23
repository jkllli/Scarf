#include "elf_binary_image.h"
#include <fstream>
#include <algorithm>
namespace amber
{
// https://wiki.osdev.org/ELF
static auto parse_elf_header(const std::uint8_t *buf) -> detail::ELFHeader
{
    detail::ELFHeader hdr;
    std::copy(buf, buf + 4, hdr.ei_magic);
    hdr.ei_class      = buf[4];
    hdr.ei_data       = buf[5];
    hdr.ei_version    = buf[6];
    hdr.ei_osabi      = buf[7];
    hdr.ei_abiversion = buf[8];
    hdr.e_type        = *reinterpret_cast<const std::uint16_t *>(buf + 0x10);
    hdr.e_machine     = *reinterpret_cast<const std::uint16_t *>(buf + 0x12);
    hdr.e_version     = *reinterpret_cast<const std::uint32_t *>(buf + 0x14);
    hdr.e_entry       = hdr.ei_class == 1
                            ? *reinterpret_cast<const std::uint32_t *>(buf + 0x18)
                            : *reinterpret_cast<const std::uint64_t *>(buf + 0x18);
    hdr.e_phoff       = hdr.ei_class == 1
                            ? *reinterpret_cast<const std::uint32_t *>(buf + 0x1c)
                            : *reinterpret_cast<const std::uint64_t *>(buf + 0x20);
    hdr.e_shoff       = hdr.ei_class == 1
                            ? *reinterpret_cast<const std::uint32_t *>(buf + 0x20)
                            : *reinterpret_cast<const std::uint64_t *>(buf + 0x28);
    hdr.e_flags       = hdr.ei_class == 1
                            ? *reinterpret_cast<const std::uint32_t *>(buf + 0x24)
                            : *reinterpret_cast<const std::uint32_t *>(buf + 0x30);
    hdr.e_ehsize      = hdr.ei_class == 1
                            ? *reinterpret_cast<const std::uint16_t *>(buf + 0x28)
                            : *reinterpret_cast<const std::uint16_t *>(buf + 0x34);
    hdr.e_phentsize =
        hdr.ei_class == 1
            ? *reinterpret_cast<const std::uint16_t *>(buf + 0x2a)
            : *reinterpret_cast<const std::uint16_t *>(buf + 0x36);
    hdr.e_phnum = hdr.ei_class == 1
                      ? *reinterpret_cast<const std::uint16_t *>(buf + 0x2c)
                      : *reinterpret_cast<const std::uint16_t *>(buf + 0x38);
    hdr.e_shentsize =
        hdr.ei_class == 1
            ? *reinterpret_cast<const std::uint16_t *>(buf + 0x2e)
            : *reinterpret_cast<const std::uint16_t *>(buf + 0x3a);
    hdr.e_shnum    = hdr.ei_class == 1
                         ? *reinterpret_cast<const std::uint16_t *>(buf + 0x30)
                         : *reinterpret_cast<const std::uint16_t *>(buf + 0x3c);
    hdr.e_shstrndx = hdr.ei_class == 1
                         ? *reinterpret_cast<const std::uint16_t *>(buf + 0x32)
                         : *reinterpret_cast<const std::uint16_t *>(buf + 0x3e);

    if (hdr.ei_data == 2) throw RuntimeError("not support big endianness");
    return hdr;
}
static auto parse_program_header(const std::uint8_t *buf,
                                 const detail::ELFHeader &hdr)
    -> std::vector<detail::ELFProgramHeader>
{
    std::vector<detail::ELFProgramHeader> phs;
    std::uint64_t offset = hdr.e_phoff;
    for (std::size_t i = 0; i < hdr.e_phnum; ++i)
    {
        detail::ELFProgramHeader ph;
        ph.p_type = *reinterpret_cast<const std::uint32_t *>(buf + offset);
        ph.p_flags =
            hdr.ei_class == 1
                ? *reinterpret_cast<const std::uint32_t *>(buf + offset + 0x18)
                : *reinterpret_cast<const std::uint32_t *>(buf + offset + 0x4);
        ph.p_offset =
            hdr.ei_class == 1
                ? *reinterpret_cast<const std::uint32_t *>(buf + offset + 0x4)
                : *reinterpret_cast<const std::uint64_t *>(buf + offset + 0x8);
        ph.p_vaddr =
            hdr.ei_class == 1
                ? *reinterpret_cast<const std::uint32_t *>(buf + offset + 0x8)
                : *reinterpret_cast<const std::uint64_t *>(buf + offset + 0x10);
        ph.p_paddr =
            hdr.ei_class == 1
                ? *reinterpret_cast<const std::uint32_t *>(buf + offset + 0xc)
                : *reinterpret_cast<const std::uint64_t *>(buf + offset + 0x18);
        ph.p_filesz =
            hdr.ei_class == 1
                ? *reinterpret_cast<const std::uint32_t *>(buf + offset + 0x10)
                : *reinterpret_cast<const std::uint64_t *>(buf + offset + 0x20);
        ph.p_memsz =
            hdr.ei_class == 1
                ? *reinterpret_cast<const std::uint32_t *>(buf + offset + 0x14)
                : *reinterpret_cast<const std::uint64_t *>(buf + offset + 0x28);
        ph.p_align =
            hdr.ei_class == 1
                ? *reinterpret_cast<const std::uint32_t *>(buf + offset + 0x1c)
                : *reinterpret_cast<const std::uint64_t *>(buf + offset + 0x30);
        offset += hdr.e_phentsize;
        phs.push_back(ph);
    }
    std::sort(phs.begin(),
              phs.end(),
              [](const detail::ELFProgramHeader &l,
                 const detail::ELFProgramHeader &r) -> bool {
                  return l.p_vaddr < r.p_vaddr;
              });
    return phs;
}
static auto parse_section_header(const std::uint8_t *buf,
                                 const detail::ELFHeader &hdr)
    -> std::unordered_map<std::string, detail::ELFSectionHeader>
{
    std::vector<detail::ELFSectionHeader> shs;
    std::unordered_map<std::string, detail::ELFSectionHeader> sh_map;
    std::uint64_t offset = hdr.e_shoff;
    for (std::size_t i = 0; i < hdr.e_shnum; ++i)
    {
        detail::ELFSectionHeader sh;
        sh.sh_name = *reinterpret_cast<const std::uint32_t *>(buf + offset);
        sh.sh_type =
            *reinterpret_cast<const std::uint32_t *>(buf + offset + 0x4);
        sh.sh_flags =
            hdr.ei_class == 1
                ? *reinterpret_cast<const std::uint32_t *>(buf + offset + 0x8)
                : *reinterpret_cast<const std::uint64_t *>(buf + offset + 0x8);
        sh.sh_addr =
            hdr.ei_class == 1
                ? *reinterpret_cast<const std::uint32_t *>(buf + offset + 0xc)
                : *reinterpret_cast<const std::uint64_t *>(buf + offset + 0x10);
        sh.sh_offset =
            hdr.ei_class == 1
                ? *reinterpret_cast<const std::uint32_t *>(buf + offset + 0x10)
                : *reinterpret_cast<const std::uint64_t *>(buf + offset + 0x18);
        sh.sh_size =
            hdr.ei_class == 1
                ? *reinterpret_cast<const std::uint32_t *>(buf + offset + 0x14)
                : *reinterpret_cast<const std::uint64_t *>(buf + offset + 0x20);
        sh.sh_link =
            hdr.ei_class == 1
                ? *reinterpret_cast<const std::uint32_t *>(buf + offset + 0x18)
                : *reinterpret_cast<const std::uint32_t *>(buf + offset + 0x28);
        sh.sh_info =
            hdr.ei_class == 1
                ? *reinterpret_cast<const std::uint32_t *>(buf + offset + 0x1c)
                : *reinterpret_cast<const std::uint32_t *>(buf + offset + 0x2c);
        sh.sh_addralign =
            hdr.ei_class == 1
                ? *reinterpret_cast<const std::uint32_t *>(buf + offset + 0x20)
                : *reinterpret_cast<const std::uint64_t *>(buf + offset + 0x30);
        sh.sh_entsize =
            hdr.ei_class == 1
                ? *reinterpret_cast<const std::uint32_t *>(buf + offset + 0x24)
                : *reinterpret_cast<const std::uint64_t *>(buf + offset + 0x38);
        offset += hdr.e_shentsize;
        shs.push_back(sh);
    }
    const detail::ELFSectionHeader &name_sec = shs[hdr.e_shstrndx];
    for (const auto &sh : shs)
    {
        std::string name(reinterpret_cast<const char *>(buf + name_sec.sh_offset
                                                        + sh.sh_name));
        sh_map[name] = sh;
    }
    return sh_map;
}
auto ELFBinaryImage::solve_toplevel_functions() -> void
{
    _toplevel_functions.insert(_header.e_entry);
    if (_sections.contains(".init_array"))
    {
        const detail::ELFSectionHeader &init_array = _sections[".init_array"];
        for (std::size_t i = 0; i < init_array.sh_size;
             i += init_array.sh_entsize)
        {
            std::uint64_t entry =
                _header.ei_class == 1
                    ? *reinterpret_cast<const std::uint32_t *>(
                        _bytes.data() + init_array.sh_offset + i)
                    : *reinterpret_cast<const std::uint64_t *>(
                        _bytes.data() + init_array.sh_offset + i);
            _toplevel_functions.insert(entry);
        }
    }
    if (_sections.contains(".fini_array"))
    {
        const detail::ELFSectionHeader &fini_array = _sections[".fini_array"];
        for (std::size_t i = 0; i < fini_array.sh_size;
             i += fini_array.sh_entsize)
        {
            std::uint64_t entry =
                _header.ei_class == 1
                    ? *reinterpret_cast<const std::uint32_t *>(
                        _bytes.data() + fini_array.sh_offset + i)
                    : *reinterpret_cast<const std::uint64_t *>(
                        _bytes.data() + fini_array.sh_offset + i);
            _toplevel_functions.insert(entry);
        }
    }
}
auto ELFBinaryImage::solve_dynamic_functions() -> void
{
    if (arch == Architecture::ARM)
    {
        if (!_sections.contains(".plt") || !_sections.contains(".rel.plt")
            || !_sections.contains(".dynsym") || !_sections.contains(".dynstr"))
            return;
        const detail::ELFSectionHeader &plt     = _sections[".plt"];
        const detail::ELFSectionHeader &rel_plt = _sections[".rel.plt"];
        const detail::ELFSectionHeader &dynsym = _sections[".dynsym"];
        const detail::ELFSectionHeader &dynstr  = _sections[".dynstr"];
        std::size_t plt_stub_count = rel_plt.sh_size / rel_plt.sh_entsize;
        constexpr std::size_t plt_stub_size = 0xc;
        std::uint64_t plt_stub_addr =
            plt.sh_addr + plt.sh_size - plt_stub_count * plt_stub_size;
        std::uint64_t rel_plt_stub_addr = rel_plt.sh_offset;
        for (std::size_t i = 0; i < plt_stub_count; ++i)
        {
            std::uint64_t r_info =
                _header.ei_class == 1
                    ? *reinterpret_cast<const std::uint32_t *>(
                        _bytes.data() + rel_plt_stub_addr
                                                               + 0x4)
                    : *reinterpret_cast<const std::uint64_t *>(
                        _bytes.data() + rel_plt_stub_addr + 0x8);
            std::uint64_t sym_idx =
                _header.ei_class == 1
                    ? r_info >> 8
                    : r_info >> 32;
            std::uint64_t name_offset =
                *reinterpret_cast<const std::uint32_t *>(
                    _bytes.data() + dynsym.sh_offset + sym_idx * dynsym.sh_entsize);
            _dynamic_functions[plt_stub_addr] =
                std::string(reinterpret_cast<const char *>(
                    _bytes.data() +dynstr.sh_offset + name_offset));
            plt_stub_addr += plt_stub_size;
            rel_plt_stub_addr += rel_plt.sh_entsize;
        }
    }
}
ELFBinaryImage::ELFBinaryImage(const std::string &path) : BinaryImage(path)
{
    std::ifstream file(path, std::ios::binary);
    if (file.is_open())
    {
        file.seekg(0, std::ios::end);
        auto size = file.tellg();
        file.seekg(0, std::ios::beg);
        _bytes.resize(size);
        file.read(reinterpret_cast<char *>(_bytes.data()), size);
        file.close();
        _header   = parse_elf_header(_bytes.data());
        _segments = parse_program_header(_bytes.data(), _header);
        _sections = parse_section_header(_bytes.data(), _header);
        //
        switch (_header.e_machine)
        {
        case 0x28:
            const_cast<Architecture &>(this->arch) = Architecture::ARM;
            break;
        }
        switch (_header.ei_data)
        {
        case 0x1:
            const_cast<Endianness &>(this->endian) = Endianness::Little;
            break;
        case 0x2:
            const_cast<Endianness &>(this->endian) = Endianness::Big;
            break;
        }
        const_cast<std::size_t &>(this->address_size) =
            get_address_size_by_arch(this->arch);
        solve_toplevel_functions();
        solve_dynamic_functions();
    }
}

auto ELFBinaryImage::get_byte_at(std::uint64_t addr) const -> std::uint8_t
{
    auto p = access_vaddr(addr, 1);
    if (p.second == 0)
        return *(reinterpret_cast<const std::uint8_t *>(p.first));
    else
        return 0;
}
auto ELFBinaryImage::get_word_at(std::uint64_t addr) const -> std::uint16_t
{
    auto p = access_vaddr(addr, 2);
    if (p.second == 0)
        return *(reinterpret_cast<const std::uint16_t *>(p.first));
    else
        return *(
            reinterpret_cast<std::uint16_t *>(get_bytes_at(addr, 2).data()));
}
auto ELFBinaryImage::get_dword_at(std::uint64_t addr) const -> std::uint32_t
{
    auto p = access_vaddr(addr, 4);
    if (p.second == 0)
        return *(reinterpret_cast<const std::uint32_t *>(p.first));
    else
        return *(
            reinterpret_cast<std::uint32_t *>(get_bytes_at(addr, 4).data()));
}
auto ELFBinaryImage::get_qword_at(std::uint64_t addr) const -> std::uint64_t
{
    auto p = access_vaddr(addr, 8);
    if (p.second == 0)
        return *(reinterpret_cast<const std::uint64_t *>(p.first));
    else
        return *(
            reinterpret_cast<std::uint64_t *>(get_bytes_at(addr, 8).data()));
}
auto ELFBinaryImage::get_address_at(std::uint64_t addr) const -> std::uint64_t
{
    switch (address_size)
    {
    case 4: return static_cast<std::uint64_t>(get_dword_at(addr));
    case 8: return static_cast<std::uint64_t>(get_qword_at(addr));
    default: throw RuntimeError("not implemented yet");
    }
}
auto ELFBinaryImage::get_bytes_at(std::uint64_t addr, std::size_t sz) const
    -> std::vector<std::uint8_t>
{
    std::vector<std::uint8_t> res(sz, 0);
    auto p = access_vaddr(addr, sz);
    std::copy(p.first, p.first + sz - p.second, res.begin());
    return res;
}

auto ELFBinaryImage::executable(std::uint64_t addr, std::size_t sz) const
    -> bool
{
    for (const auto &seg : _segments)
    {
        if ((seg.p_flags & 0x1) == 0) continue;
        if (seg.p_vaddr <= addr && seg.p_vaddr + seg.p_memsz >= addr + sz
            && seg.p_type == 0x1)
        {
            for (const auto &sec : _sections)
            {
                if (!(seg.p_offset <= sec.second.sh_offset
                      && seg.p_offset + seg.p_filesz
                             >= sec.second.sh_offset + sec.second.sh_size))
                    continue;
                if (sec.second.sh_addr <= addr
                    && sec.second.sh_addr + sec.second.sh_size >= addr + sz)
                {
                    return (sec.second.sh_flags & 0x4) != 0 ? true : false;
                }
            }
        }
    }
    return false;
}
auto ELFBinaryImage::readable(std::uint64_t addr, std::size_t sz) const -> bool
{
    for (const auto &seg : _segments)
    {
        if (seg.p_vaddr <= addr && seg.p_vaddr + seg.p_memsz >= addr + sz
            && seg.p_type == 0x1)
        {
            return (seg.p_flags & 0x4) == 1 ? true : false;
        }
    }
    throw RuntimeError("bad access");
}
auto ELFBinaryImage::writable(std::uint64_t addr, std::size_t sz) const -> bool
{
    for (const auto &seg : _segments)
    {
        if (seg.p_vaddr <= addr && seg.p_vaddr + seg.p_memsz >= addr + sz
            && seg.p_type == 0x1)
        {
            return (seg.p_flags & 0x2) == 1 ? true : false;
        }
    }
    throw RuntimeError("bad access");
}

auto ELFBinaryImage::dump_meta_info(std::ostream &os) const -> std::ostream &
{
    BinaryImage::dump_meta_info(os);
    os << "Size: " << std::dec << size() << "B\n";
    return os;
}
}  // namespace amber