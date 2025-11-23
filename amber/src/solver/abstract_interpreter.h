#ifndef AMBER_ANALYSIS_ABSTRACT_INTERPRETER_H
#define AMBER_ANALYSIS_ABSTRACT_INTERPRETER_H

#include <type_traits>
#include <vector>
#include <algorithm>
#include <queue>
#include <unordered_map>
#include <iostream>
#include <optional>
#include <ranges>
#include "../error_handling.h"

namespace amber
{
template <typename _Config>
class AbstractInterpreter
{
  public:
    using edge_type        = typename _Config::edge_type;
    using view_type        = typename _Config::view_type;
    using environment_type = typename _Config::environment_type;

  public:
    AbstractInterpreter(std::ostream &log) : _log(log) {}
    virtual ~AbstractInterpreter() = default;

  protected:
    virtual auto initialize() -> void = 0;
    virtual auto transition(const edge_type &e,
                            const environment_type &env)
        -> environment_type = 0;  // n-state
    virtual auto widening(const environment_type &old_e,
                          const environment_type &new_e) const
        -> environment_type                                               = 0;
    virtual auto preds(const edge_type &e) -> std::vector<edge_type>      = 0;
    virtual auto succs(const edge_type &e) -> std::vector<edge_type>      = 0;
    virtual auto pred_views(const edge_type &b,
                            const edge_type &e,
                            const view_type &v) -> std::vector<view_type> = 0;
    virtual auto succ_views(const edge_type &b,
                            const edge_type &e,
                            const view_type &v) -> std::vector<view_type> = 0;
    virtual auto finalize() -> void                                       = 0;

    virtual auto iterate() -> void = 0;
    //
    auto environment(const view_type &v) -> environment_type &
    {
        if (!_states.contains(v))
            _states.insert(
                std::make_pair(v, environment_type::create_bottom()));
        return _states[v];
    }

  public:
    auto analyze() -> void
    {
        initialize();
        iterate();
        finalize();
    }

  protected:
    std::ostream &_log;

  private:
    std::unordered_map<view_type, environment_type> _states;  // that is, S
};
}  // namespace amber
#endif