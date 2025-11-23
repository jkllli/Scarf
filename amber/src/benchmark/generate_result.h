#ifndef AMBER_ANALYSIS_BENCHMARK_GENERATE_RESULT_H
#define AMBER_ANALYSIS_BENCHMARK_GENERATE_RESULT_H

#include "../representation/program.h"
#include <iostream>
#include <fstream>
namespace amber
{
auto generate_result(const Program &program,
                     const std::string &output_dir,
                     long long time)
{
    for (const auto &space : program.spaces())
    {
        std::string prefix = output_dir + "/"
                             + space->image->path.substr(
                                 space->image->path.find_last_of('/') + 1)
                             + "_";
        std::ofstream raw_cfg_os(prefix + "raw_cfgs.log");
        std::ofstream cfg_os(prefix + "cfgs.log");
        std::ofstream cg_os(prefix + "cg.log");
        std::ofstream summary_os(prefix + "summary.log");
        summary_os << std::dec << "Currently found: " << space->function_count()
                   << " function(s). Used time: " << time << "s\n";
        for (const auto &f : space->functions())
        {
            f->dump_summary(summary_os);
            f->dump_micro_cfg(raw_cfg_os);
            f->dump_cfg(cfg_os);
        }
        cg_os << program.call_graph;
    }
}
}  // namespace amber
#endif