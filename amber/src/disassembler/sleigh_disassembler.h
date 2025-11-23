#ifndef AMBER_ANALYSIS_SLEIGH_DISASSEMBLER_H
#define AMBER_ANALYSIS_SLEIGH_DISASSEMBLER_H

#include "disassembler.h"
#include "../utility/hash.h"
#include <unordered_map>
#include <unordered_set>
#include <sleigh/src/sleigh.hh>
#include <sleigh/src/loadimage.hh>
#include <sleigh/src/context.hh>
#include "../binary_image/binary_image.h"

template <>
struct std::hash<std::pair<amber::Architecture, amber::Endianness>>
{
    auto operator()(const std::pair<amber::Architecture, amber::Endianness> &p)
        const -> std::size_t
    {
        return amber::hash_combine(
            std::hash<std::underlying_type_t<amber::Architecture>>{}(
                static_cast<std::underlying_type_t<amber::Architecture>>(
                    p.first)),
            std::hash<std::underlying_type_t<amber::Endianness>>{}(
                static_cast<std::underlying_type_t<amber::Endianness>>(
                    p.second)));
    }
};

namespace amber
{
// https://grant-h.github.io/docs/ghidra/decompiler/sleighAPIbasic.html
class SleighDisassembler : public Disassembler
{
    friend class MyPcodeEmit;
    class SleighLoadImage : public LoadImage
    {
      public:
        SleighLoadImage(const string &nm, const BinaryImage &img)
            : LoadImage(nm), _image(img)
        {}
        virtual void loadFill(uint1 *ptr, int4 size, const Address &addr)
        {
            try
            {
                std::vector<std::uint8_t> bs =
                    _image.get_bytes_at(addr.getOffset(), size);
                std::memcpy(ptr, bs.data(), size);
            }
            catch (const std::exception &e)
            {
                return;
            }
        }
        virtual string getArchType(void) const { return "amber"; }
        virtual void adjustVma(long adjust) {}

      public:
        const BinaryImage &_image;
    };
    struct SleighContext
    {
        const BinaryImage *image;
        std::unique_ptr<SleighLoadImage> loader;
        std::unique_ptr<ContextDatabase> context;
        std::unique_ptr<Sleigh> sleigh;
        std::vector<std::string> callothers;
    };

    static std::unordered_map<std::pair<Architecture, Endianness>,
                              DocumentStorage>
        _slas;

    static auto get_sla(const std::string &sla_dir,
                        Architecture arch,
                        Endianness endian) -> DocumentStorage &;

    auto get_context(const BinaryImage &img) -> SleighContext &;

  public:
    SleighDisassembler(const std::string &sla_dir);
    virtual auto physical_address(const BinaryImage &img, std::uint64_t addr)
        -> std::uint64_t override;
    virtual auto registers(const BinaryImage &img, AbstractLocationPool &pool)
        -> std::vector<AbstractLocation *> override;

  protected:
    virtual auto disassemble(const BinaryImage &img,
                             AbstractLocationPool &pool,
                             std::uint64_t addr)
        -> std::unique_ptr<Instruction>;

  private:
    std::unordered_map<const BinaryImage *, SleighContext> _images;
    const std::string _sla_dir;
};
}  // namespace amber
#endif