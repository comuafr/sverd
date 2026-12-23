#!/usr/bin/env python3
"""Each optimisation pass of sverdc, timed with and without it (cadrage A5).

For each pass and each program that uses Sverd (the kernels of bench/, the
examples, the Sverd kernels of bench/rajaperf), the program is compiled with
and without the pass. Where the assembly is the same, the pass does nothing
there and nothing is timed. Elsewhere, both versions are run in turn, as
bench/PROTOCOLE.md asks, and the cell gets a verdict: gain, loss, or tie
within the margin of the measurement.

    bench/passes.py --build-only        # compile, compare the assembly
    bench-on
    BENCH_CPU=3 bench/passes.py --machine zen3
    bench-off

Writes bench/results/<date>-<machine>-passes.csv and bench/PASSES.md.
"""

import argparse
import csv
import datetime
import json
import os
import shutil
import statistics
import subprocess
import sys
import tempfile
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import run as bench  # noqa: E402

ROOT = bench.ROOT
REPO = ROOT.parent
OUT = bench.BUILD / "passes"
SVERDC = bench.SVERDC

# name, decision, flag that turns it on, flag that turns it off, on at -O3
PASSES = [
    ("unroll-and-jam", "D54", "-funroll-and-jam", "-fno-unroll-and-jam", True),
    ("interchange", "D106", "-finterchange", "-fno-interchange", True),
    ("fuse", "D109", "-ffuse", "-fno-fuse", True),
    ("tile", "D92", "-ftile", "-fno-tile", False),
]

KERNEL_FLAGS = ["-O3", "-march=native", "-fveclib=libmvec"]
EXAMPLE_FLAGS = ["-O3", "-march=native", "-fveclib=libmvec"]
RAJA_FLAGS = ["-O3", "-march=native"]  # SVERD_FLAGS of bench/rajaperf

# Arguments that make an example run long enough to be timed; the others
# have a fixed size.
EXAMPLE_ARGS = {"montecarlo": ["sverd", "400000"]}
# Executions of an example per timed run: a run of a few milliseconds is
# mostly the start of the process.
EXAMPLE_REPEAT = 20

RAJA = ROOT / "rajaperf"
RAJA_BUILD = RAJA / "build"


def sh(cmd, **kw):
    return subprocess.run(cmd, check=True, text=True, capture_output=True, **kw)


# --- The programs -------------------------------------------------------------

def programs():
    """Every program: (kind, name, source, flags)."""
    out = []
    for k in bench.KERNELS:
        out.append(("kernel", k, ROOT / "kernels" / k / (k + ".sverd"), KERNEL_FLAGS))
    for d in sorted((REPO / "examples").iterdir()):
        src = d / "main.sverd"
        if src.exists() and (d / "ref.c").exists():
            out.append(("example", d.name, src, EXAMPLE_FLAGS))
    for src in sorted((RAJA / "src" / "src").glob("*/*.sverd")):
        out.append(("rajaperf", raja_name(src), src, RAJA_FLAGS))
    return out


def raja_name(src):
    """The name RAJAPerf gives the kernel of \\p src: Apps_ENERGY."""
    group = {"apps": "Apps", "basic": "Basic", "lcals": "Lcals",
             "polybench": "Polybench", "stream": "Stream",
             "algorithm": "Algorithm"}[src.parent.name]
    stem = src.stem
    if stem.startswith(group.upper() + "_"):
        stem = stem[len(group) + 1:]
    return group + "_" + stem


def asm(src, flags):
    r = subprocess.run([str(SVERDC), *flags, "-S", str(src), "-o", "-"],
                       text=True, capture_output=True)
    return r.stdout if r.returncode == 0 else None


def affected():
    """For each pass, the programs whose code it changes, and the others."""
    found = {}
    for name, _, on, off, _ in PASSES:
        found[name] = {"changed": [], "same": [], "failed": []}
        for kind, prog, src, flags in programs():
            a, b = asm(src, flags + [on]), asm(src, flags + [off])
            key = "failed" if a is None or b is None else (
                "same" if a == b else "changed")
            found[name][key].append((kind, prog))
        print(f"{name}: changes {len(found[name]['changed'])} programs: "
              + ", ".join(p for _, p in found[name]["changed"]), flush=True)
    return found


# --- Building -----------------------------------------------------------------

def build_kernel(prog, flags, d):
    d.mkdir(parents=True, exist_ok=True)
    obj = d / (prog + ".o")
    sh([str(SVERDC), *flags, "-c", str(ROOT / "kernels" / prog / (prog + ".sverd")),
        "-o", str(obj)])
    driver = OUT / "driver.o"
    if not driver.exists():
        sh([bench.CLANGXX, "-O2", "-c", str(ROOT / "harness" / "driver.cpp"),
            "-o", str(driver)])
    exe = d / prog
    sh([bench.CLANGXX, str(driver), str(obj), str(SVERDC.parent / "libsverd_rt.a"),
        "-lmvec", "-lm", "-o", str(exe)])
    return exe


def build_example(prog, flags, d):
    d.mkdir(parents=True, exist_ok=True)
    exe = d / prog
    sh([str(SVERDC), *flags, str(REPO / "examples" / prog / "main.sverd"),
        "-o", str(exe)])
    return exe


def build_raja(flags, d):
    """raja-perf.exe with the Sverd kernels compiled with \\p flags. Only the
    Sverd objects and the link are done again; the build is put back to its
    flags afterwards."""
    d.mkdir(parents=True, exist_ok=True)
    sh(["cmake", "-S", str(RAJA / "src"), "-B", str(RAJA_BUILD),
        "-DSVERD_FLAGS=" + ";".join(flags)])
    sh(["ninja", "-C", str(RAJA_BUILD), "raja-perf.exe"])
    exe = d / "raja-perf.exe"
    shutil.copy2(RAJA_BUILD / "bin" / "raja-perf.exe", exe)
    return exe


def build(found):
    """The two executables of each cell to time: {(pass, kind, prog): (on, off)}."""
    if OUT.exists():
        shutil.rmtree(OUT)
    OUT.mkdir(parents=True)
    exes = {}
    raja = {}
    for name, _, on, off, _ in PASSES:
        for kind, prog in found[name]["changed"]:
            pair = []
            for tag, flag in (("on", on), ("off", off)):
                d = OUT / name / tag
                if kind == "kernel":
                    pair.append(build_kernel(prog, KERNEL_FLAGS + [flag], d))
                elif kind == "example":
                    pair.append(build_example(prog, EXAMPLE_FLAGS + [flag], d))
                else:
                    if (name, tag) not in raja:
                        raja[(name, tag)] = build_raja(RAJA_FLAGS + [flag], d)
                    pair.append(raja[(name, tag)])
            exes[(name, kind, prog)] = tuple(pair)
    if raja:
        build_raja(RAJA_FLAGS, OUT / "rajaperf-default")
    (OUT / "built.json").write_text(json.dumps(
        {"|".join(k): [str(p) for p in v] for k, v in exes.items()}, indent=1))
    return exes


def load_built():
    data = json.loads((OUT / "built.json").read_text())
    return {tuple(k.split("|")): tuple(Path(p) for p in v) for k, v in data.items()}


# --- Timing -------------------------------------------------------------------

def time_kernel(exe, prog, size):
    r = sh(["taskset", "-c", bench.CPU, str(exe), prog, size])
    _, _, _, ns, chk = r.stdout.split()
    return float(ns), chk


def time_example(exe, prog):
    args = EXAMPLE_ARGS.get(prog, ["sverd"])
    with tempfile.TemporaryDirectory(dir=OUT) as tmp:
        t0 = time.perf_counter()
        for _ in range(EXAMPLE_REPEAT):
            subprocess.run(["taskset", "-c", bench.CPU, str(exe), *args], cwd=tmp,
                           check=True, capture_output=True)
        t = (time.perf_counter() - t0) / EXAMPLE_REPEAT
        out = sorted(p.name + ":" + str(p.stat().st_size) for p in Path(tmp).iterdir())
    return t * 1e3, ",".join(out)


def time_raja(exe, prog):
    with tempfile.TemporaryDirectory(dir=OUT) as tmp:
        sh(["taskset", "-c", bench.CPU, str(exe), "-k", prog, "-v", "Sverd_Seq",
            "--npasses", "1", "-od", tmp])
        lines = (Path(tmp) / "RAJAPerf-timing-Average.csv").read_text().splitlines()
        chk = (Path(tmp) / "RAJAPerf-checksum.txt").read_text()
    for line in lines:
        cells = [c.strip() for c in line.split(",")]
        if cells[0] == prog:
            ok = "FAILED" not in chk
            return float(cells[1]) * 1e3, "ok" if ok else "FAILED"
    sys.exit(f"no time for {prog} in {exe}")


def cells(exes):
    """(pass, kind, prog, size, unit) for each timed cell."""
    for (name, kind, prog) in exes:
        if kind == "kernel":
            for size in bench.SIZES:
                yield name, kind, prog, size, "ns"
        else:
            yield name, kind, prog, "-", "ms"


def measure(exes, rounds):
    rows = {}
    for rnd in range(rounds):
        for cell in cells(exes):
            name, kind, prog, size, unit = cell
            on, off = exes[(name, kind, prog)]
            # Each round in the other order, so that neither side always
            # follows the other.
            for tag, exe in (("on", on), ("off", off))[::1 if rnd % 2 == 0 else -1]:
                if kind == "kernel":
                    t, chk = time_kernel(exe, prog, size)
                elif kind == "example":
                    t, chk = time_example(exe, prog)
                else:
                    t, chk = time_raja(exe, prog)
                row = rows.setdefault(cell, {}).setdefault(tag, {"runs": [], "chk": chk})
                row["runs"].append(t)
                print(f"round {rnd + 1} {name:15} {prog:28} {size:5} {tag:3} "
                      f"{t:12.4f} {unit}", flush=True)
    return rows


def verdict(on, off):
    if max(on) < min(off):
        return "gain"
    if max(off) < min(on):
        return "perte"
    return "égalité"


def spread(runs):
    m = statistics.median(runs)
    return (max(runs) - min(runs)) / m if m else 0.0


# --- Report -------------------------------------------------------------------

def write(found, rows, rounds, machine, env):
    date = datetime.date.today().isoformat()
    path = bench.RESULTS / f"{date}-{machine}-passes.csv"
    bench.RESULTS.mkdir(exist_ok=True)
    with open(path, "w", newline="") as f:
        w = csv.writer(f)
        w.writerow(["pass", "kind", "program", "size", "unit", "with", "with_min",
                    "with_max", "without", "without_min", "without_max", "runs",
                    "verdict", "same_output"])
        for cell, r in sorted(rows.items()):
            name, kind, prog, size, unit = cell
            on, off = r["on"]["runs"], r["off"]["runs"]
            w.writerow([name, kind, prog, size, unit,
                        f"{statistics.median(on):.6f}", f"{min(on):.6f}", f"{max(on):.6f}",
                        f"{statistics.median(off):.6f}", f"{min(off):.6f}",
                        f"{max(off):.6f}", len(on), verdict(on, off),
                        r["on"]["chk"] == r["off"]["chk"]])

    cpu, _ = bench.machine()
    commit = sh(["git", "-C", str(REPO), "rev-parse", "--short", "HEAD"]).stdout.strip()
    md = ["# Les passes d'optimisation, avec et sans elles (cadrage A5)", "",
          f"Produit par `bench/passes.py` le {date}, `sverdc` du commit `{commit}`, "
          f"sur {cpu}, cœur {bench.CPU}. Résultats : `results/{path.name}`. "
          f"{rounds} passes par cellule, alternées entre les deux versions.", ""]
    if env[1]:
        md += ["**Hors protocole :** " + " ; ".join(env[1]) + ".", ""]
    md += ["Une passe n'est chronométrée que là où elle change l'assembleur. "
           "« gain » : toutes les passes avec elle battent toutes celles sans elle ; "
           "« perte » : l'inverse ; sinon « égalité ». Le rapport est celui des médianes, "
           "sans sur avec : au-dessus de 1, la passe fait gagner.", ""]
    for name, decision, on_flag, off_flag, default in PASSES:
        f = found[name]
        md += [f"## {name} ({decision}, " + ("active à `-O3`" if default else "éteinte par défaut")
               + f", `{on_flag}` / `{off_flag}`)", ""]
        md.append(f"Code changé dans {len(f['changed'])} programmes sur "
                  f"{len(f['changed']) + len(f['same'])}"
                  + (f" ; {len(f['failed'])} ne compilent pas" if f["failed"] else "") + ".")
        md.append("")
        mine = [(c, r) for c, r in sorted(rows.items()) if c[0] == name]
        if not mine:
            md += ["Rien à chronométrer.", ""]
            continue
        md += ["| Programme | Taille | Avec | Sans | Sans / avec | Dispersion max | Verdict |",
               "|---|---|---:|---:|---:|---:|---|"]
        for (_, kind, prog, size, unit), r in mine:
            on, off = r["on"]["runs"], r["off"]["runs"]
            mo, mf = statistics.median(on), statistics.median(off)
            sp = max(spread(on), spread(off))
            flag = " ⚠" if sp > 0.03 else ""
            same = "" if r["on"]["chk"] == r["off"]["chk"] else " (sorties différentes)"
            md.append(f"| {kind} `{prog}` | {size} | {mo:.4g} {unit} | {mf:.4g} {unit} | "
                      f"{mf / mo:.3f} | {sp:.1%}{flag} | {verdict(on, off)}{same} |")
        md.append("")
    (ROOT / "PASSES.md").write_text("\n".join(md) + "\n")
    print("wrote", path, "and", ROOT / "PASSES.md")


def again(rows, rounds, machine, env):
    """Cells timed again because their spread was above 3 %: their own CSV,
    and a section at the end of PASSES.md."""
    date = datetime.date.today().isoformat()
    path = bench.RESULTS / f"{date}-{machine}-passes-again.csv"
    with open(path, "w", newline="") as f:
        w = csv.writer(f)
        w.writerow(["pass", "kind", "program", "size", "unit", "runs_with",
                    "runs_without", "verdict"])
        for cell, r in sorted(rows.items()):
            w.writerow([*cell, " ".join(f"{x:.6f}" for x in r["on"]["runs"]),
                        " ".join(f"{x:.6f}" for x in r["off"]["runs"]),
                        verdict(r["on"]["runs"], r["off"]["runs"])])
    md = ["## Mesures reprises", "",
          f"Les cellules dont la dispersion dépassait 3 %, mesurées à nouveau avec "
          f"{rounds} passes. Résultats : `results/{path.name}`."
          + (" **Hors protocole :** " + " ; ".join(env[1]) + "." if env[1] else ""), "",
          "| Passe | Programme | Avec | Sans | Sans / avec | Dispersion max | Verdict |",
          "|---|---|---:|---:|---:|---:|---|"]
    for (name, kind, prog, size, unit), r in sorted(rows.items()):
        on, off = r["on"]["runs"], r["off"]["runs"]
        mo, mf = statistics.median(on), statistics.median(off)
        md.append(f"| {name} | {kind} `{prog}` {'' if size == '-' else size} | "
                  f"{mo:.4g} {unit} | {mf:.4g} {unit} | {mf / mo:.3f} | "
                  f"{max(spread(on), spread(off)):.1%} | {verdict(on, off)} |")
    with open(ROOT / "PASSES.md", "a") as f:
        f.write("\n" + "\n".join(md) + "\n")
    print("wrote", path, "and a section of", ROOT / "PASSES.md")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--rounds", type=int, default=5)
    ap.add_argument("--machine", default="dev",
                    help="name of the machine in the result file: zen3, avx512")
    ap.add_argument("--programs",
                    help="time again only these programs (comma-separated); the "
                         "result goes to its own file and a section of PASSES.md")
    ap.add_argument("--build-only", action="store_true")
    ap.add_argument("--measure-only", action="store_true",
                    help="time what --build-only built")
    args = ap.parse_args()
    if args.measure_only:
        found = json.loads((OUT / "found.json").read_text())
        exes = load_built()
    else:
        found = affected()
        exes = build(found)
        (OUT / "found.json").write_text(json.dumps(found, indent=1))
    if args.build_only:
        return
    env = bench.conditions()
    for f in env[1]:
        print("warning: outside the protocol:", f)
    if args.programs:
        keep = args.programs.split(",")
        exes = {k: v for k, v in exes.items() if k[2] in keep}
    rows = measure(exes, args.rounds)
    if args.programs:
        again(rows, args.rounds, args.machine, env)
    else:
        write(found, rows, args.rounds, args.machine, env)


if __name__ == "__main__":
    main()
