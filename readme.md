# Scarf Project

This repository contains the source code and evaluation scripts for Scarf.

Note: The source code and directory structures currently use the internal codename Amber. Please refer to `amber/` or `amber-data/` paths where applicable.

## Prerequisites & Dependencies

Scarf relies on several third-party libraries. Core dependencies are vendorized (included in version control) to ensure stability, while external dependencies are provided as confirmed working snapshots in the `dependencies` directory (unless otherwise specified, specific versions are not strictly enforced).

### Core Dependencies

- [Ghidra](https://github.com/NationalSecurityAgency/ghidra)(10.1.5)
  - Scarf relies on two components: `sleigh` and `sla`.
  - Locations:
    - `sleigh` source: `amber/thirdparty/sleigh` (Corresponds to `Ghidra/Features/Decompiler/src/decompile/cpp`).
    - `sla` definitions: `amber-data/sla` (Corresponds to Ghidra/Processors).
  - Note: These two components must match versions. If upgrading, ensure both are replaced simultaneously.
  - Supported Architectures: To minimize repository size, only `arm` related `sla` files are currently included. Other processor specifications must be added manually if needed.

### External Dependencies

These can generally be installed via your system's package manager:

- Boost
- Z3 Theorem Prover
- Protobuf (3.21.12)
  - Important: The `x86-sok` benchmark relies on this specific version (see `amber/benchmark/pang2022blocks.proto`). Please ensure the `protoc` compiler used to generate the C++ code for this file matches the linked Protobuf library version.

### Building

Scarf requires a C++20 compliant compiler. The build system supports `MSVC`, `GCC`, and `Clang/LLVM` toolchains.

To build the project:
```shell
./run.sh -b
```

## Evaluation & Experiments

pang2022 Dataset (x86-sok)
We have integrated the x86-sok benchmark for evaluation. To adapt it to our tooling and reduce the repository footprint, the following changes were made to the [original repository](https://github.com/junxzm1990/x86-sok):
- Removed `x86-sok/testsuite` and `x86-sok/artifact_eval/XDAInstTest`.
- Compressed `x86-sok/gt`.

### 1.Setup Dependencies

Please refer to `x86-sok/requirements.txt` for Python dependencies required by the benchmark scripts.

### 2.Dataset Preparation

The `pang2022` dataset is too large to host here and is distributed separately.

1. Download the dataset from the official x86-sok repository.
2. Deploy the dataset into the `x86-sok` directory.
3. Copy Raw Binaries: You must copy the raw executable files to the `amber-data` directory for the scripts to access them.
   - Example (ARM32): Copy all folders from `x86-sok/artifact_eval/table_7/testsuite/arm32_executables` to `amber-data/arm32`.

### 3.Running the Evaluation

Execute the following command to run the experiments:

```shell
# Run only (assuming build is complete)
./run.sh -r -c -o

# Build and Run combined
./run.sh -b -r -c -o
```

## Troubleshooting / FAQ

Q: Compilation fails with "undefined symbol" errors related to sleigh.
A: This is usually due to namespace pollution. Ghidra's source code often includes `using namespace std`; within header files. To fix this, identify the source file causing the error and move the `#include` for the specific Ghidra header to the very end of the include list.
