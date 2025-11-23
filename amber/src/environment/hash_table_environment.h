#ifndef AMBER_ANALYSIS_HASH_TABLE_ENVIRONMENT_H
#define AMBER_ANALYSIS_HASH_TABLE_ENVIRONMENT_H

#include <unordered_map>
#include <ranges>
#include "../domain/abstract_domain.h"
#include "../error_handling.h"

namespace amber
{
// a total mapping
template <typename _V, typename _Dom>
class HashTableEnvironment
{
  public:
    using variable_type = _V;
    using domain_type   = _Dom;

  public:
    static auto create_bottom() -> HashTableEnvironment
    {
        HashTableEnvironment env;
        env._bt = -1;
        return env;
    }
    static auto create_top() -> HashTableEnvironment
    {
        HashTableEnvironment env;
        env._bt = 1;
        return env;
    }

  public:
    //
    // we can't get a top value, since the construction of top may not trivial
    auto get(const _V &i) const -> const _Dom & { return _mapping.at(i); }
    auto top(const _V &i) const -> bool { return !_mapping.contains(i); }
    auto set(const _V &i, const _Dom &d) -> void
    {
        if (bottom())
            return;  // do nothing, you can't set a value of an invalid environment
        if (d.bottom())
        {
            set_bottom();
            return;
        }
        if (d.top())
        {
            _mapping.erase(i);
            return;
        }
        _bt = 0;
        _mapping.insert_or_assign(i, d);
    }
    //
    auto bottom() const -> bool { return _bt < 0; }
    auto top() const -> bool { return _bt > 0; }
    auto set_bottom()
    {
        _bt = -1;
        _mapping.clear();
    }
    auto set_top()
    {
        _bt = 1;
        _mapping.clear();
    }
    //
    auto operator==(const HashTableEnvironment &other) const -> bool = default;
    auto operator<=(const HashTableEnvironment &other) const -> bool
    {
        // pointwise ordering
        if (bottom() || other.top()) return true;
        if (top() || other.bottom()) return false;
        if (_mapping.size() > other._mapping.size()) return false;
        for (const auto &p : other._mapping)
        {
            auto it = _mapping.find(p.first);
            if (it == _mapping.end())
            {
                // this is top, other's is not top
                return false;
            }
            else
            {
                if (!(it->second <= p.second)) return false;
            }
        }
        return true;
    }
    //
    auto join(const HashTableEnvironment &other) const -> HashTableEnvironment
    {
        if (bottom()) return other;
        if (other.bottom()) return *this;
        if (top() || other.top()) return create_top();
        HashTableEnvironment result = create_top();
        for (const auto &p : _mapping)
        {
            auto it = other._mapping.find(p.first);
            if (it != other._mapping.end())
            {
                _Dom d = p.second.join(it->second);
                result.set(p.first, d);
            }
        }
        return result;
    }
    auto meet(const HashTableEnvironment &other) const -> HashTableEnvironment
    {
        if (bottom() || other.bottom()) return create_bottom();
        if (top()) return other;
        if (other.top()) return *this;
        HashTableEnvironment result = create_top();
        for (const auto &p : _mapping)
        {
            auto it = other._mapping.find(p.first);
            if (it != other._mapping.end())
            {
                _Dom d = p.second.meet(it->second);
                result.set(p.first, d);
            }
            else
                result.set(p.first, p.second);
        }
        for (const auto &p : other._mapping)
        {
            if (!_mapping.contains(p.first)) result.set(p.first, p.second);
        }
        return result;
    }
    //
    auto widening(const HashTableEnvironment &other) const
        -> HashTableEnvironment
    {
        if (bottom()) return other;
        if (other.bottom()) return *this;
        if (top() || other.top()) return create_top();
        HashTableEnvironment result = create_top();
        for (const auto &p : _mapping)
        {
            auto it = other._mapping.find(p.first);
            if (it != other._mapping.end())
            {
                _Dom d = p.second.widening(it->second);
                result.set(p.first, d);
            }
        }
        return result;
    }
    auto narrowing(const HashTableEnvironment &other) const
        -> HashTableEnvironment
    {
        if (bottom() || other.bottom()) return create_bottom();
        if (top()) return other;
        if (other.top()) return *this;
        HashTableEnvironment result = create_top();
        for (const auto &p : _mapping)
        {
            auto it = other._mapping.find(p.first);
            if (it != other._mapping.end())
            {
                _Dom d = p.second.narrowing(it->second);
                result.set(p.first, d);
            }
            else
                result.set(p.first, p.second);
        }
        for (const auto &p : other._mapping)
        {
            if (!_mapping.contains(p.first)) result.set(p.first, p.second);
        }
        return result;
    }
    //
    static auto generalized_join(const std::vector<HashTableEnvironment> &S)
        -> HashTableEnvironment
    {
        for (const auto &s : S)
        {
            if (s.top()) return create_top();
        }

        auto S_v = std::views::all(S)
                   | std::views::filter([](const HashTableEnvironment &s) {
                         return !s.bottom();
                     });
        if (S_v.empty()) return create_bottom();
        HashTableEnvironment result = create_top();
        for (const auto &p : S_v.front()._mapping)
        {
            std::vector<_Dom> dv;
            bool all = true;
            for (const auto &s : S_v)
            {
                auto it = s._mapping.find(p.first);
                if (it != s._mapping.end())
                {
                    dv.push_back(it->second);
                }
                else
                {
                    all = false;
                    break;
                }
            }
            if (all) result.set(p.first, _Dom::generalized_join(dv));
        }
        return result;
    }
    static auto generalized_meet(const std::vector<HashTableEnvironment> &S)
        -> HashTableEnvironment
    {
        for (const auto &s : S)
        {
            if (s.bottom()) return create_bottom();
        }

        auto S_v = std::views::all(S)
                   | std::views::filter(
                       [](const HashTableEnvironment &s) { return !s.top(); });
        if (S_v.empty()) return create_top();
        HashTableEnvironment result = create_top();
        for (const auto &p : S_v.front()._mapping)
        {
            std::vector<_Dom> dv;
            for (const auto &s : S_v)
            {
                auto it = s._mapping.find(p.first);
                if (it != s._mapping.end())
                {
                    dv.push_back(it->second);
                }
            }
            result.set(p.first, _Dom::generalized_meet(dv));
        }
        for (const auto &s : S_v)
        {
            for (const auto &p : s._mapping)
            {
                if (!result.has(p.first)) result.set(p.first, p.second);
            }
        }
        return result;
    }

    friend auto operator<<(std::ostream &os, const HashTableEnvironment &d)
        -> std::ostream &
    {
        if (d.bottom())
            os << "Bot";
        else if (d.top())
            os << "Top";
        else
        {
            os << "{ ";
            for (const auto &p : d._mapping)
            {
                os << "(" << p.first << ", " << p.second << "), ";
            }
            os << "... }";
        }
        return os;
    }

  private:
    int _bt = 1;
    std::unordered_map<variable_type, domain_type> _mapping;
};
}  // namespace amber
#endif