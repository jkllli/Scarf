#ifndef AMBER_ANALYSIS_TAINT_ANALYSIS_H
#define AMBER_ANALYSIS_TAINT_ANALYSIS_H

#include <vector>
#include <unordered_map>
#include <unordered_set>
#include <ranges>
#include "../error_handling.h"
#include "../domain/bool_domain.h"
#include "../representation/program.h"
#include "../view/flow_sensitivity.h"
#include "../solver/worklist_iterator.h"

namespace amber
{
namespace taint_analysis
{
template <typename _View, template <typename _K, typename _V> typename _Env>
struct Config
{
    using edge_type        = FlowSensitivityView<CFG::Vertex *>;
    using view_type        = _View;
    using environment_type = _Env<VersionedAbstractLocation, BoolDomain>;
};
}  // namespace taint_analysis

// a custom taint analysis, intra-procedural, exact pollution
// TODO: fuzzy pollution, reverse direction
template <typename _View, template <typename _K, typename _V> typename _Env>
class TaintAnalysis
    : public WorklistIterator<taint_analysis::Config<_View, _Env>>
{
  public:
    using config_type      = taint_analysis::Config<_View, _Env>;
    using iterator_type    = WorklistIterator<config_type>;
    using edge_type        = typename iterator_type::edge_type;
    using view_type        = typename iterator_type::view_type;
    using environment_type = typename iterator_type::environment_type;

  protected:
    using iterator_type::_log;
    using iterator_type::environment;

  public:
    TaintAnalysis(std::ostream &log, Program &p)
        : iterator_type(log), _program(p)
    {}

  protected:
    virtual auto mm_use(const IRCode &c)
        -> std::vector<VersionedAbstractLocation>
    {
        return {};
    }
    virtual auto mm_def(const IRCode &c)
        -> std::vector<VersionedAbstractLocation> {
        return {};
    }

  private:
    auto aloc_polluted(const environment_type &env,
                       const VersionedAbstractLocation &v) -> bool
    {
        if (env.top(v)) return false;
        if (env.get(v).value() == BoolDomain::True) return true;
        return false;
    }
    auto pollute_aloc(environment_type &env, const VersionedAbstractLocation &v)
        -> void
    {
        // TODO propagate
        env.set(v, BoolDomain::create_value(true));
    }
    auto clean_aloc(environment_type &env, const VersionedAbstractLocation &v)
        -> void
    {
        // TODO propagate
        env.set(v, BoolDomain::create_value(false));
    }
    auto do_nothing_transition(environment_type &env, const IRCode &c) -> void
    {
        return;
    }
    auto load_transition(environment_type &env, const IRCode &c) -> void
    {
        for (const auto &addr : mm_use(c))
        {
            if (aloc_polluted(env, addr))
            {
                pollute_aloc(env, c.outputs[0]); break;
            }
        }
    }
    auto store_transition(environment_type &env, const IRCode &c) -> void
    {
        if (aloc_polluted(env, c.inputs[1]))
        {
            for (const auto &addr : mm_def(c))
            {
                pollute_aloc(env, addr);
            }
        }
    }
    auto call_transition(environment_type &env, const IRCode &c) -> void {}
    auto unary_transition(environment_type &env, const IRCode &c) -> void
    {
        if (c.op == IROp::ASSIGN)
        {
            if (aloc_polluted(env, c.inputs[0]))
            {
                pollute_aloc(env, c.outputs[0]);
            }
        }
        else
        {
            clean_aloc(env, c.outputs[0]);
        }
    }
    auto binary_transition(environment_type &env, const IRCode &c) -> void
    {
        clean_aloc(env, c.outputs[0]);
    }
    auto ternary_transition(environment_type &env, const IRCode &c) -> void
    {
        clean_aloc(env, c.outputs[0]);
    }
    auto special_transition(environment_type &env, const IRCode &c) -> void
    {
        for (const auto &o : c.outputs) clean_aloc(env, o);
    }

    auto single_step_transition(environment_type &env, const IRCode &c) -> void
    {
        switch (c.op)
        {
        case IROp::MACHINE: do_nothing_transition(env, c); break;
        case IROp::LOAD: load_transition(env, c); break;
        case IROp::STORE: store_transition(env, c); break;
        case IROp::GOTO: do_nothing_transition(env, c); break;
        case IROp::CONDGOTO: do_nothing_transition(env, c); break;
        case IROp::CALL: call_transition(env, c); break;
        case IROp::TRAP: do_nothing_transition(env, c); break;
        case IROp::ASSIGN: unary_transition(env, c); break;
        case IROp::INEG: unary_transition(env, c); break;
        case IROp::NOT: unary_transition(env, c); break;
        case IROp::BNOT: unary_transition(env, c); break;
        case IROp::IADD: binary_transition(env, c); break;
        case IROp::ISUB: binary_transition(env, c); break;
        case IROp::IMUL: binary_transition(env, c); break;
        case IROp::ISDIV: binary_transition(env, c); break;
        case IROp::IUDIV: binary_transition(env, c); break;
        case IROp::ISREM: binary_transition(env, c); break;
        case IROp::IUREM: binary_transition(env, c); break;
        case IROp::AND: binary_transition(env, c); break;
        case IROp::BAND: binary_transition(env, c); break;
        case IROp::OR: binary_transition(env, c); break;
        case IROp::BOR: binary_transition(env, c); break;
        case IROp::XOR: binary_transition(env, c); break;
        case IROp::BXOR: binary_transition(env, c); break;
        case IROp::LSL: binary_transition(env, c); break;
        case IROp::LSR: binary_transition(env, c); break;
        case IROp::ASR: binary_transition(env, c); break;
        case IROp::CONCAT: binary_transition(env, c); break;
        case IROp::EQ: binary_transition(env, c); break;
        case IROp::NEQ: binary_transition(env, c); break;
        case IROp::ISLT: binary_transition(env, c); break;
        case IROp::ILT: binary_transition(env, c); break;
        case IROp::ISLEQ: binary_transition(env, c); break;
        case IROp::ILEQ: binary_transition(env, c); break;
        case IROp::ICARRY: binary_transition(env, c); break;
        case IROp::IADDOV: binary_transition(env, c); break;
        case IROp::ISUBOV: binary_transition(env, c); break;
        case IROp::IZEXT: unary_transition(env, c); break;
        case IROp::ISEXT: unary_transition(env, c); break;
        case IROp::SUBPART: ternary_transition(env, c); break;
        case IROp::RET: special_transition(env, c); break;
        case IROp::PHI: special_transition(env, c); break;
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
                for (const auto &o : call->outputs) clean_aloc(env_copy, o);
            }
        }
        for (const auto &code : e.end()->codes())
        {
            single_step_transition(env_copy, *code);
        }
        return env_copy;
    }
    virtual auto widening_point(const edge_type &v) const -> bool override
    {
        // no need for widening
        return false;
    }
    virtual auto widening(const environment_type &old_e,
                          const environment_type &new_e) const
        -> environment_type override
    {
        return environment_type::generalized_join({ old_e, new_e });
    }

  protected:
    Program &_program;
};
}  // namespace amber
#endif