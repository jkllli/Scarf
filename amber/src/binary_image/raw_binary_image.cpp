#include "raw_binary_image.h"
#include <fstream>
namespace amber
{
RawBinaryImage::RawBinaryImage(const std::string &path,
                               std::uint64_t vma_offset,
                               const Architecture &arch,
                               const Endianness &endian,
                               const OperatingSystem &os,
                               const Compiler &compiler,
                               const Language &lang)
    : BinaryImage(path), vma_offset(vma_offset)
{
    const_cast<Architecture &>(this->arch)  = arch;
    const_cast<Endianness &>(this->endian)  = endian;
    const_cast<OperatingSystem &>(this->os) = os;
    const_cast<Compiler &>(this->compiler)  = compiler;
    const_cast<Language &>(this->lang)      = lang;
    const_cast<std::size_t &>(this->address_size) =
        get_address_size_by_arch(this->arch);
    std::ifstream file(path, std::ios::binary);
    if (file.is_open())
    {
        file.seekg(0, std::ios::end);
        auto size = file.tellg();
        file.seekg(0, std::ios::beg);
        _bytes.resize(size);
        file.read(reinterpret_cast<char *>(_bytes.data()), size);
        file.close();
    }
}

auto RawBinaryImage::get_byte_at(std::uint64_t addr) const -> std::uint8_t
{
    adjust_vma(addr);
    if (addr > _bytes.size() - 1) throw RuntimeError("illegal address");
    return *(reinterpret_cast<const std::uint8_t *>(_bytes.data() + addr));
}
auto RawBinaryImage::get_word_at(std::uint64_t addr) const -> std::uint16_t
{
    adjust_vma(addr);
    if (addr > _bytes.size() - 2) throw RuntimeError("illegal address");
    return *(reinterpret_cast<const std::uint16_t *>(_bytes.data() + addr));
}
auto RawBinaryImage::get_dword_at(std::uint64_t addr) const -> std::uint32_t
{
    adjust_vma(addr);
    if (addr > _bytes.size() - 4) throw RuntimeError("illegal address");
    return *(reinterpret_cast<const std::uint32_t *>(_bytes.data() + addr));
}
auto RawBinaryImage::get_qword_at(std::uint64_t addr) const -> std::uint64_t
{
    adjust_vma(addr);
    if (addr > _bytes.size() - 8) throw RuntimeError("illegal address");
    return *(reinterpret_cast<const std::uint64_t *>(_bytes.data() + addr));
}
auto RawBinaryImage::get_address_at(std::uint64_t addr) const -> std::uint64_t
{
    switch (address_size)
    {
    case 4: return static_cast<std::uint64_t>(get_dword_at(addr));
    case 8: return static_cast<std::uint64_t>(get_qword_at(addr));
    default: throw RuntimeError("not implemented yet");
    }
}
auto RawBinaryImage::get_bytes_at(std::uint64_t addr, std::size_t sz) const
    -> std::vector<std::uint8_t>
{
    adjust_vma(addr);
    if (addr > _bytes.size() - sz) throw RuntimeError("illegal address");
    std::vector<std::uint8_t> res(sz);
    std::copy(_bytes.begin() + addr, _bytes.begin() + addr + sz, res.begin());
    return res;
}

auto RawBinaryImage::executable(std::uint64_t addr, std::size_t sz) const
    -> bool
{
    adjust_vma(addr);
    if (addr + sz >= _bytes.size()) throw RuntimeError("illegal address");
    return true;
}
auto RawBinaryImage::readable(std::uint64_t addr, std::size_t sz) const -> bool
{
    adjust_vma(addr);
    if (addr + sz >= _bytes.size()) throw RuntimeError("illegal address");
    return true;
}
auto RawBinaryImage::writable(std::uint64_t addr, std::size_t sz) const -> bool
{
    adjust_vma(addr);
    if (addr + sz >= _bytes.size()) throw RuntimeError("illegal address");
    return true;
}

auto RawBinaryImage::dump_meta_info(std::ostream &os) const-> std::ostream &
{
    BinaryImage::dump_meta_info(os);
    os << "Size: " << std::dec << size() << "B\n";
    return os;
}
}  // namespace amber