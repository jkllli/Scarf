#ifndef AMBER_ANALYSIS_PROGRAM_H
#define AMBER_ANALYSIS_PROGRAM_H

#include "function.h"
#include "../disassembler/disassembler.h"
#include "../binary_image/binary_image.h"
#include "../representation/call_graph.h"
#include "../representation/location_dependency_graph.h"
#include "../representation/cfg.h"
#include <memory>
#include <ranges>
#include <map>

namespace amber
{
class Program;
class Namespace
{
    friend class Program;

  public:
    Namespace(Program *p, BinaryImage *img) : program(p), image(img) {}

    auto contains_function(std::uint64_t entry_point) -> bool
    {
        return _functions.contains(entry_point);
    }
    auto function_count() { return _functions.size(); }
    auto function(std::uint64_t entry_point) -> Function *
    {
        auto it = _functions.find(entry_point);
        if (it == _functions.end())
            return nullptr;
        else
            return it->second.get();
    }
    auto functions()
    {
        return std::views::values(_functions)
               | std::views::transform(
                   [](std::unique_ptr<Function> &v) -> Function * {
                       return v.get();
                   });
    }

    Program *const program;
    BinaryImage *const image = nullptr;

  private:
    std::map<std::uint64_t, std::unique_ptr<Function>> _functions;
};
class Program
{
  public:
    Program(Architecture arch,
            Endianness endian,
            OperatingSystem os,
            Disassembler *disas)
        : arch(arch), endian(endian), os(os), disas(disas)
    {}
    auto add_space(BinaryImage *image) -> Namespace *
    {
        if (image->arch != arch || image->endian != endian || image->os != os)
            return nullptr;
        _namespaces.emplace_back(std::make_unique<Namespace>(this, image));
        return _namespaces.back().get();
    }
    auto add_function(Namespace *space, std::uint64_t entry_point) -> Function *
    {
        if (space->program != this) return nullptr;
        auto it = space->_functions.find(entry_point);
        if (it != space->_functions.end()) return it->second.get();

        auto new_f       = std::make_unique<Function>(space, entry_point);
        Function *f      = new_f.get();
        f->cfg_partition = cfg.add_partition(f);
        space->_functions.insert(std::make_pair(entry_point, std::move(new_f)));
        return f;
    }
    auto remove_function(Namespace *space, Function *f) -> void
    {
        if (space->program != this) return;
        if (f->space == space)
        {
            cfg.remove_partition(f->cfg_partition);
            space->_functions.erase(f->entry_point);
        }
    }
    auto space(std::size_t i) { return _namespaces[i].get(); }
    auto space_size() { return _namespaces.size(); }
    auto spaces() const
    {
        return std::views::all(_namespaces)
               | std::views::transform(
                   [](const std::unique_ptr<Namespace> &v) -> Namespace * {
                       return v.get();
                   });
    }

    const Architecture arch;
    const Endianness endian;
    const OperatingSystem os;

    CFG cfg;
    CallGraph call_graph;
    LocationDependencyGraph aloc_dep_graph;
    Disassembler *const disas = nullptr;
    AbstractLocationPool aloc_pool;

  private:
    std::vector<std::unique_ptr<Namespace>> _namespaces;
};
}  // namespace amber
#endif