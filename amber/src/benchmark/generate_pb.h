#ifndef AMBER_ANALYSIS_BENCHMARK_GENERATE_PB_H
#define AMBER_ANALYSIS_BENCHMARK_GENERATE_PB_H

#include "../representation/program.h"
#include "pang2022blocks.pb.h"
#include <iostream>
#include <fstream>
namespace amber
{
auto generate_pang2022_pb(const Program &program,
                          const std::string &output_dir,
                          long long time)
{
    GOOGLE_PROTOBUF_VERIFY_VERSION;
    for (const auto &space : program.spaces())
    {
        std::string name = output_dir + "/BlockAmber_"
                           + space->image->path.substr(
                               space->image->path.find_last_of('/') + 1)
                           + ".pb";

        blocks::module m;
        for (const auto &f : space->functions())
        {
            blocks::Function *func = m.add_fuc();
            func->set_va(f->entry_point);
            std::unordered_map<std::uint64_t, std::unordered_set<std::uint64_t>>
                instrs;
            for (const auto &v : f->micro_cfg.vertices())
            {
                if (v->micro_codes.empty()) continue;
                for (const auto &c : v->micro_codes)
                {
                    if (instrs.contains(c->instr->address)) continue;
                    bool inlined = false;
                    for (const auto &of : space->functions())
                    {
                        if (f == of) continue;
                        if (of->contains_instruction(c->instr->address)
                            && of->can_inline)
                        {
                            inlined = true;
                            break;
                        }
                    }
                    if (!inlined)
                        instrs.insert(std::make_pair(
                            c->instr->address,
                            std::unordered_set<std::uint64_t>()));
                }
                std::uint64_t terminator =
                    v->micro_codes.back()->instr->address;
                for (const auto &succ : f->micro_cfg.succs(v))
                {
                    if (succ->micro_codes.empty()) continue;
                    std::uint64_t succ_addr =
                        succ->micro_codes.front()->instr->address;
                    if (terminator != succ_addr)
                        instrs[terminator].insert(succ_addr);
                }
            }
            for (const auto &instr : instrs)
            {
                blocks::BasicBlock *bb = func->add_bb();
                bb->set_va(instr.first);
                bb->set_parent(f->entry_point);
                blocks::Instruction *i = bb->add_instructions();
                i->set_va(instr.first);
                for (const auto &s : instr.second)
                {
                    blocks::Child *c = bb->add_child();
                    c->set_va(s);
                }
            }
        }

        std::ofstream pb(name, std::ios::trunc | std::ios::binary);
        if (!m.SerializeToOstream(&pb)) throw RuntimeError("bad file");
    }
}
}  // namespace amber
#endif