#!/usr/bin/env python3
"""Writes asm/: the kernels compiled here, for a machine that has no LLVM 23.

Run on the development machine after a change of `sverdc`; what it writes is
committed. `run.sh` only assembles and links it.
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
KERNELS = HERE.parent / "kernels"
ASM = HERE / "asm"
SVERDC = os.environ.get("SVERDC", str(HERE.parents[1] / "build" / "sverdc"))

# flavour: (-march, vector width, doubles in a vector, what it may use).
# LLVM prefers 256-bit vectors for `x86-64-v4` and 512-bit ones for
# `znver4`, whose code is checked to be plain AVX-512 (see `check`).
FLAVOURS = {
    "avx2": ("x86-64-v3", 256, 4, "x86-64-v3"),
    "avx512-256": ("x86-64-v4", 256, 4, "x86-64-v4"),
    "avx512-512": ("znver4", 512, 8, "x86-64-v4"),
}
# The tiles tried: iterations of the k loop by bytes of the i loop.
TILES = ["32x2048", "64x1024", "64x2048", "64x4096", "64x8192",
         "128x2048", "128x4096", "256x2048", "256x4096"]
# What the machine is sure to have: the C library and its vector functions.
ALLOWED = re.compile(r"^(mem(cpy|set|move)|free|aligned_alloc|exp|sqrt|"
                     r"_ZGV\w+_exp|_GLOBAL_OFFSET_TABLE_)$")


def run(cmd):
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode != 0:
        sys.exit(f"{' '.join(map(str, cmd))}\n{r.stderr}")
    return r.stdout


def clean(path):
    """Drops what an assembler older than LLVM 23 does not know, and which
    changes nothing but the padding of functions."""
    text = path.read_text()
    text = re.sub(r"^\s*\.prefalign\b.*$", "\t.p2align\t4", text, flags=re.M)
    text = re.sub(r"^\s*\.(addrsig|addrsig_sym|ident)\b.*\n", "", text,
                  flags=re.M)
    path.write_text(text)


def check(path, cpu):
    """The code must run on every machine of the flavour, and call nothing
    but the C library."""
    with tempfile.NamedTemporaryFile(suffix=".o") as obj:
        run(["llvm-mc-23", "-triple=x86_64-linux-gnu", f"-mcpu={cpu}",
             "-filetype=obj", str(path), "-o", obj.name])
        for line in run(["llvm-nm-23", "-u", obj.name]).splitlines():
            name = line.split()[-1]
            if not ALLOWED.match(name):
                sys.exit(f"{path}: calls {name}")


def main():
    shutil.rmtree(ASM, ignore_errors=True)
    for flavour, (march, width, vw, cpu) in FLAVOURS.items():
        out = ASM / flavour
        out.mkdir(parents=True)
        arch = f"-march={march}"
        prefer = f"-mprefer-vector-width={width}"
        clang = ["clang++-23", "-O3", arch, prefer, "-fopenmp-simd",
                 "-fno-math-errno", "-fveclib=libmvec", "-fno-addrsig",
                 "-fno-asynchronous-unwind-tables", "-fno-exceptions", "-S"]
        sverd = [SVERDC, "-O3", arch, "-fveclib=libmvec", "-S"]
        with tempfile.TemporaryDirectory() as mod:
            gfortran = ["gfortran", "-O3", arch, prefer, "-fPIC",
                        "-fcf-protection=none",
                        "-fno-asynchronous-unwind-tables", "-J", mod, "-S"]
            flang = ["flang-23", "-O3", arch, prefer, "-module-dir", mod, "-S"]
            for d in sorted(p for p in KERNELS.iterdir() if p.is_dir()):
                k = d.name
                run([*sverd, str(d / f"{k}.sverd"), "-o", str(out / f"{k}.sverd.s")])
                run([*clang, str(d / "expert.cpp"), "-o", str(out / f"{k}.clang.s")])
                run([*gfortran, str(d / "fortran.f90"), "-o",
                     str(out / f"{k}.gfortran.s")])
                run([*flang, str(d / "fortran.f90"), "-o",
                     str(out / f"{k}.flang.s")])
        for t in TILES:
            run([*sverd, "-ftile", f"-ftile-size={t}",
                 str(KERNELS / "dgemm" / "dgemm.sverd"), "-o",
                 str(out / f"dgemm.tile-{t}.s")])
        run([*clang, f"-DVW={vw}", str(HERE / "packed.cpp"), "-o",
             str(out / "dgemm.packed.s")])
        for f in sorted(out.glob("*.s")):
            clean(f)
            check(f, cpu)
    commit = run(["git", "-C", str(HERE), "rev-parse", "--short", "HEAD"]).strip()
    (ASM / "VERSION").write_text(
        f"sverdc built from {commit} plus the changes committed with this file\n"
        + run(["clang++-23", "--version"]).splitlines()[0] + "\n"
        + run(["gfortran", "--version"]).splitlines()[0] + "\n")


main()
