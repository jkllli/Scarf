#ifndef AMBER_ANALYSIS_CFG_RECOVERY_INTRINSIC_RETURN_ANALYSIS_H
#define AMBER_ANALYSIS_CFG_RECOVERY_INTRINSIC_RETURN_ANALYSIS_H

#include "../../representation/program.h"
#include "../../binary_image/binary_image.h"
#include "../expression_analysis.h"

namespace amber::cfg_recovery
{
// fxxk error()
class IntrinsicReturnAnalysis
{
  public:
    IntrinsicReturnAnalysis(std::ostream &log,
                            MicroCFG::Vertex *callsite_bb,
                            Function *callee)
        : _log(log),
          _program(
              *callsite_bb->micro_codes.back()->instr->func->space->program),
          _caller(callsite_bb->micro_codes.back()->instr->func),
          _callsite_bb(callsite_bb),
          _callsite(callsite_bb->micro_codes.back()),
          _callee(callee)
    {}

  private:
    auto get_path(MicroCFG::Vertex *v) -> std::vector<MicroCFG::Vertex *>
    {
        std::vector<MicroCFG::Vertex *> simple_path;
        simple_path.push_back(v);
        while (true)
        {
            MicroCFG::Vertex *v = simple_path.back();
            if (_caller->micro_cfg.pred_count(v) != 1)
                break;
            else
            {
                simple_path.push_back(_caller->micro_cfg.preds(v).front());
            }
        }
        return simple_path;
    }
    auto find_def(const std::vector<MicroCFG::Vertex *> &path,
                  const AbstractLocation *loc) -> std::optional<std::uint64_t>
    {
        if (loc->space == AbstractAddressSpace::Constant) return loc->addr();

        for (const auto &v : path)
        {
            for (int i = v->micro_codes.size() - 1; i >= 0; --i)
            {
                MicroCode *code = v->micro_codes[i];
                if (code->op == MicroOp::G_COPY && code->operands[0] == loc
                    && code->operands[1]->space
                           == AbstractAddressSpace::Constant)
                {
                    return code->operands[1]->addr();
                }
                else if (code->op == MicroOp::G_COPY
                         && code->operands[0] == loc)
                {
                    loc = code->operands[1];
                }
                if (code->operands.size() > 0 && code->operands[0] == loc)
                    return std::
                        nullopt;  // operands[0] is the output, though this is inaccurate, but enough
            }
        }
        return std::nullopt;
    }
    auto fk_error() -> bool
    {
        if (_program.arch == Architecture::ARM)
        {
            auto path                  = get_path(_callsite_bb);
            const AbstractLocation *r0 = nullptr;
            for (const auto &p : _callee->parameters)
            {
                if (p->mnemonic == "r0")
                {
                    r0 = p;
                    break;
                }
            }
            if (r0)
            {
                auto def = find_def(path, r0);
                if (def.has_value())
                {
                    return *def != 0;
                }
                else
                {
                    // FIXME: fuck error in gcc O2 coreutils/runcon 0x9454
                    // we can't get it def?
                    return true;
                }
            }
        }

        return _callee->not_return;
    }

  public:
    auto analyze() -> bool
    {
        if (_callee->intrinsic && _callee->name == "error")
        {
            return fk_error();
        }
        else
            return _callee->not_return;
    }

  private:
    std::ostream &_log;
    Program &_program;
    Function *_caller;
    MicroCFG::Vertex *_callsite_bb;
    MicroCode *_callsite;
    Function *_callee;
};
}  // namespace amber::cfg_recovery
#endif