# Fused backend comparison on Windows x64

Run from the root after following the LLVM build instructions in README.md.
Use Python 3.14 with assertions enabled. Run python experiments/orc/compare.py 512 3.
The script writes build-win/measure.csv and measure.log. The checked-in
measure.csv is a snapshot from the Core Ultra 5 125H, Release, one worker,
GCC 15.2 (-O2 -march=native) and LLVM 21.1.8 (default O2 pipeline, LLJIT).
The input repeats the 6005 sample lineitem rows 512 times, leaving all other
tables intact. This is a synthetic operator workload with duplicate keys
and repeated selectivity, not a TPC-H scale factor or a compliance run.

One warmup per backend per query precedes three GCC/LLVM/LLVM/GCC rounds.
Each run recompiles. Medians in ms over six measured runs per cell:

| Query | GCC prepare | LLVM prepare | GCC execute | LLVM execute |
|---|---:|---:|---:|---:|
| Q6 | 1715.981 | 17.017 | 12.388 | 23.157 |
| Q1 | 1951.059 | 26.664 | 53.585 | 51.170 |
| Q3 | 3630.728 | 40.878 | 26.972 | 23.300 |
| Q5 | 5422.746 | 60.989 | 36.727 | 34.097 |

INKFUSE_BENCH=1 serializes pipeline compilation on both paths. Preparation
includes executor preparation, lowering, compilation, linking and symbol lookup.
GCC includes process and file overhead. LLVM uses a fresh LLJIT per pipeline.
Execution includes pipeline state setup, workers, runtime tasks and producing
the small result. Startup fragment generation, data load, query construction
and final teardown are outside both windows. Normal GCC execution overlaps
compilation, so this does not measure default latency or pure compiler CPU.
The driver checks expected row counts and sorted output against the first GCC
run with numeric tolerances. All 56 runs matched. This is a differential check,
not an independent SQL oracle. Execution samples vary, especially Q1 and Q5.
Q6 execution ranges do not overlap; profile the generated loops before
attributing this to a particular optimization.

## Q6 predicate experiment

Run from the repository root after the LLVM build. Python 3.14 and MinGW
objdump are used. Data generation writes two 362 MB lineitem files.

    python experiments/orc/q6_data.py
    python experiments/orc/predicates.py repeat
    python experiments/orc/predicates.py by_filter
    python experiments/orc/disassemble.py

Each measurement overwrites build-win/predicate.csv and predicate.log.
Snapshots are q6-original.csv and q6-grouped.csv. Disassembly in build-win
comes from the linked GCC DLL and LLVM COFF objects just before ORC linking.
See gcc.asm, llvm.asm and count.asm for the first pipeline. Object dumping
is opt-in via INKFUSE_DUMP_OBJECT and writes in the working directory.
Use only in a dedicated build directory since query names repeat across runs.

Count is an optional post-O2 rewrite on existing i1 AND trees with at least
three leaves. It sums zero-extended predicates and compares to the number
of leaves. No fast math or alignment changes. Set INKFUSE_COUNT_PREDICATES=1
to enable, unset to disable. The bench-only predicates command toggles it.
GCC uses scalar FMA. Both LLVM loops use separate scalar multiply and add.
Excluding loop control we see 2, 4 and 1 conditional jumps respectively.

Each input has the same 6005 rows repeated 512 times. A stable sort within
each block groups rows by four predicate outcomes, preserving the relative
order of qualifying rows. Quantity passes 2781 times and the conjunction
116 times per block. Quantity outcome transitions across one cyclic block
drop from 3008 to 2. One warmup per mode then all six permutations of
the three modes, single worker, one process per input. All 42 results
matched at displayed precision. Median execution ms:

| Row order | GCC | LLVM | LLVM Count |
|---|---:|---:|---:|
| Original | 15.062 | 26.740 | 13.489 |
| Grouped | 8.637 | 5.054 | 8.779 |

The ranking reverses with row order. Early exits avoid column reads but
their cost depends on predictability. No hardware counters were collected.
Branch misses, instruction scheduling and memory effects are not isolated.
Sorting is an experimental control, excluded from timings. Do not enable
Count globally based on the original input alone.

## Online choice between two LLVM kernels (Windows)

Run from the repo root with the LLVM build and MinGW on PATH.

    python experiments/orc/q6_data.py
    python experiments/orc/adaptive.py

Raw runs are in [adaptive.csv](adaptive.csv). The script writes fresh results
under build-win. To inspect one decision in PowerShell, run

    $env:INKFUSE_BENCH = "1"
    @("load build-win/repeat","threads 1","predicates adaptive","run q6 mode LLVM","exit") | .\experiments\orc\run.ps1

The experimental switch INKFUSE_ADAPTIVE=1 also works directly in LLVM mode.
Unset it to disable. The runner's predicates default/count/adaptive commands
are mutually exclusive in benchmark mode. Default remains unchanged.

Clone execute after O2 in the same ORC module. Keep execute_count only if
the eager conjunction rewrite applied. Both entries use the same operator
state and source cursor. Each worker warms one block per entry then measures
eight pairs in alternating order (AB BA repeated four times). Only kernel
time divided by actual input rows contributes to each median. Ties favor
default. After block 18 the winner runs without timers. No block is replayed
or discarded. Short scans finish with insufficient evidence. Decisions are
local to one pipeline, worker and execution. ADAPT reports pipeline, worker,
nonempty blocks, rows, choice and both medians in ns/row on stderr.

Q6 single-worker medians in ms, one warmup per mode then six permutations.
Total is the median of per-run prepare + execute. Execution includes reporting
for adaptive. Data loading and runner startup are excluded.

| Order | Mode | Prepare | Execute | Total | Adaptive choice |
|---|---|---:|---:|---:|---|
| Original | Default | 21.647 | 30.993 | 53.076 | |
| Original | Count | 21.150 | 12.900 | 34.882 | |
| Original | Adaptive | 26.226 | 13.208 | 39.937 | Count 6/6 |
| Grouped | Default | 21.209 | 6.578 | 27.755 | |
| Grouped | Count | 21.135 | 11.520 | 32.325 | |
| Grouped | Adaptive | 26.786 | 7.372 | 33.356 | Default 6/6 |

18 of 6005 blocks (0.30%) include warmup. Both workers also chose the
same winner in one two-worker check per large input. The 6005-row control
finished in 12 blocks. Across 48 runs revenue matched each input's default
within relative tolerance 1e-10. Adaptive row totals matched input sizes.

The prefix was representative for these repeated inputs. Different blocks
can have different selectivity, and later distribution changes go undetected.
Windows scheduling and code layout also affect timings. Execution differences
include noise and cannot isolate sampling overhead. Dual compilation cost
outweighs any benefit on grouped input versus default. Evaluate cached reuse
and changing distributions before enabling this outside experiments.
