cmake_minimum_required (VERSION 3.20)
project (AMBER-ANALYSIS)
set(CMAKE_CXX_STANDARD 20)
include(GNUInstallDirs)
set(CMAKE_EXPORT_COMPILE_COMMANDS on)

find_package(Boost REQUIRED)
find_package(Z3 CONFIG REQUIRED)
find_package(Protobuf REQUIRED)

add_subdirectory(./thirdparty/sleigh)

add_executable(amber-analysis)

if (MSVC)
    target_compile_options(amber-analysis PRIVATE /bigobj)
endif()

target_sources(amber-analysis
	PRIVATE
	src/analysis/cfg_recovery/arch_hints.cpp
	src/analysis/cfg_recovery/lib_hints.cpp
	src/analysis/cfg_recovery/procedure_recovery.cpp
	src/benchmark/pang2022blocks.pb.cc
	src/binary_image/binary_image.cpp
	src/binary_image/elf_binary_image.cpp
	src/binary_image/raw_binary_image.cpp
	src/disassembler/sleigh_disassembler.cpp
	src/representation/abstract_location.cpp
	src/representation/expression.cpp
	src/representation/ir.cpp
	src/representation/micro_code.cpp
	src/main.cpp)

target_include_directories(amber-analysis PUBLIC ./thirdparty ${Boost_INCLUDE_DIRS} ${Z3_CXX_INCLUDE_DIRS} ${Protobuf_INCLUDE_DIRS})
target_link_libraries(amber-analysis PUBLIC sleigh ${Z3_LIBRARIES} ${Protobuf_LIBRARIES})

