#ifndef AMBER_ANALYSIS_CALL_STRING_SENSITIVITY_H
#define AMBER_ANALYSIS_CALL_STRING_SENSITIVITY_H

#include <algorithm>
#include <deque>
#include <compare>
#include "../representation/call_graph.h"

namespace amber
{
class CallStringSensitivityView
{
    // a call is determined by a pair (callsite, callee)
    using call_string = std::pair<IRCallCode *, Function *>;

    static constexpr call_string star =
        std::make_pair<IRCallCode *, Function *>(nullptr, nullptr);

  public:
    CallStringSensitivityView()
    {
        // always push a star in it
        _cs.push_back(star);
    }
    auto append(IRCallCode *callsite, Function *callee, std::size_t k) -> void
    {
        if (k == 0)
        {
            _cs.push_back(std::make_pair(callsite, callee));
            return;
        }
        // partial
        _cs.pop_front();  // temporarily pop the star
        while (_cs.size() >= k)
        {
            _cs.pop_front();
        }
        _cs.push_front(star);
        _cs.push_back(std::make_pair(callsite, callee));
    }
    auto prefix_of(const CallStringSensitivityView &other) const -> bool
    {
        if (_cs.size() > other._cs.size()) return false;
        if (*this == other) return true;
        CallStringSensitivityView tmp = *this;
        tmp.append(
            other._cs.back().first, other._cs.back().second, other.size());
        if (tmp == other) return true;
        return false;
    }

    auto size() const -> std::size_t { return _cs.size() - 1; }
    auto begin() { return _cs.begin(); }
    auto begin() const { return _cs.begin(); }
    auto end() { return _cs.end(); }
    auto end() const { return _cs.end(); }

    auto operator<=>(const CallStringSensitivityView &other) const = default;

  private:
    std::deque<call_string> _cs;
};
}  // namespace amber
#endif