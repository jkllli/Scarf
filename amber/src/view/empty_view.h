#ifndef AMBER_ANALYSIS_EMPTY_VIEW_H
#define AMBER_ANALYSIS_EMPTY_VIEW_H

#include <utility>
namespace amber
{
class EmptyView
{
  public:
    EmptyView() {}

    auto operator==(const EmptyView &other) const -> bool { return true; }
};
}  // namespace amber
template<>
struct std::hash<amber::EmptyView>
{
    auto operator()(const amber::EmptyView &v) const -> std::size_t
    {
        return 0;
    }
};
#endif