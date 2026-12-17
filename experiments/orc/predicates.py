"""Compare the two LLVM lowerings with GCC in one InkFuse process."""
import csv
import itertools
import math
import os
from pathlib import Path
import re
import statistics
import subprocess
import sys

build = Path("build-win").resolve()
data = sys.argv[1] if len(sys.argv)>1 else "repeat"
env = dict(os.environ, INKFUSE_BENCH="1")
env["PATH"] = str(build/"orc-probe/mingw64/bin") + os.pathsep + env["PATH"]
for flag in ["INKFUSE_DUMP_OBJECT","INKFUSE_DUMP_LLVM","INKFUSE_COUNT_PREDICATES"]:
    env.pop(flag,None)
modes = ["GCC","LLVM","Count"]
plan = modes + [m for order in itertools.permutations(modes) for m in order]
commands = ["load "+data,"threads 1"]
for mode in plan:
    commands += ["predicates "+("count" if mode=="Count" else "default"),
                 "run q6 mode "+("Compiled" if mode=="GCC" else "LLVM")]
proc = subprocess.run([build/"inkfuse_runner.exe"],cwd=build,env=env,
    input="\n".join(commands+["exit",""]),text=True,capture_output=True,timeout=300,check=True)
(build/"predicate.log").write_text(proc.stdout+proc.stderr)
matches=re.findall(r"revenue\s+([0-9.eE+-]+)\s+BENCH q6 (\w+) ([\d.]+) ([\d.]+)",proc.stdout)
if len(matches)!=len(plan) or "failed" in proc.stdout:
    raise RuntimeError(proc.stdout[-1000:])
samples = []
for i,(mode,(value,backend,prep,run)) in enumerate(zip(plan,matches)):
    if backend!=("GCC" if mode=="GCC" else "LLVM") or not math.isclose(float(value),float(matches[0][0]),rel_tol=1e-10):
        raise RuntimeError(matches)
    samples.append((mode,float(prep)/1000,float(run)/1000,value,int(i<3)))
with (build/"predicate.csv").open("w",newline="") as f:
    w=csv.writer(f)
    w.writerow(["mode","prepare_ms","execute_ms","revenue","warmup"])
    w.writerows(samples)
for mode in modes:
    s=[row for row in samples[3:] if row[0]==mode]
    print(mode,statistics.median(r[1] for r in s),statistics.median(r[2] for r in s),[round(r[2],2) for r in s])
