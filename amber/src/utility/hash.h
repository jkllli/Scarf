#ifndef AMBER_ANALYSIS_HASH_H
#define AMBER_ANALYSIS_HASH_H

#include <cstdint>
#include <cstddef>
#include <utility>

namespace amber
{
// shamlessly copied from boost
inline auto hash_combine(std::size_t h1, std::size_t h2) -> std::size_t
{
    return h1 ^ (h2 + 0x9e3779b9 + (h1 << 6) + (h1 >> 2));
}
}  // namespace amber
template <>
struct std::hash<std::pair<std::size_t,std::size_t>>
{
    auto operator()(const std::pair<std::size_t, std::size_t> &p) const
        -> std::size_t
    {
        return amber::hash_combine(std::hash<std::size_t>{}(p.first),
                            std::hash<std::size_t>{}(p.second));
    }
};

#endif