#!/usr/bin/env python3
"""For each candidate lowering in minmax.ll, report whether `opt -O3`
vectorizes the reduction on several targets."""
import os
import re
import subprocess
from pathlib import Path

HERE = Path(__file__).resolve().parent
OPT = "opt" + os.environ.get("LLVM_SUFFIX", "-23")
TARGETS = [
    ("x86-64 AVX2", ["-mtriple=x86_64-pc-linux-gnu", "-mcpu=haswell"]),
    ("x86-64 AVX-512", ["-mtriple=x86_64-pc-linux-gnu", "-mcpu=skylake-avx512"]),
    ("AArch64 NEON", ["-mtriple=aarch64-linux-gnu", "-mcpu=generic"]),
    ("AArch64 SVE", ["-mtriple=aarch64-linux-gnu", "-mcpu=neoverse-v1"]),
]

results = {}
names = []
for label, flags in TARGETS:
    ir = subprocess.run([OPT, "-O3", "-S", *flags, str(HERE / "minmax.ll"), "-o", "-"],
                        check=True, text=True, capture_output=True).stdout
    for m in re.finditer(r"^define [^@]*@(\w+)\(.*?^}", ir, re.S | re.M):
        name, body = m.group(1), m.group(0)
        if name not in names:
            names.append(name)
        results[(name, label)] = bool(re.search(r"<(vscale x )?\d+ x double>", body))

print("| lowering | " + " | ".join(t[0] for t in TARGETS) + " |")
print("|---|" + "---|" * len(TARGETS))
for n in names:
    print(f"| `{n}` | " + " | ".join("oui" if results[(n, t[0])] else "non" for t in TARGETS) + " |")
