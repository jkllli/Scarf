#ifndef AMBER_ANALYSIS_DYNAMIC_PRODUCT_DOMAIN_H
#define AMBER_ANALYSIS_DYNAMIC_PRODUCT_DOMAIN_H

#include <iostream>
#include <limits>
#include <vector>
#include <ranges>
#include <algorithm>
#include <numeric>
#include "../error_handling.h"

namespace amber
{
// direct product
template <typename _Dom>
class DynamicProductDomain
{
  public:
    static auto create_product(std::size_t cnt, const _Dom &d)
        -> DynamicProductDomain
    {
        return DynamicProductDomain(cnt, d);
    }
    template <typename... _Args>
    static auto create_product(std::size_t cnt, _Args &&...args)
        -> DynamicProductDomain
    {
        return DynamicProductDomain(cnt, std::forward<_Args>(args)...);
    }

  private:
    DynamicProductDomain() {}
    DynamicProductDomain(std::size_t cnt, const _Dom &d) : _domains(cnt, d) {}
    template <typename... _Args>
    DynamicProductDomain(std::size_t cnt, _Args &&...args)
        : _domains(cnt, _Dom(std::forward<_Args>(args)...))
    {}

  public:
    auto get(std::size_t i) const -> const _Dom & { return _domains[i]; }
    auto set(std::size_t i, const _Dom &d) -> void { _domains[i] = d; }
    auto size() const -> std::size_t { return _domains.size(); }
    auto domains() const { return std::views::all(_domains); }
    //
    auto bottom() const -> bool
    {
        return std::all_of(
            _domains.begin(), _domains.end(), [](const auto &dom) -> bool {
                return dom.bottom();
            });
    }
    auto top() const -> bool
    {
        return std::all_of(_domains.begin(),
                           _domains.end(),
                           [](const auto &dom) -> bool { return dom.top(); });
    }
    auto set_bottom()
    {
        std::for_each(_domains.begin(), _domains.end(), [](auto &dom) {
            dom.set_bottom();
        });
    }
    auto set_top()
    {
        std::for_each(
            _domains.begin(), _domains.end(), [](auto &dom) { dom.set_top(); });
    }
    //
    auto operator==(const DynamicProductDomain &other) const -> bool
    {
        if (_domains.size() != other._domains.size())
            throw RuntimeError("bad size");
        for (std::size_t i = 0; i < _domains.size(); ++i)
        {
            if (!(_domains[i] == other._domains[i])) return false;
        }
        return true;
    }
    auto operator<=(const DynamicProductDomain &other) const -> bool
    {
        if (_domains.size() != other._domains.size())
            throw RuntimeError("bad size");
        for (std::size_t i = 0; i < _domains.size(); ++i)
        {
            if (!(_domains[i] <= other._domains[i])) return false;
        }
        return true;
    }
    //
    auto join(const DynamicProductDomain &other) const -> DynamicProductDomain
    {
        if (_domains.size() != other._domains.size())
            throw RuntimeError("bad size");
        DynamicProductDomain res;
        for (std::size_t i = 0; i < _domains.size(); ++i)
        {
            res._domains.push_back(_domains[i].join(other._domains[i]));
        }
        return res;
    }
    auto meet(const DynamicProductDomain &other) const -> DynamicProductDomain
    {
        if (_domains.size() != other._domains.size())
            throw RuntimeError("bad size");
        DynamicProductDomain res;
        for (std::size_t i = 0; i < _domains.size(); ++i)
        {
            res._domains.push_back(_domains[i].meet(other._domains[i]));
        }
        return res;
    }
    //
    auto widening(const DynamicProductDomain &other) const
        -> DynamicProductDomain
    {
        if (_domains.size() != other._domains.size())
            throw RuntimeError("bad size");
        DynamicProductDomain res;
        for (std::size_t i = 0; i < _domains.size(); ++i)
        {
            res._domains.push_back(_domains[i].widening(other._domains[i]));
        }
        return res;
    }
    auto narrowing(const DynamicProductDomain &other) const
        -> DynamicProductDomain
    {
        if (_domains.size() != other._domains.size())
            throw RuntimeError("bad size");
        DynamicProductDomain res;
        for (std::size_t i = 0; i < _domains.size(); ++i)
        {
            res._domains.push_back(_domains[i].narrowing(other._domains[i]));
        }
        return res;
    }
    //
    static auto generalized_join(const std::vector<DynamicProductDomain> &S)
        -> DynamicProductDomain
    {
        if (S.empty()) throw RuntimeError("bad join");
        std::size_t sz = S[0]._domains.size();
        DynamicProductDomain res;
        for (std::size_t i = 0; i < sz; ++i)
        {
            std::vector<_Dom> doms;
            for (const auto &s : S) doms.push_back(s._domains[i]);
            res._domains.push_back(_Dom::generalized_join(doms));
        }
        return res;
    }
    static auto generalized_meet(const std::vector<DynamicProductDomain> &S)
        -> DynamicProductDomain
    {
        if (S.empty()) throw RuntimeError("bad join");
        std::size_t sz = S[0]._domains.size();
        DynamicProductDomain res;
        for (std::size_t i = 0; i < sz; ++i)
        {
            std::vector<_Dom> doms;
            for (const auto &s : S) doms.push_back(s._domains[i]);
            res._domains.push_back(_Dom::generalized_meet(doms));
        }
        return res;
    }

    friend auto operator<<(std::ostream &os, const DynamicProductDomain &d)
        -> std::ostream &
    {
        if (d.bottom())
            os << "Bot";
        else if (d.top())
            os << "Top";
        else
        {
            os << '(';
            for (std::size_t i = 0; i < d._domains.size(); ++i)
            {
                os << (i == 0 ? "" : ", ") << d._domains[i];
            }
            os << ')';
        }
        return os;
    }

  private:
    std::vector<_Dom> _domains;
};
}  // namespace amber
#endif