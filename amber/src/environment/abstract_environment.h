#ifndef AMBER_ANALYSIS_ABSTRACT_ENVIRONMENT_H
#define AMBER_ANALYSIS_ABSTRACT_ENVIRONMENT_H

#include "../domain/abstract_domain.h"

namespace amber
{
// concept of abstract environment
template <typename _Env>
concept AbstractEnvironment =
    AbstractDomain<_Env>
    && requires(_Env &&env, _Env::variable_type &&v, _Env::domain_type &&d) {
           requires AbstractDomain<typename _Env::domain_type>;
           {
               env.get(v)
               } -> std::convertible_to<typename _Env::domain_type>;
           {
               env.top(v)
               } -> std::same_as<bool>;
           {
               env.set(v, d)
           };
       };
}  // namespace amber
#endif