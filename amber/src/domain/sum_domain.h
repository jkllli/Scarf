#ifndef AMBER_ANALYSIS_SUM_DOMAIN_H
#define AMBER_ANALYSIS_SUM_DOMAIN_H

#include <iostream>
#include <limits>
#include <variant>
#include <vector>
#include <type_traits>
#include <ranges>
#include "../error_handling.h"
#include "chain_domain.h"

namespace amber
{
template <typename>
inline constexpr bool always_false_v = false;
// disjoint sum
template <typename... _Doms>
class SumDomain
{
  public:
    static auto create_bottom() -> SumDomain
    {
        SumDomain d;
        d._bt = -1;
        return d;
    }
    static auto create_top() -> SumDomain
    {
        SumDomain d;
        d._bt = 1;
        return d;
    }
    static auto create_sum(const std::variant<std::monostate, _Doms...> &d)
        -> SumDomain
    {
        SumDomain sd;
        if (d.index() == 0) throw RuntimeError("bad sum");
        sd._bt     = 0;
        sd._domain = d;
        return sd;
    }
    template <typename _Dom>
    static auto create_sum(const _Dom &d) -> SumDomain
    {
        SumDomain sd;
        sd._bt     = 0;
        sd._domain = d;
        return sd;
    }

  private:
    SumDomain() = default;

  public:
    template <std::size_t _I>
    auto get() const
    {
        return std::get<_I + 1>(_domain);
    }
    auto index() const { return _domain.index() - 1; }
    auto domain() const { return _domain; }
    //
    auto bottom() const -> bool { return _bt < 0; }
    auto top() const -> bool { return _bt > 0; }
    auto set_bottom()
    {
        _bt     = -1;
        _domain = std::monostate();
    }
    auto set_top()
    {
        _bt     = 1;
        _domain = std::monostate();
    }
    //
    auto operator==(const SumDomain &other) const -> bool
    {
        return _bt == other._bt && _domain == other._domain;
    }
    auto operator<=(const SumDomain &other) const -> bool
    {
        if (bottom() || other.top()) return true;
        if (top() || other.bottom()) return false;
        if (_domain.index() == other._domain.index())
            return _domain <= other._domain;
        else
            return false;
    }
    //
    auto join(const SumDomain &other) const -> SumDomain
    {
        if (bottom()) return other;
        if (other.bottom()) return *this;
        if (top() || other.top()) return create_top();
        if (_domain.index() == other._domain.index())
        {
            return std::visit(
                [](const auto &a, const auto &b) -> SumDomain {
                    using _Ta = std::decay_t<decltype(a)>;
                    using _Tb = std::decay_t<decltype(b)>;

                    if constexpr (
                        std::is_same_v<
                            _Ta,
                            _Tb> && !std::is_same_v<_Ta, std::monostate>)
                        return create_sum(a.join(b));
                    else
                        return create_bottom();
                },
                _domain,
                other._domain);
        }
        return create_top();
    }
    auto meet(const SumDomain &other) const -> SumDomain
    {
        if (bottom() || other.bottom) return create_bottom();
        if (top()) return other;
        if (other.top()) return *this;
        if (_domain.index() == other._domain.index())
        {
            return std::visit(
                [](const auto &a, const auto &b) -> SumDomain {
                    using _Ta = std::decay_t<decltype(a)>;
                    using _Tb = std::decay_t<decltype(b)>;

                    if constexpr (
                        std::is_same_v<
                            _Ta,
                            _Tb> && !std::is_same_v<_Ta, std::monostate>)
                        return create_sum(a.meet(b));
                    else
                        return create_bottom();
                },
                _domain,
                other._domain);
        }
        return create_bottom();
    }
    //
    auto widening(const SumDomain &other) const -> SumDomain
    {
        if (bottom()) return other;
        if (other.bottom()) return *this;
        if (top() || other.top()) return create_top();
        if (_domain.index() == other._domain.index())
        {
            return std::visit(
                [](const auto &a, const auto &b) -> SumDomain {
                    using _Ta = std::decay_t<decltype(a)>;
                    using _Tb = std::decay_t<decltype(b)>;

                    if constexpr (
                        std::is_same_v<
                            _Ta,
                            _Tb> && !std::is_same_v<_Ta, std::monostate>)
                        return create_sum(a.widening(b));
                    else
                        return create_bottom();
                },
                _domain,
                other._domain);
        }
        return create_top();
    }
    auto narrowing(const SumDomain &other) const -> SumDomain
    {
        if (bottom() || other.bottom) return create_bottom();
        if (top()) return other;
        if (other.top()) return *this;
        if (_domain.index() == other._domain.index())
        {
            return std::visit(
                [](const auto &a, const auto &b) -> SumDomain {
                    using _Ta = std::decay_t<decltype(a)>;
                    using _Tb = std::decay_t<decltype(b)>;

                    if constexpr (
                        std::is_same_v<
                            _Ta,
                            _Tb> && !std::is_same_v<_Ta, std::monostate>)
                        return create_sum(a.narrowing(b));
                    else
                        return create_bottom();
                },
                _domain,
                other._domain);
        }
        return create_bottom();
    }
    //
  private:
    template <std::size_t _I>
    static auto try_generalized_join(const std::vector<SumDomain> &S)
        -> SumDomain
    {
        using dom_type = std::remove_cvref_t<decltype(std::get<_I>(
            std::declval<std::variant<std::monostate, _Doms...>>()))>;
        std::vector<dom_type> doms;
        for (const auto &s : S)
        {
            auto p = std::get_if<dom_type>(&s._domain);
            if (p)
                doms.push_back(*p);
            else
            {
                if constexpr (_I == sizeof...(_Doms))
                    return create_bottom();
                else
                    return try_generalized_join<_I + 1>(S);
            }
        }
        return create_sum(dom_type::generalized_join(doms));
    }
    template <std::size_t _I>
    static auto try_generalized_meet(const std::vector<SumDomain> &S)
        -> SumDomain
    {
        using dom_type = std::remove_cvref_t<decltype(std::get<_I>(
            std::declval<std::variant<std::monostate, _Doms...>>()))>;
        std::vector<dom_type> doms;
        for (const auto &s : S)
        {
            auto p = std::get_if<dom_type>(&s._domain);
            if (p)
                doms.push_back(*p);
            else
            {
                if constexpr (_I == sizeof...(_Doms))
                    return create_bottom();
                else
                    return try_generalized_meet<_I + 1>(S);
            }
        }
        return create_sum(dom_type::generalized_meet(doms));
    }

  public:
    static auto generalized_join(const std::vector<SumDomain> &S) -> SumDomain
    {
        std::vector<SumDomain> S_;
        for (const auto &s : S)
        {
            if (s.top()) return create_top();
            if (!s.bottom()) S_.push_back(s);
        }
        if (S_.empty()) return create_bottom();
        for (std::size_t i = 0; i < S_.size() - 1; ++i)
            if (S_[i]._domain.index() != S_[i + 1]._domain.index())
                return create_top();
        return try_generalized_join<1>(S_);
    }
    static auto generalized_meet(const std::vector<SumDomain> &S) -> SumDomain
    {
        std::vector<SumDomain> S_;
        for (const auto &s : S)
        {
            if (s.bottom()) return create_bottom();
            if (!s.top()) S_.push_back(s);
        }
        if (S_.empty()) return create_top();
        for (std::size_t i = 0; i < S_.size() - 1; ++i)
            if (S_[i]._domain.index() != S_[i + 1]._domain.index())
                return create_bottom();
        return try_generalized_meet<1>(S_);
    }

    friend auto operator<<(std::ostream &os, const SumDomain &d)
        -> std::ostream &
    {
        if (d.bottom())
            os << "Bot";
        else if (d.top())
            os << "Top";
        else
            std::visit([&os](auto &&d) { os << d; }, d._domain);
        return os;
    }

  private:
    int _bt = 1;
    std::variant<std::monostate, _Doms...> _domain;
};
}  // namespace amber
#endif