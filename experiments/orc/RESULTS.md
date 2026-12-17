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
