"""Run from repository root after building with INKFUSE_LLVM_ROOT."""
import csv
import math
import os
from pathlib import Path
import statistics
import subprocess
import sys

copies = int(sys.argv[1]) if len(sys.argv)>1 else 512
cycles = int(sys.argv[2]) if len(sys.argv)>2 else 3
build = Path("build-win")
data = build / "repeat"
data.mkdir(exist_ok=True)
for src in Path("test/tpch/testdata").glob("*.tbl"):
    raw = src.read_bytes()
    if not raw.endswith(b"\n"):
        raw += b"\n"
    with (data/src.name).open("wb") as f:
        for _ in range(copies if src.name=="lineitem.tbl" else 1):
            f.write(raw)
env = dict(os.environ, INKFUSE_BENCH="1")
env["PATH"] = str((build/"orc-probe/mingw64/bin").resolve()) + os.pathsep + env["PATH"]
env.pop("INKFUSE_DUMP_LLVM",None)
queries = ["q6","q1","q3","q5"]
plans = [(q,mode) for q in queries for mode in "GL"+"GLLG"*cycles]
commands = [f"load {data.as_posix()}", "threads 1"]
for q,mode in plans:
    commands.append(f"run {q} mode "+("LLVM" if mode=="L" else "Compiled"))
commands.append("exit")
proc = subprocess.run([build/"inkfuse_runner.exe"],env=env,input="\n".join(commands)+"\n",
                      text=True,stdout=subprocess.PIPE,timeout=600)
(build/"measure.log").write_text(proc.stdout)
proc.check_returncode()
def equal(a,b):
    try:
        return math.isclose(float(a),float(b),rel_tol=1e-9,abs_tol=1e-8)
    except ValueError:
        return a==b
rows, results, records = [], {}, []
for line in proc.stdout.splitlines():
    if "failed" in line.lower():
        raise RuntimeError(line)
    if line.startswith("BENCH "):
        _,q,backend,compile_us,exec_us = line.split()
        assert (q,backend[0])==plans[len(records)]
        assert len(rows)==dict(q1=4,q3=8,q5=1,q6=1)[q],rows
        actual = sorted(rows)
        for a,b in zip(actual,results.setdefault(q,actual),strict=True):
            assert all(equal(x,y) for x,y in zip(a,b,strict=True)),(a,b)
        rows=[]
        records.append((q,backend,float(compile_us)/1000,float(exec_us)/1000))
    elif line and (line[0].isdigit() or line.startswith(("A,","N,","R,","JAPAN,"))):
        rows.append(line.split(","))
assert len(records)==len(plans)
with (build/"measure.csv").open("w",newline="") as f:
    w=csv.writer(f)
    w.writerow(["query","backend","prepare_ms","execute_ms","warmup"])
    for i,r in enumerate(records):
        w.writerow([*r,int(i%(2+4*cycles)<2)])
for q in queries:
    for mode in ["GCC","LLVM"]:
        samples=[r[2:] for r in records if r[:2]==(q,mode)][1:]
        print(q,mode,*(round(statistics.median(col),3) for col in zip(*samples)))
