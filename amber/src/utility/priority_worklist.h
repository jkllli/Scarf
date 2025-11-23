#ifndef AMBER_ANALYSIS_PRIORITY_WORKLIST_H
#define AMBER_ANALYSIS_PRIORITY_WORKLIST_H

#include <unordered_set>
#include <queue>

namespace amber
{
template <typename _T>
class PriorityWorklist
{
    using value_type = std::pair<std::size_t, _T>;
    struct Compare
    {
        constexpr bool operator()(const value_type &lhs,
                                  const value_type &rhs) const
        {
            return lhs.first > rhs.first;
        }
    };

  public:
    auto push(const _T &v, std::size_t order) -> void
    {
        if (!_pending_set.contains(v))
        {
            _worklist.push(std::make_pair(order, v));
            _pending_set.insert(v);
        }
    }
    auto pop() -> void
    {
        _pending_set.erase(_worklist.top().second);
        _worklist.pop();
    }
    auto front() -> _T { return _worklist.top().second; }
    auto empty() -> bool { return _worklist.empty(); }
    auto has(const _T &t) const -> bool { return _pending_set.contains(t); }

  private:
    std::priority_queue<value_type, std::vector<value_type>, Compare> _worklist;
    std::unordered_set<_T> _pending_set;
};
}  // namespace amber
#endif