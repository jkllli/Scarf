#ifndef AMBER_ANALYSIS_PRODUCT_DOMAIN_H
#define AMBER_ANALYSIS_PRODUCT_DOMAIN_H

#include <iostream>
#include <limits>
#include <tuple>
#include <vector>
#include "../utility/tuple.h"

namespace amber
{
// direct product
template <typename... _Doms>
class ProductDomain
{
  public:
    static auto create_product(const std::tuple<_Doms...> &ds) -> ProductDomain
    {
        return ProductDomain(ds);
    }
    template <typename... _Args>
    static auto create_product(_Args &&...args) -> ProductDomain
    {
        return ProductDomain(std::forward<_Args>(args)...);
    }

  private:
    ProductDomain(const std::tuple<_Doms...> &ds) : _domains(ds) {}
    template <typename... _Args>
    ProductDomain(_Args &&...args) : _domains(std::forward<_Args>(args)...)
    {}

  public:
    template <std::size_t _I>
    auto get() const -> const typename std::tuple_element<_I, std::tuple<_Doms...>>::type &
    {
        return std::get<_I>(_domains);
    }
    auto domains() const { return _domains; }
    //
    auto bottom() const -> bool
    {
        return forall(_domains,
                      [](const auto &dom) -> bool { return dom.bottom(); });
    }
    auto top() const -> bool
    {
        return forall(_domains,
                      [](const auto &dom) -> bool { return dom.top(); });
    }
    auto set_bottom()
    {
        for_each(_domains, [](auto &dom) { dom.set_bottom(); });
    }
    auto set_top()
    {
        for_each(_domains, [](auto &dom) { dom.set_top(); });
    }
    //
    auto operator==(const ProductDomain &other) const -> bool
    {
        return pairwise_cmp(
            this->_domains, other._domains, [](const auto &x, const auto &y) {
                return x == y;
            });
    }
    auto operator<=(const ProductDomain &other) const -> bool
    {
        return pairwise_cmp(
            this->_domains, other._domains, [](const auto &x, const auto &y) {
                return x <= y;
            });
    }
    //
    auto join(const ProductDomain &other) const -> ProductDomain
    {
        return pairwise_op(
            this->_domains, other._domains, [](const auto &a, const auto &b) {
                return a.join(b);
            });
    }
    auto meet(const ProductDomain &other) const -> ProductDomain
    {
        return pairwise_op(
            this->_domains, other._domains, [](const auto &a, const auto &b) {
                return a.meet(b);
            });
    }
    //
    auto widening(const ProductDomain &other) const -> ProductDomain
    {
        return pairwise_op(
            this->_domains, other._domains, [](const auto &a, const auto &b) {
                return a.widening(b);
            });
    }
    auto narrowing(const ProductDomain &other) const -> ProductDomain
    {
        return pairwise_op(
            this->_domains, other._domains, [](const auto &a, const auto &b) {
                return a.narrowing(b);
            });
    }
    //
    static auto generalized_join(const std::vector<ProductDomain> &S)
        -> ProductDomain
    {
        if (S.empty()) throw RuntimeError("bad join");
        std::vector<std::tuple<_Doms...>> doms;
        for (const auto &s : S) doms.push_back(s._domains);
        return generalized_pairwise_op(doms, [](const auto &s) {
            return std::remove_cvref_t<
                decltype(s)>::value_type::generalized_join(s);
        });
    }
    static auto generalized_meet(const std::vector<ProductDomain> &S)
        -> ProductDomain
    {
        if (S.empty()) throw RuntimeError("bad meet");
        std::vector<std::tuple<_Doms...>> doms;
        for (const auto &s : S) doms.push_back(s._domains);
        return generalized_pairwise_op(doms, [](const auto &s) {
            return std::remove_cvref_t<
                decltype(s)>::value_type::generalized_meet(s);
        });
    }

    friend auto operator<<(std::ostream &os, const ProductDomain &d)
        -> std::ostream &
    {
        if (d.bottom())
            os << "Bot";
        else if (d.top())
            os << "Top";
        else
            os << d._domains;
        return os;
    }

  private:
    std::tuple<_Doms...> _domains;
};
}  // namespace amber
#endif