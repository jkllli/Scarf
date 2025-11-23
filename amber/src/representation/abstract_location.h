#ifndef AMBER_ANALYSIS_ABSTRACT_LOCATION_H
#define AMBER_ANALYSIS_ABSTRACT_LOCATION_H

#include <cstdint>
#include <cstddef>
#include <limits>
#include <iostream>
#include <unordered_map>
#include <ranges>
#include <memory>
#include "../error_handling.h"
#include "../utility/hash.h"

template <>
struct std::hash<std::tuple<std::size_t,
                            std::size_t,
                            std::size_t,
                            std::uint64_t,
                            std::uint64_t>>
{
    auto operator()(const std::tuple<std::size_t,
                                     std::size_t,
                                     std::size_t,
                                     std::uint64_t,
                                     std::uint64_t> &aloc) const -> std::size_t
    {
        return amber::hash_combine(
            std::hash<std::size_t>{}(std::get<0>(aloc)),
            amber::hash_combine(
                std::hash<std::size_t>{}(std::get<1>(aloc)),
                amber::hash_combine(
                    std::hash<std::size_t>{}(std::get<2>(aloc)),
                    amber::hash_combine(
                        std::hash<std::uint64_t>{}(std::get<3>(aloc)),
                        std::hash<std::uint64_t>{}(std::get<4>(aloc))))));
    }
};
namespace amber
{
enum AbstractAddressSpace
{
    Reserved  = 0,
    Constant  = 1,  // just constant, its address is its immediate
    Register  = 2,  // registers defined by Architecture
    Temporary = 3,  // temporary, not overlapped
    Global    = 4,  // global memory region
    Stack     = 5,  // local memory region
    Heap      = 6,  // heap
    Label     = 7,  // for intra jumps
    // 7-15 is reserved
    PredefinedCount = 16,
    // user defined address space can start from 16
};
class AbstractLocationPool;
class AbstractLocation
{
  public:
    AbstractLocation() = default;
    AbstractLocation(AbstractLocationPool *p,
                     std::size_t as,
                     std::size_t sz,
                     std::size_t s,
                     std::uint64_t lb,
                     std::uint64_t ub,
                     const std::string &m)
        : pool(p),
          space(as),
          size(sz),
          stride(s),
          lower_bound(lb),
          upper_bound(s == 0 ? lb : lb + (ub - lb) / s * s),
          mnemonic(m)
    {}

    auto addr() const -> std::uint64_t
    {
        if (stride != 0) throw RuntimeError("bad singleton");
        return lower_bound;
    }
    auto operator==(const AbstractLocation &other) const -> bool = default;
    auto identifier() const -> std::string;
    friend auto operator<<(std::ostream &os, const AbstractLocation &loc)
        -> std::ostream &;

    AbstractLocationPool *const pool;
    const std::size_t space =
        AbstractAddressSpace::Reserved;  // the address space
    const std::size_t size          = 0;
    const std::size_t stride        = 0;
    const std::uint64_t lower_bound = 0;
    const std::uint64_t upper_bound = 0;
    const std::string mnemonic;
};

class VersionedAbstractLocation
{
  public:
    VersionedAbstractLocation(std::size_t ver, const AbstractLocation *loc)
        : version(ver), location(loc)
    {}
    auto operator=(const VersionedAbstractLocation &other)
        -> VersionedAbstractLocation &
    {
        const_cast<const AbstractLocation *&>(this->location) = other.location;
        const_cast<std::size_t &>(this->version)              = other.version;
        return *this;
    }
    auto identifier() const -> std::string;
    auto operator==(const VersionedAbstractLocation &other) const
        -> bool = default;
    friend auto operator<<(std::ostream &os,
                           const VersionedAbstractLocation &loc)
        -> std::ostream &;

    const std::size_t version;
    const AbstractLocation *const location;
};

class AbstractLocationPool
{
  public:
    auto add_aloc(std::size_t as,
                  std::size_t sz,
                  std::uint64_t v,
                  const std::string &m) -> AbstractLocation *
    {
        return add_aloc(as, sz, 0, v, v, m);
    }
    auto add_aloc(std::size_t as,
                  std::size_t sz,
                  std::size_t s,
                  std::uint64_t lb,
                  std::uint64_t ub,
                  const std::string &m) -> AbstractLocation *
    {
        std::tuple<std::size_t,
                   std::size_t,
                   std::size_t,
                   std::uint64_t,
                   std::uint64_t>
            tp  = std::make_tuple(as, sz, s, lb, ub);
        auto it = _locations.find(tp);
        if (it != _locations.end()) return it->second.get();
        auto new_aloc =
            std::make_unique<AbstractLocation>(this, as, sz, s, lb, ub, m);
        AbstractLocation *aloc = new_aloc.get();
        _locations.insert(std::make_pair(tp, std::move(new_aloc)));
        return aloc;
    }

    auto locations() const
    {
        return std::views::values(_locations)
               | std::views::transform(
                   [](const std::unique_ptr<AbstractLocation> &v)
                       -> const AbstractLocation * { return v.get(); });
    }

  private:
    std::unordered_map<std::tuple<std::size_t,
                                  std::size_t,
                                  std::size_t,
                                  std::uint64_t,
                                  std::uint64_t>,
                       std::unique_ptr<AbstractLocation>>
        _locations;
};
}  // namespace amber

template <>
struct std::hash<amber::VersionedAbstractLocation>
{
    auto operator()(const amber::VersionedAbstractLocation &aloc) const
        -> std::size_t
    {
        return amber::hash_combine(
            std::hash<std::size_t>{}(aloc.version),
            std::hash<amber::AbstractLocation *>{}(
                const_cast<amber::AbstractLocation *>(aloc.location)));
    }
};
#endif