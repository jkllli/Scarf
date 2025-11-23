#ifndef AMBER_ANALYSIS_VIEW_HASH_H
#define AMBER_ANALYSIS_VIEW_HASH_H

#include <utility>
#include "../utility/hash.h"
#include "empty_view.h"
#include "flow_sensitivity.h"
template <typename _T>
struct std::hash<std::pair<amber::FlowSensitivityView<_T>, amber::EmptyView>>
{
    auto operator()(const std::pair<amber::FlowSensitivityView<_T>,
                                    amber::EmptyView> &v) const -> std::size_t
    {
        return amber::hash_combine(
            std::hash<amber::FlowSensitivityView<_T>>{}(v.first),
            std::hash<amber::EmptyView>{}(v.second));
    }
};
template <typename _T>
struct std::hash<
    std::pair<amber::FlowSensitivityView<_T>, amber::FlowSensitivityView<_T>>>
{
    auto operator()(const std::pair<amber::FlowSensitivityView<_T>,
                                    amber::FlowSensitivityView<_T>> &v) const
        -> std::size_t
    {
        return amber::hash_combine(
            std::hash<amber::FlowSensitivityView<_T>>{}(v.first),
            std::hash<amber::FlowSensitivityView<_T>>{}(v.second));
    }
};
#endif