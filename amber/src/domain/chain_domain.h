#ifndef AMBER_ANALYSIS_CHAIN_DOMAIN_H
#define AMBER_ANALYSIS_CHAIN_DOMAIN_H

#include <iostream>
#include <limits>
#include <vector>

namespace amber
{
// a complete lattice
class ChainDomain
{
  public:
    static auto create_bottom() -> ChainDomain { return 0; }
    static auto create_top() -> ChainDomain
    {
        return std::numeric_limits<std::size_t>::max();
    }
    static auto create_level(std::size_t l) -> ChainDomain { return l; }

  private:
    ChainDomain(std::size_t l) : _level(l) {}

  public:
    auto level() const -> std::size_t { return _level; }
    //
    auto bottom() const -> bool { return _level == 0; }
    auto top() const -> bool
    {
        return _level == std::numeric_limits<std::size_t>::max();
    }
    auto set_bottom() { _level = 0; }
    auto set_top() { _level = std::numeric_limits<std::size_t>::max(); }
    //
    auto operator<=>(const ChainDomain &other) const = default;
    //
    auto join(const ChainDomain &other) const -> ChainDomain
    {
        return create_level(std::max(_level, other._level));
    }
    auto meet(const ChainDomain &other) const -> ChainDomain
    {
        return create_level(std::min(_level, other._level));
    }
    //
    auto widening(const ChainDomain &other) const -> ChainDomain
    {
        return join(other);
    }
    auto narrowing(const ChainDomain &other) const -> ChainDomain
    {
        return meet(other);
    }
    //
    static auto generalized_join(const std::vector<ChainDomain> &S)
        -> ChainDomain
    {
        ChainDomain c = create_bottom();
        for (const auto &s : S) c = c.join(s);
        return c;
    }
    static auto generalized_meet(const std::vector<ChainDomain> &S)
        -> ChainDomain
    {
        ChainDomain c = create_top();
        for (const auto &s : S) c = c.meet(s);
        return c;
    }

    friend auto operator<<(std::ostream &os, const ChainDomain &d)
        -> std::ostream &
    {
        switch (d._level)
        {
        case 0: os << "Bot"; break;
        case std::numeric_limits<std::size_t>::max(): os << "Top"; break;
        default: os << std::dec << d._level; break;
        }
        return os;
    }

  private:
    std::size_t _level = std::numeric_limits<std::size_t>::max();
};
}  // namespace amber
#endif