#ifndef AMBER_ANALYSIS_WTO_ITERATOR_H
#define AMBER_ANALYSIS_WTO_ITERATOR_H

#include "abstract_interpreter.h"
#include <stack>

namespace amber
{
// Efficient chaotic iteration strategies with widenings
// https://link.springer.com/chapter/10.1007/BFb0039704
// recursive strategy
template <typename _Config>
class WTORecursiveIterator : public AbstractInterpreter<_Config>
{
    using base_type = AbstractInterpreter<_Config>;

  public:
    using view_type = typename AbstractInterpreter<_Config>::view_type;
    using environment_type =
        typename AbstractInterpreter<_Config>::environment_type;
    using wto_type = typename _Config::wto_type;

  public:
    WTORecursiveIterator(std::ostream &log) : base_type(log) {}
    virtual ~WTORecursiveIterator() = default;

  protected:
    using base_type::initialize;
    using base_type::transition;
    using base_type::widening;
    using base_type::preds;
    using base_type::finalize;
    using base_type::environment;
    virtual auto iterate() -> void
    {
        auto const &wto = _wto.ordering();
        if (wto.empty()) return;
        std::stack<std::pair<std::size_t, std::size_t>> st;
        if (wto[0].t == wto_type::Element::LPAREN)
            st.push(std::make_pair(0, 1));
        else
            st.push(std::make_pair(0, 0));
        while (!st.empty())
        {
            std::size_t head, idx;
            std::tie(head, idx) = st.top();
            st.pop();
            bool enter_sub = false;
            bool head_stab = true;
            while (idx < wto.size())
            {
                if (wto[head].t == wto_type::Element::LPAREN
                    && wto[idx].t == wto_type::Element::RPAREN)
                    break;
                else if (wto[idx].t == wto_type::Element::LPAREN)
                {
                    // find a subcomponent
                    std::size_t balance  = 1;
                    std::size_t next_idx = idx + 1;
                    while (balance != 0 && next_idx < wto.size())
                    {
                        if (wto[next_idx].t == wto_type::Element::LPAREN)
                            balance += 1;
                        else if (wto[next_idx].t == wto_type::Element::RPAREN)
                            balance -= 1;
                        next_idx += 1;
                    }
                    // push the current ctx, we need to continue this
                    st.push(std::make_pair(head, next_idx));
                    // then, enter the subcomponent
                    st.push(std::make_pair(idx, idx + 1));
                    enter_sub = true;
                    break;
                }
                else
                {
                    view_type v = wto[idx].v;
                    std::vector<environment_type> envs;
                    for (const auto &u : preds(v))
                    {
                        envs.push_back(transition(u, environment(u)));
                    }

                    if (!envs.empty())
                    {
                        environment_type new_env =
                            environment_type::generalized_join(envs);
                        if (!(new_env <= environment(v)))
                        {
                            if (wto[head].t == wto_type::Element::LPAREN
                                && idx == head + 1)
                            {
                                environment(v) =
                                    widening(environment(v), new_env);
                                head_stab = false;
                            }
                            else
                                environment(v) = new_env;
                        }
                    }
                }
            }
            if (enter_sub) continue;
            if (!head_stab)
            {
                st.push(std::make_pair(head, head + 1)); // reenter this
            }
        }
    }

  private:
    const wto_type &_wto;
};
}  // namespace amber
#endif