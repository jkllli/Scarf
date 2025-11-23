#ifndef AMBER_ANALYSIS_VALUE_SET_ANALYSIS_H
#define AMBER_ANALYSIS_VALUE_SET_ANALYSIS_H

#include <vector>
#include <unordered_map>
#include <unordered_set>
#include <ranges>
#include "../domain/dynamic_product_domain.h"
#include "../domain/abstract_domain.h"
#include "../domain/bool_domain.h"
#include "../error_handling.h"
#include "../domain/sum_domain.h"
#include "../representation/program.h"
#include "../view/flow_sensitivity.h"
#include "../solver/worklist_iterator.h"

namespace amber
{
namespace value_set_analysis
{
// value set is an abstract domain, NOTE THAT, global region can represent values and addresses, stack regions only represent addresses
template <AbstractDomain _ValueDom>
class ValueSet
{
    using value_set_type = DynamicProductDomain<_ValueDom>;
    using int_t          = typename _ValueDom::int_t;

  private:
    auto is_global() const -> bool
    {
        if (top()) return false;
        for (std::size_t i = 1; i < _values.size(); ++i)
            if (!_values.get(i).bottom()) return false;
        return true;
    }
    auto is_single() const -> bool
    {
        if (top()) return false;
        if (!global().bottom()) return false;
        std::size_t cnt = 0;
        for (std::size_t i = 1; i < _values.size(); ++i)
            if (!_values.get(i).bottom()) ++cnt;
        return cnt == 1;
    }
    auto is_arb() const -> bool
    {
        if (top()) return false;
        if (global().bottom()) return false;
        std::size_t cnt = 0;
        for (std::size_t i = 1; i < _values.size(); ++i)
            if (!_values.get(i).bottom()) ++cnt;
        return cnt > 0;
    }

  public:
    static auto create_bottom(std::size_t width, std::size_t size) -> ValueSet
    {
        ValueSet result(width,
                        value_set_type::create_product(
                            size, _ValueDom::create_bottom(width)));
        return result;
    }
    static auto create_top(std::size_t width, std::size_t size) -> ValueSet
    {
        ValueSet result(
            width,
            value_set_type::create_product(size, _ValueDom::create_top(width)));
        return result;
    }
    static auto create_global_singleton(int_t v,
                                        std::size_t width,
                                        std::size_t size) -> ValueSet
    {
        ValueSet result(width,
                        value_set_type::create_product(
                            size, _ValueDom::create_bottom(width)));
        result._values.set(0, _ValueDom::create_singleton(v, width));
        return result;
    }
    static auto create_stack_singleton(int_t v,
                                       std::size_t width,
                                       std::size_t size) -> ValueSet
    {
        ValueSet result(width,
                        value_set_type::create_product(
                            size, _ValueDom::create_bottom(width)));
        result._values.set(1, _ValueDom::create_singleton(v, width));
        return result;
    }

  private:
    static auto create_value_set(std::size_t width,
                                 std::size_t size,
                                 const _ValueDom &g,
                                 const _ValueDom &s) -> ValueSet
    {
        ValueSet result(width,
                        value_set_type::create_product(
                            size, _ValueDom::create_bottom(width)));
        result._values.set(0, g);
        result._values.set(1, s);
        return result;
    }
    static auto create_value_set(std::size_t width, const value_set_type &p)
        -> ValueSet
    {
        ValueSet result(width, p);
        return result;
    }
    ValueSet(std::size_t w, const value_set_type &p) : _width(w), _values(p) {}

  public:
    auto global() const -> const _ValueDom & { return _values.get(0); }
    auto stack() const -> const _ValueDom & { return _values.get(1); }
    auto region(std::size_t i) const -> const _ValueDom &
    {
        return _values.get(i);
    }
    auto region_count() const { return _values.size(); }
    auto width() const -> std::size_t { return _width; }
    //
    auto bottom() const -> bool { return _values.bottom(); }
    auto top() const -> bool { return _values.top(); }
    auto set_bottom() { _values.set_bottom(); }
    auto set_top() { _values.set_top(); }
    //
    auto operator==(const ValueSet &other) const -> bool = default;
    auto operator<=(const ValueSet &other) const -> bool
    {
        if (_width != other._width) throw RuntimeError("bad value set");
        return _values <= other._values;
    }
    auto join(const ValueSet &other) -> ValueSet
    {
        if (_width != other._width) throw RuntimeError("bad value set");
        return create_value_set(_width, _values.join(other._values));
    }
    auto meet(const ValueSet &other) const -> ValueSet
    {
        if (_width != other._width) throw RuntimeError("bad value set");
        return create_value_set(_width, _values.meet(other._values));
    }
    //
    auto widening(const ValueSet &other) const -> ValueSet
    {
        if (_width != other._width) throw RuntimeError("bad value set");
        return create_value_set(_width, _values.widening(other._values));
    }
    auto narrowing(const ValueSet &other) const -> ValueSet
    {
        if (_width != other._width) throw RuntimeError("bad value set");
        return create_value_set(_width, _values.narrowing(other._values));
    }
    //
    static auto generalized_join(const std::vector<ValueSet> &S) -> ValueSet
    {
        if (S.empty()) throw RuntimeError("bad join");
        std::vector<value_set_type> S_;
        for (const auto &s : S)
        {
            if (s._width != S[0]._width) throw RuntimeError("bad value set");
            S_.push_back(s._values);
        }
        return create_value_set(S[0]._width,
                                value_set_type::generalized_join(S_));
    }
    static auto generalized_meet(const std::vector<ValueSet> &S) -> ValueSet
    {
        if (S.empty()) throw RuntimeError("bad meet");
        std::vector<value_set_type> S_;
        for (const auto &s : S)
        {
            if (s._width != S[0]._width) throw RuntimeError("bad value set");
            S_.push_back(s._values);
        }
        return create_value_set(S[0]._width,
                                value_set_type::generalized_meet(S_));
    }
    // integer arithmetic
    auto int_add(const ValueSet &other) const -> ValueSet
    {
        if (_width != other._width) throw RuntimeError("bad value set");
        if (bottom() || other.bottom())
            return create_bottom(_width, _values.size());
        else if (top() || other.top())
            return create_top(_width, _values.size());

        if (is_global())
        {
            auto g       = global();
            ValueSet res = create_bottom(_width, _values.size());
            for (std::size_t i = 0; i < _values.size(); ++i)
            {
                if (!other._values.get(i).bottom())
                {
                    res._values.set(i, g.int_add(other._values.get(i)));
                }
            }
            return res;
        }
        else if ((is_single() || is_arb()) && other.is_global())
        {
            auto g       = other.global();
            ValueSet res = create_bottom(_width, _values.size());
            for (std::size_t i = 0; i < _values.size(); ++i)
            {
                if (!_values.get(i).bottom())
                {
                    res._values.set(i, _values.get(i).int_add(g));
                }
            }
            return res;
        }
        else
            return create_top(_width, _values.size());
    }
    auto int_sub(const ValueSet &other) const -> ValueSet
    {
        if (_width != other._width) throw RuntimeError("bad value set");
        if (bottom() || other.bottom())
            return create_bottom(_width, _values.size());
        else if (top() || other.top())
            return create_top(_width, _values.size());

        if (other.is_global())
        {
            auto g       = other.global();
            ValueSet res = create_bottom(_width, _values.size());
            for (std::size_t i = 0; i < _values.size(); ++i)
            {
                if (!_values.get(i).bottom())
                {
                    res._values.set(i, _values.get(i).int_sub(g));
                }
            }
            return res;
        }
        else
            return create_top(_width, _values.size());
    }
#define GEN_VS_INT_OP(_name_)                                            \
    auto _name_(const ValueSet &other) const->ValueSet                   \
    {                                                                    \
        if (_width != other._width) throw RuntimeError("bad value set"); \
        if (bottom() || other.bottom())                                  \
            return create_bottom(_width, _values.size());                \
        else if (top() || other.top())                                   \
            return create_top(_width, _values.size());                   \
        if (!is_global() || !other.is_global())                          \
            return create_top(_width, _values.size());                   \
        auto g   = global();                                             \
        auto o_g = other.global();                                       \
        return create_value_set(_width,                                  \
                                _values.size(),                          \
                                g._name_(o_g),                           \
                                _ValueDom::create_bottom(_width));       \
    }

    GEN_VS_INT_OP(int_mul)
    GEN_VS_INT_OP(int_udiv)
    GEN_VS_INT_OP(int_sdiv)
    GEN_VS_INT_OP(int_urem)
    GEN_VS_INT_OP(int_srem)
#undef GEN_VS_INT_OP
    auto int_neg() const -> ValueSet
    {
        if (bottom()) return create_bottom(_width, _values.size());
        if (top()) return create_top(_width, _values.size());
        if (!is_global()) return create_top(_width, _values.size());
        auto g = global();
        return create_value_set(_width,
                                _values.size(),
                                g.int_neg(),
                                _ValueDom::create_bottom(_width));
    }
    // bit manipulation
    auto bit_neg() const -> ValueSet
    {
        if (bottom()) return create_bottom(_width, _values.size());
        if (top()) return create_top(_width, _values.size());
        if (!is_global()) return create_top(_width, _values.size());
        auto g = global();
        return create_value_set(_width,
                                _values.size(),
                                g.bit_neg(),
                                _ValueDom::create_bottom(_width));
    }
    auto bit_or(const ValueSet &other) const -> ValueSet
    {
        if (_width != other._width) throw RuntimeError("bad value set");
        if (bottom() || other.bottom())
            return create_bottom(_width, _values.size());
        else if (top() || other.top())
            return create_top(_width, _values.size());

        ValueSet id = create_global_singleton(0, _width, _values.size());
        ValueSet annihilator =
            create_global_singleton(-1, _width, _values.size());
        bool is_glo   = is_global();
        bool o_is_glo = other.is_global();
        if (is_glo && o_is_glo)
        {
            auto g   = global();
            auto o_g = other.global();
            return create_value_set(_width,
                                    _values.size(),
                                    g.bit_or(o_g),
                                    _ValueDom::create_bottom(_width));
        }
        else if (is_glo)
        {
            if (*this == id)
                return other;
            else if (*this == annihilator)
                return annihilator;
            else
                return create_top(_width, _values.size());
        }
        else if (o_is_glo)
        {
            if (other == id)
                return *this;
            else if (other == annihilator)
                return annihilator;
            else
                return create_top(_width, _values.size());
        }
        else
            return create_top(_width, _values.size());
    }
    auto bit_and(const ValueSet &other) const -> ValueSet
    {
        if (_width != other._width) throw RuntimeError("bad value set");
        if (bottom() || other.bottom())
            return create_bottom(_width, _values.size());
        else if (top() || other.top())
            return create_top(_width, _values.size());

        ValueSet id = create_global_singleton(-1, _width, _values.size());
        ValueSet annihilator =
            create_global_singleton(0, _width, _values.size());
        bool is_glo   = is_global();
        bool o_is_glo = other.is_global();
        if (is_glo && o_is_glo)
        {
            auto g   = global();
            auto o_g = other.global();
            return create_value_set(_width,
                                    _values.size(),
                                    g.bit_and(o_g),
                                    _ValueDom::create_bottom(_width));
        }
        else if (is_glo)
        {
            if (*this == id)
                return other;
            else if (*this == annihilator)
                return annihilator;
            else
                return create_top(_width, _values.size());
        }
        else if (o_is_glo)
        {
            if (other == id)
                return *this;
            else if (other == annihilator)
                return annihilator;
            else
                return create_top(_width, _values.size());
        }
        else
            return create_top(_width, _values.size());
    }
    auto bit_xor(const ValueSet &other) const -> ValueSet
    {
        if (_width != other._width) throw RuntimeError("bad value set");
        if (bottom() || other.bottom())
            return create_bottom(_width, _values.size());
        else if (top() || other.top())
            return create_top(_width, _values.size());

        ValueSet id   = create_global_singleton(0, _width, _values.size());
        bool is_glo   = is_global();
        bool o_is_glo = other.is_global();
        if (is_glo && o_is_glo)
        {
            auto g   = global();
            auto o_g = other.global();
            return create_value_set(_width,
                                    _values.size(),
                                    g.bit_xor(o_g),
                                    _ValueDom::create_bottom(_width));
        }
        else if (is_glo)
        {
            if (*this == id)
                return other;
            else
                return create_top(_width, _values.size());
        }
        else if (o_is_glo)
        {
            if (other == id)
                return *this;
            else
                return create_top(_width, _values.size());
        }
        else
            return create_top(_width, _values.size());
    }
    auto int_sext(std::size_t new_width) const -> ValueSet
    {
        if (new_width < _width) throw RuntimeError("bad extend");
        if (_width == new_width) return *this;
        if (bottom()) return create_bottom(new_width, _values.size());
        if (top()) return create_top(new_width, _values.size());

        if (!is_global()) return create_top(new_width, _values.size());
        auto g = global();
        return create_value_set(new_width,
                                _values.size(),
                                g.int_sext(new_width),
                                _ValueDom::create_bottom(new_width));
    }
    auto int_zext(std::size_t new_width) const -> ValueSet
    {
        if (new_width < _width) throw RuntimeError("bad extend");
        if (_width == new_width) return *this;
        if (bottom()) return create_bottom(new_width, _values.size());
        if (top()) return create_top(new_width, _values.size());

        ValueSet res = create_bottom(new_width, _values.size());
        for (std::size_t i = 0; i < _values.size(); ++i)
        {
            res._values.set(i, _values.get(i).int_zext(new_width));
        }
        return res;
    }
#define GEN_VS_BIT_SHIFT_OP(_name_)                                \
    auto _name_(const ValueSet &other) const->ValueSet             \
    {                                                              \
        if (bottom() || other.bottom())                            \
            return create_bottom(_width, _values.size());          \
        else if (top() || other.top())                             \
            return create_top(_width, _values.size());             \
        if (!is_global() || !other.is_global())                    \
            return create_top(_width, _values.size());             \
        auto g   = global();                                       \
        auto o_g = other.global();                                 \
        return create_value_set(_width,                            \
                                _values.size(),                    \
                                g._name_(o_g),                     \
                                _ValueDom::create_bottom(_width)); \
    }
    GEN_VS_BIT_SHIFT_OP(bit_lsl)
    GEN_VS_BIT_SHIFT_OP(bit_lsr)
    GEN_VS_BIT_SHIFT_OP(bit_asr)
#undef GEN_VS_BIT_SHIFT_OP
    auto bit_subpart(std::size_t a, std::size_t b) const -> ValueSet
    {
        std::size_t new_width = b - a + 1;
        if (new_width > _width || b >= _width) throw RuntimeError("bad width");
        if (bottom()) return create_bottom(new_width, _values.size());
        if (top()) return create_top(new_width, _values.size());

        ValueSet res = create_bottom(new_width, _values.size());
        for (std::size_t i = 0; i < _values.size(); ++i)
        {
            res._values.set(i, _values.get(i).bit_subpart(a, b));
        }
        return res;
    }
    auto bit_concat(const ValueSet &other) const -> ValueSet
    {
        std::size_t new_width = _width + other._width;
        if (new_width * 2 > sizeof(int_t) * 8) throw RuntimeError("bad width");
        if (bottom() || other.bottom())
            return create_bottom(new_width, _values.size());
        else if (top() || other.top())
            return create_top(new_width, _values.size());
        if (!is_global() || !other.is_global())
            return create_top(new_width, _values.size());
        auto g   = global();
        auto o_g = other.global();
        return create_value_set(new_width,
                                _values.size(),
                                g.bit_concat(o_g),
                                _ValueDom::create_bottom(new_width));
    }
    // compare operations
    auto int_eq(const ValueSet &other) const -> BoolDomain
    {
        if (_width != other._width) throw RuntimeError("bad value set");
        if (bottom() || other.bottom())
            return BoolDomain::create_bottom();
        else if (top() || other.top())
            return BoolDomain::create_top();

        auto g   = global();
        auto s   = stack();
        auto o_g = other.global();
        auto o_s = other.stack();
        return g.int_eq(o_g).join(s.int_eq(o_s));
    }
    auto int_neq(const ValueSet &other) const -> BoolDomain
    {
        return int_eq(other).l_not();
    }
#define GEN_VS_INT_CMP_OP(_name_)                                        \
    auto _name_(const ValueSet &other) const->BoolDomain                 \
    {                                                                    \
        if (_width != other._width) throw RuntimeError("bad value set"); \
        if (bottom() || other.bottom())                                  \
            return BoolDomain::create_bottom();                          \
        else if (top() || other.top())                                   \
            return BoolDomain::create_top();                             \
        if (!is_global() || !other.is_global())                          \
            return BoolDomain::create_top();                             \
        auto g   = global();                                             \
        auto o_g = other.global();                                       \
        return g._name_(o_g);                                            \
    }

    GEN_VS_INT_CMP_OP(int_slt)
    GEN_VS_INT_CMP_OP(int_lt)
    GEN_VS_INT_CMP_OP(int_sleq)
    GEN_VS_INT_CMP_OP(int_leq)
    GEN_VS_INT_CMP_OP(int_icarry)
    GEN_VS_INT_CMP_OP(int_iaddov)
    GEN_VS_INT_CMP_OP(int_isubov)
#undef GEN_VS_INT_CMP_OP

    friend auto operator<<(std::ostream &os, const ValueSet &d)
        -> std::ostream &
    {
        if (d.bottom())
        {
            os << "Bot";
            return os;
        }
        if (d.top())
        {
            os << "Top";
            return os;
        }
        os << d._values << std::dec << d._width;
        return os;
    }

  private:
    std::size_t _width;
    value_set_type _values;  // global x stack x heaps
};

template <typename _View,
          template <typename _K, typename _V>
          typename _Env,
          typename _ValueDom>
struct Config
{
    using edge_type        = FlowSensitivityView<CFG::Vertex *>;
    using view_type        = _View;
    using environment_type = _Env<VersionedAbstractLocation,
                                  SumDomain<ValueSet<_ValueDom>, BoolDomain>>;
};
}  // namespace value_set_analysis

// a custom value set analysis
template <typename _View,
          template <typename _K, typename _V>
          typename _Env,
          typename _ValueDom>
class ValueSetAnalysis : public WorklistIterator<
                             value_set_analysis::Config<_View, _Env, _ValueDom>>
{
  public:
    using config_type      = value_set_analysis::Config<_View, _Env, _ValueDom>;
    using iterator_type    = WorklistIterator<config_type>;
    using edge_type        = typename iterator_type::edge_type;
    using view_type        = typename iterator_type::view_type;
    using environment_type = typename iterator_type::environment_type;
    using value_set_type   = value_set_analysis::ValueSet<_ValueDom>;
    using value_type       = SumDomain<value_set_type, BoolDomain>;

  protected:
    using iterator_type::_log;
    using iterator_type::environment;

  public:
    ValueSetAnalysis(std::ostream &log, Program &p)
        : iterator_type(log), _program(p)
    {}

  protected:
    virtual auto find_memory_access(const IRCode &c,
                                    const std::vector<AbstractLocation *> &m)
        -> void
    {}
    virtual auto memory_store(const std::vector<AbstractLocation *> &m, const value_set_type &vs)
        -> void
    {}
    virtual auto find_indirect_jump_target(const IRCode &c,
                                           const value_set_type &vs) -> void
    {}
    virtual auto on_ret(const IRCode &c, const std::vector<value_type> &vss)
        -> void
    {}
    virtual auto on_call_args(const IRCode &c,
                              const std::vector<value_type> &vss) -> void
    {}

  private:
    auto read_aloc(const environment_type &env,
                   const VersionedAbstractLocation &v,
                   BinaryImage *img = nullptr) -> value_type
    {
        value_type val = value_type::create_bottom();
        if (v.location->space == AbstractAddressSpace::Constant)
        {
            val =
                value_type::create_sum(value_set_type::create_global_singleton(
                    v.location->addr(), v.location->size * 8, _region_count));
        }
        else
        {
            if (v.location->space == AbstractAddressSpace::Global
                && v.location->stride == 0 && v.location->addr() == 0)
            {
                val = value_type::create_top(); // can't read from NULL
            }
            else
            {
                if (v.location->space == AbstractAddressSpace::Global
                    && img != nullptr && v.location->stride == 0)
                {
                    if (!env.top(v)) val = do_cast(env.get(v), v, 0);
                    value_type mm_val = value_type::create_bottom();
                    try
                    {
                        if (v.location->size == 1)
                            mm_val = value_type::create_sum(
                                value_set_type::create_global_singleton(
                                    img->get_byte_at(v.location->addr()),
                                    v.location->size * 8,
                                    _region_count));
                        else if (v.location->size == 2)
                            mm_val = value_type::create_sum(
                                value_set_type::create_global_singleton(
                                    img->get_word_at(v.location->addr()),
                                    v.location->size * 8,
                                    _region_count));
                        else if (v.location->size == 4)
                            mm_val = value_type::create_sum(
                                value_set_type::create_global_singleton(
                                    img->get_dword_at(v.location->addr()),
                                    v.location->size * 8,
                                    _region_count));
                        else if (v.location->size == 8)
                            mm_val = value_type::create_sum(
                                value_set_type::create_global_singleton(
                                    img->get_qword_at(v.location->addr()),
                                    v.location->size * 8,
                                    _region_count));
                        else
                            throw RuntimeError("bad width");
                    }
                    catch (RuntimeError e)
                    {}
                    val = value_type::generalized_join({ val, mm_val });
                    if (val.bottom()) val = value_type::create_top();
                }
                else
                {
                    if (env.top(v))
                        val = value_type::create_top();
                    else
                        val = env.get(v);
                }
            }
        }
        return val;
    }
    auto write_aloc(environment_type &env,
                    const VersionedAbstractLocation &v,
                    const value_type &val) -> void
    {
        // TODO propagate
        if (v.location->space == AbstractAddressSpace::Global
            && v.location->stride == 0 && v.location->addr() == 0)
        {
            return;  // can't write to NULL
        }
        env.set(v, val);
    }
    auto vs2aloc(const CFG::Vertex *v, const value_set_type &vs, std::size_t sz)
        -> std::vector<AbstractLocation *>
    {
        std::vector<AbstractLocation *> alocs;
        for (std::size_t i = 0; i < vs.region_count(); ++i)
        {
            if (vs.region(i).top()) return {};
        }
        if (!vs.global().bottom())
        {
            alocs.push_back(
                _program.aloc_pool.add_aloc(AbstractAddressSpace::Global,
                                            sz,
                                            vs.global().stride(),
                                            vs.global().lower_bound(),
                                            vs.global().upper_bound(),
                                            ""));
            //_program.aloc_dep_graph.add_location(alocs.back());
        }
        if (!vs.stack().bottom())
        {
            alocs.push_back(
                v->part->func->aloc_pool.add_aloc(AbstractAddressSpace::Stack,
                                                  sz,
                                                  vs.stack().stride(),
                                                  vs.stack().lower_bound(),
                                                  vs.stack().upper_bound(),
                                                  ""));
            //_program.aloc_dep_graph.add_location(alocs.back());
        }
        for (std::size_t i = 2; i < vs.region_count(); ++i)
        {
            if (vs.region(i).bottom()) continue;
            // TODO heap
        }
        return alocs;
    }
    auto do_cast(const value_type &v,
                 const VersionedAbstractLocation &loc,
                 int index)
    {
        if (v.bottom())
        {
            if (index == 0)
            {
                return value_type::create_sum(value_set_type::create_bottom(
                    loc.location->size * 8, _region_count));
            }
            else if (index == 1)
            {
                return value_type::create_sum(BoolDomain::create_bottom());
            }
            else
                throw RuntimeError("bad cast");
        }
        else if (v.top())
        {
            if (index == 0)
            {
                return value_type::create_sum(value_set_type::create_top(
                    loc.location->size * 8, _region_count));
            }
            else if (index == 1)
            {
                return value_type::create_sum(BoolDomain::create_top());
            }
            else
                throw RuntimeError("bad cast");
        }
        else if (v.index() == index)
            return v;
        else if (v.index() == 1 && index == 0)
        {
            BoolDomain::Value bv = v.template get<1>().value();
            switch (bv)
            {
            case BoolDomain::Bottom:
                return value_type::create_sum(value_set_type::create_bottom(
                    loc.location->size * 8, _region_count));
            case BoolDomain::True:
                return value_type::create_sum(
                    value_set_type::create_global_singleton(
                        1, loc.location->size * 8, _region_count));
            case BoolDomain::False:
                return value_type::create_sum(
                    value_set_type::create_global_singleton(
                        0, loc.location->size * 8, _region_count));
                break;
            case BoolDomain::Top:
                return value_type::create_sum(
                    value_set_type::create_global_singleton(
                        1, loc.location->size * 8, _region_count)
                        .join(value_set_type::create_global_singleton(
                            0, loc.location->size * 8, _region_count)));
                break;
            }
        }
        else if (v.index() == 0 && index == 1)
        {
            BoolDomain f = BoolDomain::create_bottom();
            BoolDomain t = BoolDomain::create_bottom();
            if (v.template get<0>().global().contains(0))
                f = BoolDomain::create_value(false);
            if (v.template get<0>().global().cardinality() > 1
                || (v.template get<0>().global().cardinality() == 1
                    && !v.template get<0>().global().contains(0)))
                t = BoolDomain::create_value(true);
            return value_type::create_sum(f.join(t));
        }
        throw RuntimeError("bad cast");
    }
    // in order to save the cost of memory move, we change the signature of single step transition from f(code,env) -> env to f(code, &env)
    auto machine_transition(environment_type &env, const IRCode &c) -> void
    {
        return;
    }
    auto load_transition(environment_type &env,
                         const CFG::Vertex *v,
                         const IRCode &c) -> void
    {
        value_type addr = read_aloc(env, c.inputs[0]);
        if (addr.bottom())
        {
            write_aloc(env, c.outputs[0], value_type::create_bottom());
            return;
        }
        addr = do_cast(addr, c.inputs[0], 0);
        std::vector<AbstractLocation *> alocs =
            vs2aloc(v, addr.template get<0>(), c.outputs[0].location->size);
        std::vector<value_set_type> data;
        for (const auto &aloc : alocs)
        {
            data.push_back(do_cast(read_aloc(env,
                                             VersionedAbstractLocation(0, aloc),
                                             v->part->func->space->image),
                                   c.outputs[0],
                                   0)
                               .template get<0>());
        }
        value_set_type val_vs =
            value_set_type::create_top(c.outputs[0].location->size * 8,
                                       addr.template get<0>().region_count());
        if (!data.empty()) val_vs = value_set_type::generalized_join(data);
        value_type val = value_type::create_sum(val_vs);
        write_aloc(env, c.outputs[0], val);
        find_memory_access(c, alocs);
    }
    auto store_transition(environment_type &env,
                          const CFG::Vertex *v,
                          const IRCode &c) -> void
    {
        value_type addr = read_aloc(env, c.inputs[0]);
        value_type val  = read_aloc(env, c.inputs[1]);
        if (addr.bottom() || val.bottom())
        {
            return;
        }
        addr = do_cast(addr, c.inputs[0], 0);
        std::vector<AbstractLocation *> alocs =
            vs2aloc(v, addr.template get<0>(), c.inputs[1].location->size);
        for (const auto &aloc : alocs)
        {
            write_aloc(env, VersionedAbstractLocation(0, aloc), val);
        }
        find_memory_access(c, alocs);
        memory_store(alocs, do_cast(val, c.inputs[1], 0).template get<0>());
    }
    auto goto_transition(environment_type &env, const IRCode &c) -> void
    {
        if (c.inputs[0].location->space != AbstractAddressSpace::Constant
            && c.inputs[0].location->space != AbstractAddressSpace::Label)
        {
            value_type target = read_aloc(env, c.inputs[0]);
            target            = do_cast(target, c.inputs[0], 0);
            find_indirect_jump_target(c, target.template get<0>());
        }
    }
    auto cond_goto_transition(environment_type &env, const IRCode &c) -> void {}
    auto call_transition(environment_type &env, const IRCode &c) -> void
    {
        if (c.inputs[0].location->space != AbstractAddressSpace::Constant)
        {
            value_type target = read_aloc(env, c.inputs[0]);
            target            = do_cast(target, c.inputs[0], 0);
            find_indirect_jump_target(c, target.template get<0>());
        }
        std::vector<value_type> args;
        for (std::size_t i = 1; i < c.inputs.size(); ++i)
        {
            args.push_back(read_aloc(env, c.inputs[i]));
        }
        on_call_args(c, args);
    }
    auto assign_transition(environment_type &env, const IRCode &c) -> void
    {
        value_type input = read_aloc(env, c.inputs[0]);
        write_aloc(env, c.outputs[0], input);
    }
    auto ineg_transition(environment_type &env, const IRCode &c) -> void
    {
        value_type input = read_aloc(env, c.inputs[0]);
        input            = do_cast(input, c.inputs[0], 0);
        value_type output =
            value_type::create_sum(input.template get<0>().int_neg());
        write_aloc(env, c.outputs[0], output);
    }
    auto not_transition(environment_type &env, const IRCode &c) -> void
    {
        value_type input = read_aloc(env, c.inputs[0]);
        input            = do_cast(input, c.inputs[0], 0);
        value_type output =
            value_type::create_sum(input.template get<0>().bit_neg());
        write_aloc(env, c.outputs[0], output);
    }
    auto bnot_transition(environment_type &env, const IRCode &c) -> void
    {
        value_type input = read_aloc(env, c.inputs[0]);
        input            = do_cast(input, c.inputs[0], 1);
        value_type output =
            value_type::create_sum(input.template get<1>().l_not());
        write_aloc(env, c.outputs[0], output);
    }

#define GEN_VSA_INT_BINARY_TRANSITION(_name_, _opr_)             \
    auto _name_(environment_type &env, const IRCode &c)->void    \
    {                                                            \
        value_type lhs    = read_aloc(env, c.inputs[0]);         \
        value_type rhs    = read_aloc(env, c.inputs[1]);         \
        lhs               = do_cast(lhs, c.inputs[0], 0);        \
        rhs               = do_cast(rhs, c.inputs[1], 0);        \
        value_type output = value_type::create_sum(              \
            lhs.template get<0>()._opr_(rhs.template get<0>())); \
        write_aloc(env, c.outputs[0], output);                   \
    }

#define GEN_VSA_BOOL_BINARY_TRANSITION(_name_, _opr_)            \
    auto _name_(environment_type &env, const IRCode &c)->void    \
    {                                                            \
        value_type lhs    = read_aloc(env, c.inputs[0]);         \
        value_type rhs    = read_aloc(env, c.inputs[1]);         \
        lhs               = do_cast(lhs, c.inputs[0], 1);        \
        rhs               = do_cast(rhs, c.inputs[1], 1);        \
        value_type output = value_type::create_sum(              \
            lhs.template get<1>()._opr_(rhs.template get<1>())); \
        write_aloc(env, c.outputs[0], output);                   \
    }

#define GEN_VSA_BOOL_INT_BINARY_TRANSITION(_name_, _iopr_, _bopr_)          \
    auto _name_(environment_type &env, const IRCode &c)->void               \
    {                                                                       \
        value_type lhs = read_aloc(env, c.inputs[0]);                       \
        value_type rhs = read_aloc(env, c.inputs[1]);                       \
        if (lhs.bottom() || rhs.bottom())                                   \
        {                                                                   \
            write_aloc(env, c.outputs[0], value_type::create_bottom());     \
            return;                                                         \
        }                                                                   \
        if (lhs.top() || rhs.top())                                         \
        {                                                                   \
            write_aloc(env, c.outputs[0], value_type::create_top());        \
            return;                                                         \
        }                                                                   \
        if (lhs.index() != rhs.index())                                     \
        {                                                                   \
            if (lhs.index() == 1)                                           \
                lhs = do_cast(lhs, c.inputs[1], 0);                         \
            else                                                            \
                rhs = do_cast(rhs, c.inputs[0], 0);                         \
        }                                                                   \
        if (lhs.index() == 0)                                               \
            write_aloc(env,                                                 \
                       c.outputs[0],                                        \
                       value_type::create_sum(lhs.template get<0>()._iopr_( \
                           rhs.template get<0>())));                        \
        else                                                                \
            write_aloc(env,                                                 \
                       c.outputs[0],                                        \
                       value_type::create_sum(lhs.template get<1>()._bopr_( \
                           rhs.template get<1>())));                        \
    }

    GEN_VSA_INT_BINARY_TRANSITION(iadd_transition, int_add)
    GEN_VSA_INT_BINARY_TRANSITION(isub_transition, int_sub)
    GEN_VSA_INT_BINARY_TRANSITION(imul_transition, int_mul)
    GEN_VSA_INT_BINARY_TRANSITION(iudiv_transition, int_udiv)
    GEN_VSA_INT_BINARY_TRANSITION(isdiv_transition, int_sdiv)
    GEN_VSA_INT_BINARY_TRANSITION(iurem_transition, int_urem)
    GEN_VSA_INT_BINARY_TRANSITION(isrem_transition, int_srem)
    GEN_VSA_INT_BINARY_TRANSITION(and_transition, bit_and)
    GEN_VSA_BOOL_BINARY_TRANSITION(band_transition, l_and)
    GEN_VSA_INT_BINARY_TRANSITION(or_transition, bit_or)
    GEN_VSA_BOOL_BINARY_TRANSITION(bor_transition, l_or)
    GEN_VSA_INT_BINARY_TRANSITION(xor_transition, bit_xor)
    GEN_VSA_BOOL_BINARY_TRANSITION(bxor_transition, l_xor)
    GEN_VSA_INT_BINARY_TRANSITION(lsl_transition, bit_lsl)
    GEN_VSA_INT_BINARY_TRANSITION(lsr_transition, bit_lsr)
    GEN_VSA_INT_BINARY_TRANSITION(asr_transition, bit_asr)
    GEN_VSA_INT_BINARY_TRANSITION(concat_transition, bit_concat)
    GEN_VSA_BOOL_INT_BINARY_TRANSITION(eq_transition, int_eq, equal_to)
    GEN_VSA_BOOL_INT_BINARY_TRANSITION(neq_transition, int_neq, not_equal_to)
    GEN_VSA_INT_BINARY_TRANSITION(islt_transition, int_slt)
    GEN_VSA_INT_BINARY_TRANSITION(ilt_transition, int_lt)
    GEN_VSA_INT_BINARY_TRANSITION(isleq_transition, int_sleq)
    GEN_VSA_INT_BINARY_TRANSITION(ileq_transition, int_leq)
    GEN_VSA_INT_BINARY_TRANSITION(icarry_transition, int_icarry)
    GEN_VSA_INT_BINARY_TRANSITION(iaddov_transition, int_iaddov)
    GEN_VSA_INT_BINARY_TRANSITION(isubov_transition, int_isubov)

#undef GEN_VSA_INT_BINARY_TRANSITION
#undef GEN_VSA_BOOL_BINARY_TRANSITION
#undef GEN_VSA_BOOL_INT_BINARY_TRANSITION

    auto izext_transition(environment_type &env, const IRCode &c) -> void
    {
        value_type input  = read_aloc(env, c.inputs[0]);
        input             = do_cast(input, c.inputs[0], 0);
        value_type output = value_type::create_sum(
            input.template get<0>().int_zext(c.outputs[0].location->size * 8));
        write_aloc(env, c.outputs[0], output);
    }
    auto isext_transition(environment_type &env, const IRCode &c) -> void
    {
        value_type input  = read_aloc(env, c.inputs[0]);
        input             = do_cast(input, c.inputs[0], 0);
        value_type output = value_type::create_sum(
            input.template get<0>().int_sext(c.outputs[0].location->size * 8));
        write_aloc(env, c.outputs[0], output);
    }
    auto subpart_transition(environment_type &env, const IRCode &c) -> void
    {
        value_type input = read_aloc(env, c.inputs[0]);
        if (c.inputs[1].location->space != AbstractAddressSpace::Constant
            || c.inputs[2].location->space != AbstractAddressSpace::Constant)
            throw RuntimeError("bad subpart");
        input = do_cast(input, c.inputs[0], 0);
        value_type output =
            value_type::create_sum(input.template get<0>().bit_subpart(
                c.inputs[1].location->addr() * 8,
                (c.inputs[2].location->addr() + 1) * 8 - 1));
        write_aloc(env, c.outputs[0], output);
    }
    auto ret_transition(environment_type &env, const IRCode &c) -> void
    {
        std::vector<value_type> rets;
        for (const auto &r : c.inputs)
        {
            rets.push_back(read_aloc(env, r));
        }
        on_ret(c, rets);
    }
    auto phi_transition(environment_type &env, const IRCode &c) -> void
    {
        std::vector<value_type> inputs;
        for (const auto &i : c.inputs)
        {
            auto in = read_aloc(env, i);
            if (!in.top()) inputs.push_back(in);
        }
        value_type output = value_type::create_top();
        if (!inputs.empty()) output = value_type::generalized_join(inputs);
        write_aloc(env, c.outputs[0], output);
    }

    auto single_step_transition(environment_type &env,
                                const CFG::Vertex *v,
                                const IRCode &c) -> void
    {
        switch (c.op)
        {
        case IROp::MACHINE: machine_transition(env, c); break;
        case IROp::LOAD: load_transition(env, v, c); break;
        case IROp::STORE: store_transition(env, v, c); break;
        case IROp::GOTO: goto_transition(env, c); break;
        case IROp::CONDGOTO: cond_goto_transition(env, c); break;
        case IROp::CALL: call_transition(env, c); break;
        case IROp::TRAP: machine_transition(env, c); break;
        case IROp::ASSIGN: assign_transition(env, c); break;
        case IROp::INEG: ineg_transition(env, c); break;
        case IROp::NOT: not_transition(env, c); break;
        case IROp::BNOT: bnot_transition(env, c); break;
        case IROp::IADD: iadd_transition(env, c); break;
        case IROp::ISUB: isub_transition(env, c); break;
        case IROp::IMUL: imul_transition(env, c); break;
        case IROp::ISDIV: isdiv_transition(env, c); break;
        case IROp::IUDIV: iudiv_transition(env, c); break;
        case IROp::ISREM: isrem_transition(env, c); break;
        case IROp::IUREM: iurem_transition(env, c); break;
        case IROp::AND: and_transition(env, c); break;
        case IROp::BAND: band_transition(env, c); break;
        case IROp::OR: or_transition(env, c); break;
        case IROp::BOR: bor_transition(env, c); break;
        case IROp::XOR: xor_transition(env, c); break;
        case IROp::BXOR: bxor_transition(env, c); break;
        case IROp::LSL: lsl_transition(env, c); break;
        case IROp::LSR: lsr_transition(env, c); break;
        case IROp::ASR: asr_transition(env, c); break;
        case IROp::CONCAT: concat_transition(env, c); break;
        case IROp::EQ: eq_transition(env, c); break;
        case IROp::NEQ: neq_transition(env, c); break;
        case IROp::ISLT: islt_transition(env, c); break;
        case IROp::ILT: ilt_transition(env, c); break;
        case IROp::ISLEQ: isleq_transition(env, c); break;
        case IROp::ILEQ: ileq_transition(env, c); break;
        case IROp::ICARRY: icarry_transition(env, c); break;
        case IROp::IADDOV: iaddov_transition(env, c); break;
        case IROp::ISUBOV: isubov_transition(env, c); break;
        case IROp::IZEXT: izext_transition(env, c); break;
        case IROp::ISEXT: isext_transition(env, c); break;
        case IROp::SUBPART: subpart_transition(env, c); break;
        case IROp::RET: ret_transition(env, c); break;
        case IROp::PHI: phi_transition(env, c); break;
        default: throw RuntimeError("bad op");
        }
    }

  private:
    virtual auto transition(const edge_type &e, const environment_type &env)
        -> environment_type override
    {
        environment_type env_copy = env;
        // TODO Exit->CallReturn, Call->Entry
        if (e.end()->type == CFG::V_CallReturn)
        {
            if (e.origin()->type == CFG::V_Call)
            {
                IRCode *call =
                    _program.cfg.preds(e.origin())
                        .front()
                        ->codes()
                        .back();  // only 1 edge between Callsite and Call
                for (const auto &o : call->outputs)
                    write_aloc(env_copy, o, value_type::create_top());
            }
        }
        for (const auto &code : e.end()->codes())
        {
            single_step_transition(env_copy, e.end(), *code);
        }
        return env_copy;
    }
    virtual auto widening_point(const edge_type &e) const -> bool override
    {
        // TODO
        return false;
    }
    virtual auto widening(const environment_type &old_e,
                          const environment_type &new_e) const
        -> environment_type override
    {
        return old_e.widening(new_e);
    }

  protected:
    Program &_program;
    std::size_t _region_count = 2;
};
}  // namespace amber
#endif