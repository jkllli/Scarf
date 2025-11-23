#include "binary_image/raw_binary_image.h"
#include "binary_image/elf_binary_image.h"
#include "disassembler/sleigh_disassembler.h"
#include "representation/program.h"
#include "environment/hash_table_environment.h"
#include "analysis/cfg_recovery/cfg_recovery.h"
#include <iostream>
#include <filesystem>
#include "error_handling.h"
#include "domain/product_domain.h"
#include "domain/bool_domain.h"
#include "utility/stopwatch.h"
#include "utility/multiplex_stream.h"
#include "benchmark/generate_result.h"
#include "benchmark/generate_pb.h"
//#include "analyze_peripheral.h"

using namespace amber;

int main(int argc, char *argv[])
{
    if (argc < 4) return -1;
    std::string sla_path    = argv[1];
    std::string bin_path    = argv[2];
    std::string output_path = argv[3];
    std::string bin_name = bin_path.substr(bin_path.find_last_of('/') + 1);
    std::ofstream log_file_os(output_path + "/" + bin_name + ".log");
    MultiplexOStream log_os;
    log_os.attach(log_file_os);
    log_os.attach(std::cout);
    /*ELFBinaryImage bin(
        "E:/projects/exp/"
        "frdmkw41z_driver_examples_lpuart_interrupt_transfer_rel.axf");*/
    RawBinaryImage bin(bin_path, 0, Architecture::ARM, Endianness::Little);
    /* ELFBinaryImage bin(bin_path); */
    SleighDisassembler disas(sla_path);
    Program program(bin.arch, bin.endian, OperatingSystem::Unknown, &disas);
    program.add_space(&bin);
    Stopwatch stopwatch;
    CFGRecovery cfg_recovery(log_os, program);
    stopwatch.start();
    /* for (const auto &entry : bin.toplevel_functions())
        cfg_recovery.add_entry(program.space(0), entry);
    for (const auto &f : bin.dynamic_functions())
    {
        cfg_recovery.add_intrinsic_function(
            program.space(0), f.first, f.second);
    } */
    for (std::size_t i = 0x4; i <= 0xbc; i += 4)
    {
        auto entry = bin.get_address_at(i);
        if (entry == 0) continue;
        cfg_recovery.add_entry(program.space(0), entry);
    }
    cfg_recovery.recover();

    auto time = stopwatch.tick().count();
    generate_result(program, output_path, time);
    //generate_pang2022_pb(program, output_path, time);
    return 0;
}