#ifndef AMBER_ANALYSIS_RAW_BINARY_IMAGE_H
#define AMBER_ANALYSIS_RAW_BINARY_IMAGE_H

#include "binary_image.h"
#include "../error_handling.h"

namespace amber
{
class RawBinaryImage : public BinaryImage
{
  public:
    RawBinaryImage(const std::string &path,
                   std::uint64_t vma_offset,
                   const Architecture &arch,
                   const Endianness &endian,
                   const OperatingSystem &os = OperatingSystem::Unknown,
                   const Compiler &compiler  = Compiler::Unknown,
                   const Language &lang      = Language::Unknown);
    virtual ~RawBinaryImage() = default;
    //
    virtual auto get_byte_at(std::uint64_t addr) const-> std::uint8_t;
    virtual auto get_word_at(std::uint64_t addr) const-> std::uint16_t;
    virtual auto get_dword_at(std::uint64_t addr) const-> std::uint32_t;
    virtual auto get_qword_at(std::uint64_t addr) const -> std::uint64_t;
    virtual auto get_address_at(std::uint64_t addr) const -> std::uint64_t;
    virtual auto get_bytes_at(std::uint64_t addr, std::size_t sz) const
        -> std::vector<std::uint8_t>;
    //
    virtual auto executable(std::uint64_t addr, std::size_t sz)const-> bool;
    virtual auto readable(std::uint64_t addr, std::size_t sz) const-> bool;
    virtual auto writable(std::uint64_t addr, std::size_t sz) const-> bool;
    //
    virtual auto dump_meta_info(std::ostream &os) const -> std::ostream &;
    //
    auto size() const -> std::size_t { return _bytes.size(); }
    auto bytes() const { return _bytes.data(); }

  private:
    auto adjust_vma(std::uint64_t &addr) const -> void
    {
        if (addr < vma_offset) throw RuntimeError("bad vma offset");
        addr -= vma_offset;
    }

  public:
    const std::uint64_t vma_offset;

  private:
    std::vector<std::uint8_t> _bytes;
};
}  // namespace amber
#endif