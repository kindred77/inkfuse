"""Build Q6 controls from the same rows, varying only their order."""
from pathlib import Path
from collections import Counter

def flags(row):
    f=row.split(b"|")
    return (float(f[4]) < 24, float(f[6]) >= .04999,
            float(f[6]) <= .07001, b"1994-01-01" <= f[10] < b"1995-01-01")

for name in ("repeat","by_filter"):
    out=Path("build-win")/name
    out.mkdir(exist_ok=True)
    for src in Path("test/tpch/testdata").glob("*.tbl"):
        rows=src.read_bytes().splitlines(keepends=True)
        copies=1
        if src.name=="lineitem.tbl":
            copies=512
            if not rows[-1].endswith(b"\n"):
                rows[-1]+=b"\n"
            if name=="by_filter":
                rows.sort(key=flags)
            keys=list(map(flags,rows))
            print(name,len(rows),sum(k[0] for k in keys),sum(map(all,keys)),
                  sum(x[0]!=y[0] for x,y in zip(keys,keys[1:]+keys[:1])))
        block=b"".join(rows)
        with (out/src.name).open("wb") as dst:
            for _ in range(copies):
                dst.write(block)
