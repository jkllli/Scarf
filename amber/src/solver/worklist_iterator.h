#ifndef AMBER_ANALYSIS_WORKLIST_ITERATOR_H
#define AMBER_ANALYSIS_WORKLIST_ITERATOR_H

#include "abstract_interpreter.h"
#include "../view/view_hash.h"
#include "../utility/worklist.h"

namespace amber
{
/*
    Chaotic fixed point iteration implementation: simple worklist iterator
*/
template <typename _Config>
class WorklistIterator : public AbstractInterpreter<_Config>
{
    using base_type = AbstractInterpreter<_Config>;

  public:
    using edge_type = typename AbstractInterpreter<_Config>::edge_type;
    using view_type = typename AbstractInterpreter<_Config>::view_type;
    using environment_type =
        typename AbstractInterpreter<_Config>::environment_type;

  public:
    WorklistIterator(std::ostream &log) : base_type(log) {}
    virtual ~WorklistIterator() = default;

  protected:
    using base_type::initialize;
    using base_type::transition;
    using base_type::widening;
    using base_type::preds;
    using base_type::succs;
    using base_type::pred_views;
    using base_type::succ_views;
    using base_type::finalize;
    using base_type::environment;
    virtual auto entries() -> std::vector<std::pair<edge_type, view_type>> = 0;
    virtual auto widening_point(const edge_type &e) const -> bool          = 0;
    virtual auto iterate() -> void
    {
        for (const auto &v : entries())
        {
            _worklist.push(v);
        }
        while (!_worklist.empty())
        {
            std::pair<edge_type, view_type> e_v = _worklist.front();
            _worklist.pop();

            std::vector<environment_type> envs;
            for (const auto &u : preds(e_v.first))
            {
                for (const auto &v : pred_views(u, e_v.first, e_v.second))
                {
                    envs.push_back(transition(u, environment(v)));
                }
            }

            environment_type new_env = environment_type::generalized_join(envs);
            if (!(new_env <= environment(e_v.second)))
            {
                if (widening_point(e_v.first))
                    environment(e_v.second) =
                        widening(environment(e_v.second), new_env);
                else
                    environment(e_v.second) = new_env;
                for (const auto &u : succs(e_v.first))
                {
                    for (const auto &v : succ_views(e_v.first, u, e_v.second))
                    {
                        _worklist.push(std::make_pair(u, v));
                    }
                }
            }
        }
    }

  private:
    Worklist<std::pair<edge_type, view_type>> _worklist;
};
}  // namespace amber
#endif