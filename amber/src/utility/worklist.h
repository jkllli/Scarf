#ifndef AMBER_ANALYSIS_WORKLIST_H
#define AMBER_ANALYSIS_WORKLIST_H

#include <unordered_set>
#include <queue>

namespace amber
{
template <typename _T>
class Worklist
{
  public:
    auto push(const _T &v) -> void
    {
        if (!_pending_set.contains(v))
        {
            _worklist.push(v);
            _pending_set.insert(v);
        }
    }
    auto pop() -> void
    {
        _pending_set.erase(_worklist.front());
        _worklist.pop();
    }
    auto front() -> _T { return _worklist.front(); }
    auto empty() -> bool { return _worklist.empty(); }
    auto has(const _T &t) const -> bool { return _pending_set.contains(t); }

  private:
    std::queue<_T> _worklist;
    std::unordered_set<_T> _pending_set;
};
}  // namespace amber
#endif