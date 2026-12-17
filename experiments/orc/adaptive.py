"""Run from the repo root after q6_data.py, with MinGW on PATH."""
import csv
import itertools
import math
import os
from pathlib import Path
import re
from statistics import median
import subprocess

build = Path("build-win").resolve()
env = dict(os.environ, INKFUSE_BENCH="1")
env["PATH"] = str(build / "orc-probe/mingw64/bin") + os.pathsep + env["PATH"]
for flag in ["INKFUSE_DUMP_OBJECT", "INKFUSE_DUMP_LLVM", "INKFUSE_ADAPTIVE", "INKFUSE_COUNT_PREDICATES"]:
    env.pop(flag, None)
modes = ["default", "count", "adaptive"]
plan = modes + [m for order in itertools.permutations(modes) for m in order]
records = []
for data in ["repeat", "by_filter", "../test/tpch/testdata"]:
    small = data.startswith("..")
    runs = [(1, m) for m in (modes if small else plan)] + [(2, "adaptive")]
    commands = ["load " + data]
    for threads, mode in runs:
        commands.extend([f"threads {threads}", "predicates " + mode, "run q6 mode LLVM"])
    proc = subprocess.run([build / "inkfuse_runner.exe"], cwd=build, env=env,
                          input="\n".join(commands + ["exit", ""]), text=True,
                          capture_output=True, check=True, timeout=300)
    (build / (Path(data).name + "-adaptive.log")).write_text(proc.stdout + proc.stderr)
    bench = re.findall(r"revenue\s+([0-9.eE+-]+)\s+BENCH q6 LLVM ([\d.]+) ([\d.]+)", proc.stdout)
    traces = iter(line.split() for line in proc.stderr.splitlines() if line.startswith("ADAPT "))
    assert len(bench) == len(runs) and "failed" not in proc.stdout, proc.stdout[-500:]
    for i, ((threads, mode), (value, prep, run)) in enumerate(zip(runs, bench)):
        assert math.isclose(float(value), float(bench[0][0]), rel_tol=1e-10)
        choices = []
        if mode == "adaptive":
            choices = [next(traces) for _ in range(threads)]
            assert sum(int(c[4]) for c in choices) == (6005 if small else 3074560)
            for c in choices:
                if int(c[3]) < 18:
                    assert c[5] == "insufficient"
                else:
                    assert c[5] == ("default" if float(c[6]) <= float(c[7]) else "count")
        records.append([Path(data).name, threads, mode, int(i < 3 and not small),
                        float(prep)/1000, float(run)/1000, value,
                        "|".join(" ".join(c[2:]) for c in choices)])
    assert next(traces, None) is None
    if not small:
        for mode in modes:
            subset = [r for r in records if r[:4] == [data, 1, mode, 0]]
            print(data, mode, *[median(r[k] for r in subset) for k in (4, 5)],
                  median(r[4]+r[5] for r in subset), [r[-1] for r in subset], flush=True)
    print(records[-1], flush=True)
with (build / "adaptive.csv").open("w", newline="") as out:
    writer = csv.writer(out, lineterminator="\n")
    writer.writerow(["data", "threads", "mode", "warmup", "prepare_ms", "execute_ms",
                     "revenue", "worker blocks rows choice default_ns_row count_ns_row"])
    writer.writerows(records)
