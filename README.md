# Incremental Fusion

This repository contains InkFuse - a prototype database for an Incremental Fusion database combining code generation and vectorization.

As a research prototype, InkFuse is exclusively focused on showing how to build an Incremental Fusion engine. It does not contain 
components deemed essential for modern production databases like a SQL parser, optimizer or concurrency control mechanisms.

Rather, the interface to InkFuse are hand-crafted physical operator trees.

## Overview

The repository contains an Incremental Fusion runtime built from scratch.
As such, it does *not* support arbitrary relational operators at the moment. We only support some types of joins,
aggregations and expressions. However, this prototype is deemed sufficient to prove the feasibility of this novel
type of engine.

The repository is build to provide a clear overview of the concepts underpinning the runtime. We tried to write
well-documented and tested code which should allow everyone who is interested to take a peek under the hood and
see how such an engine can be constructed.

Let's take a look at the main directories:
- `algebra`: Traditional relational algebra operators, these are transformed into a suboperator IR.
  - `suboperators`: This is where the actual suboperators are located.
- `codegen`: Code generation stack providing the JIT infrastructure needed within `algebra`.
- `exec`: Code that takes a suboperator DAG and executes it.
- `interpreter`: Generates the InkFuse vectorized interpreter from the suboperators.
- `runtime`: Runtime structs like hash tables that can be accessed from within the generated code.
- `storage`: Backing storage engine containing relations of certain types. A table is effectively a collection of vectors containing raw data. This part of InkFuse probably received the least amount of love. It's all about being functional.

## Native Windows runner (MinGW-w64)

The Windows build targets the engine DLL and interactive runner. Use a
64-bit MSYS2 MINGW64 GCC toolchain, Ninja, CMake 3.20+ and gflags. In an
MSYS2 MINGW64 terminal the packages are:

    pacman -S --needed mingw-w64-x86_64-{gcc,cmake,ninja,gflags,xxhash}

CMake also accepts an existing xxhash.h via -DXXHASH_INCLUDE_DIR=... or
downloads the SHA-256 checked v0.8.1 header if none is installed.
In PowerShell, put the matching mingw64\bin on PATH and run from this repo:

    cmake -S . -B build-win -G Ninja -DCMAKE_BUILD_TYPE=Release
    cmake --build build-win --target inkfuse_runner --parallel 4
    ctest --test-dir build-win --output-on-failure
    .\build-win\inkfuse_runner.exe

Wait for "Fragments Loaded", then enter these commands one per line:

    load test/tpch/testdata
    run q6 mode Interpreted
    run q6 mode Compiled
    run q6 mode Hybrid
    run q6 mode ROF
    exit

The sample revenue is 77949.9186. The runner executes built-in plans, not
arbitrary SQL. Startup compiles the vectorized primitives. Keep the original
GCC installation available and libinkfuse.dll and libinkfuse.dll.a next to
the executable. Run from a writable build location (use an ASCII path).
Each run leaves generated C and DLL files in its own inkfuse-<pid>-<n>
directory beside the runner for inspection. These can be removed after exit.

The Windows backend uses GCC for both JIT modes, shares one runtime DLL,
leaves CPU placement to Windows and waits for cancelled compiler jobs.
Linux-specific runtime LTO, perf benchmarks and the Linux test harness
are not part of this target. Use the Windows smoke test above.

## Configuring Inkfuse 
Inkfuse comes with the following CMake settings that can be configured:
- `WITH_COVERAGE: Bool`: Should the build have coverage information attached? Default `OFF`.
- `JIT_CLANG_14: Bool`: Should the default `clang-14` be used to compile generated code? If `OFF`, then the compiler is read at runtime from the `CUSTOM_JIT` env variable. Default `ON`.

Inkfuse also listens to the following environment variables:
- `CUSTOM_JIT`: If `JIT_CLANG_14` is set to `OFF`, then this flag controls which C compiler to use.

## Contributing

If you want to learn more about modern code generating database engines, feel free to contribute. Some ideas:
- Better runtime adaptivity, i.e. smarter fusing of operators in pipelines or taking a look at operator reordering. 
- Adding new operators. You can start simple with some expression to see how the fragment generation works. If you want something more challenging, maybe try to implement a new aggregation function or data type.

Feel free to reach out to the maintainers of this repository if you want to know where to get started.

However, if you want to contribute to open source in a way which serves the overall community, we recommend you try
your luck with one of the amazing full-blown open-source database systems out there. Examples might be NoisePage (JIT Compiled),
ClickHouse (Vectorized) or DuckDB (Vectorized).

## Experimental LLVM 21 backend on MinGW64

After installing the Windows build prerequisites above, from the repository root
in PowerShell (Python 3.14 for zstd, x64 MinGW GCC 15):

    New-Item -Force -ItemType Directory build-win/orc-probe | Out-Null
    Push-Location build-win/orc-probe
    python ../../experiments/orc/fetch.py
    Pop-Location
    cmake -S . -B build-win -G Ninja -DCMAKE_BUILD_TYPE=Release "-DINKFUSE_LLVM_ROOT=$pwd/build-win/orc-probe/mingw64"
    cmake --build build-win -j 4
    ctest --test-dir build-win --output-on-failure
    .\experiments\orc\run.ps1

Enter these runner commands:

    load test/tpch/testdata
    run q6 mode LLVM
    threads 2
    run q6 mode LLVM
    exit

Set $env:INKFUSE_DUMP_LLVM=1 before starting to print LLVM IR to stderr.
The existing GCC fragment startup still runs. The new mode lowers fused
pipelines directly to LLVM IR, verifies them, promotes local slots to SSA
and uses one synchronous LLJIT per pipeline. No cross-query caching,
background cancellation or LLVM Hybrid backend yet. Q1, Q3, Q5 and Q6 are the validated
subset. See experiments/orc/RESULTS.md for the GCC comparison. Unsupported operations or runtime calls can raise errors.
The launcher adds the LLVM DLL directory to PATH only for this session.
To disable LLVM, configure with -DINKFUSE_LLVM_ROOT= and rebuild.

The original probes can also be run independently after building the engine:

    Push-Location build-win/orc-probe
    $env:PATH = "$pwd/mingw64/bin;$pwd/..;$env:PATH"
    g++ -std=c++20 -DNDEBUG -Imingw64/include ../../experiments/orc/probe.cpp mingw64/bin/libLLVM-21.dll -o probe.exe
    g++ -std=c++20 -DNDEBUG -Imingw64/include ../../experiments/orc/callback.cpp ../libinkfuse.dll.a mingw64/bin/libLLVM-21.dll -o callback.exe
    .\probe.exe
    .\callback.exe
    Pop-Location

Expected results are x=42 and equal=1. The callback uses the real hash8
export. The fetch script verifies the pinned MSYS2 packages by SHA-256
and extracts only local build dependencies. No system installation is needed
for LLVM.
