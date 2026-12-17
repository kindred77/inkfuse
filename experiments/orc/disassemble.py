"""Collect disassembly separately to avoid timing file writes."""
import os
from pathlib import Path
import subprocess

build=Path("build-win").resolve()
env=dict(os.environ,INKFUSE_BENCH="1",INKFUSE_DUMP_OBJECT="1",INKFUSE_DUMP_LLVM="1")
env["PATH"]=str(build/"orc-probe/mingw64/bin")+os.pathsep+env["PATH"]
proc=subprocess.Popen([build/"inkfuse_runner.exe"],cwd=build,env=env,stdin=subprocess.PIPE,
                      stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True)
out,ir=proc.communicate("""load ../test/tpch/testdata
run q6 mode Compiled
predicates default
run q6 mode LLVM
predicates count
run q6 mode LLVM
exit
""")
if proc.returncode or out.count("77949.9186")!=3:
    raise RuntimeError(out+ir)
(build/"q6.ll.txt").write_text(ir)
gcc=max(build.glob(f"inkfuse-{proc.pid}-*/q6_0_pipe_0.c.dll"),key=lambda p:p.stat().st_mtime)
for name,path in [("gcc",gcc),("llvm",build/"q6_1_pipe_0.obj"),("count",build/"q6_2_pipe_0.obj")]:
    text=subprocess.check_output(["objdump","-dr","-Mintel","--no-show-raw-insn","--disassemble=execute",path],text=True)
    (build/f"{name}.asm").write_text(text[text.index("<execute>:"):])
