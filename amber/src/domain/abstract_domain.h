#ifndef AMBER_ANALYSIS_ABSTRACT_DOMAIN_H
#define AMBER_ANALYSIS_ABSTRACT_DOMAIN_H

#include <cstddef>
#include <vector>
#include <iostream>

namespace amber
{
// concept of abstract domains
// before you define an abstract domain, consider:
// 1. the domain itself is a complete lattice, or a lattice, or just a poset?
// 2. what is its abstraction and concretization
// 3. is it a Galois connection
template <typename _Dom>
concept AbstractDomain =
    requires(_Dom &&a, _Dom &&b, std::vector<_Dom> S, std::ostream &os) {
        {
            a.bottom()
            } -> std::same_as<bool>;
        {
            a.top()
            } -> std::same_as<bool>;
        {
            a.set_bottom()
        };
        {
            a.set_top()
        };
        {
            a == b
            } -> std::same_as<bool>;
        {
            a != b
            } -> std::same_as<bool>;
        {
            a <= b
            } -> std::same_as<bool>;
        {
            a.join(b)
            } -> std::same_as<_Dom>;
        {
            a.meet(b)
            } -> std::same_as<_Dom>;
        {
            a.widening(b)
            } -> std::same_as<_Dom>;
        {
            a.narrowing(b)
            } -> std::same_as<_Dom>;
        {
            _Dom::generalized_join(S)
            } -> std::same_as<_Dom>;
        {
            _Dom::generalized_meet(S)
            } -> std::same_as<_Dom>;
        {
            os << a
        };
    };
}  // namespace amber
#endif