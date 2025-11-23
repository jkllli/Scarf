#ifndef AMBER_ANALYSIS_FLOW_SENSITIVITY_H
#define AMBER_ANALYSIS_FLOW_SENSITIVITY_H

#include "../utility/hash.h"

namespace amber
{
/*
    Flow sensitivity view is just an arc (u,v)
*/
template <typename _VertexT>
class FlowSensitivityView
{
  public:
    FlowSensitivityView(const _VertexT &o, const _VertexT &e)
        : _origin(o), _end(e)
    {}

    auto operator==(const FlowSensitivityView& other) const -> bool {
        return _origin == other._origin && _end == other._end;
    }

    auto origin() const -> const _VertexT & { return _origin; }
    auto end() const -> const _VertexT & { return _end; }

  private:
    _VertexT _origin;
    _VertexT _end;
};
}  // namespace amber
template <typename _T>
struct std::hash<amber::FlowSensitivityView<_T>>
{
    auto operator()(const amber::FlowSensitivityView<_T> &v) const
        -> std::size_t
    {
        return amber::hash_combine(std::hash<_T>{}(v.origin()),
                                   std::hash<_T>{}(v.end()));
    }
};
#endif