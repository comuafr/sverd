#!/usr/bin/env python3
"""Build every variant of every kernel, time them, and write the result table.

    ./run.py                 build, run, write results/results.csv and RESULTS.md
    ./run.py --build-only    stop after the build
    ./run.py --kernels dot,dgemm --variants 1,4
    ./run.py --rounds 7      run every cell 7 times (default 5)

Each run is one process; within it the driver keeps its best sample. A cell
is the median of the runs, with their spread: see PROTOCOLE.md.

Environment:
    LLVM_SUFFIX   suffix of the LLVM tools (default "-23")
    BENCH_CPU     core the benchmarks are pinned to (default 2)
"""

import argparse
import csv
import datetime
import math
import os
import platform
import re
import statistics
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent
BUILD = ROOT / "build"
RESULTS = ROOT / "results"
SUFFIX = os.environ.get("LLVM_SUFFIX", "-23")
CPU = os.environ.get("BENCH_CPU", "2")

CLANGXX = "clang++" + SUFFIX
FLANG = "flang" + SUFFIX
OPT = "opt" + SUFFIX
LLC = "llc" + SUFFIX
OBJDUMP = "llvm-objdump" + SUFFIX
SIZE = "llvm-size" + SUFFIX
GFORTRAN = "gfortran"

KERNELS = ["daxpy", "dot", "norm", "expsum", "prefix", "stencil", "dgemm",
           "spmv", "nbody", "integrate", "transpose"]
SIZES = ["small", "large"]
UNITS = {"daxpy": "élément", "dot": "élément", "norm": "élément",
         "expsum": "élément", "prefix": "élément", "stencil": "point mis à jour",
         "dgemm": "itération interne (n³)", "spmv": "non-zéro",
         "nbody": "interaction (n²)", "integrate": "évaluation de f",
         "transpose": "élément"}

EXPERT = ["-O3", "-march=native", "-fopenmp-simd", "-fno-math-errno",
          "-fveclib=libmvec"]


def run(cmd, **kw):
    return subprocess.run(cmd, check=True, text=True, capture_output=True, **kw)


def triple():
    return run(["clang" + SUFFIX, "-print-target-triple"]).stdout.strip()


def build_clang(flags):
    def go(src, obj, log):
        r = run([CLANGXX, *flags, "-Rpass=loop-vectorize",
                 "-Rpass-missed=loop-vectorize", "-c", str(src), "-o", str(obj)])
        log.write_text(r.stderr)
    return go


def build_flang(flags):
    def go(src, obj, log):
        run([FLANG, *flags, "-module-dir", str(obj.parent), "-c", str(src),
             "-o", str(obj)])
    return go


def build_gfortran(flags):
    def go(src, obj, log):
        r = run([GFORTRAN, *flags, "-J", str(obj.parent),
                 "-fopt-info-vec-optimized", "-c", str(src), "-o", str(obj)])
        log.write_text(r.stderr)
    return go


def build_ir(src, obj, log):
    """What the sverdc driver would do: O3 pipeline, native CPU, vector libm."""
    bc = obj.with_suffix(".bc")
    r = run([OPT, "-O3", "-mtriple=" + triple(), "-mcpu=native",
             "-vector-library=LIBMVEC", "-pass-remarks=loop-vectorize",
             "-pass-remarks-missed=loop-vectorize", str(src), "-o", str(bc)])
    log.write_text(r.stderr)
    run([OPT, "-S", str(bc), "-o", str(obj.with_suffix(".opt.ll"))])
    run([LLC, "-O3", "-mcpu=native", "-relocation-model=pic", "-filetype=obj",
         str(bc), "-o", str(obj)])


SVERDC = Path(os.environ.get("SVERDC", ROOT.parent / "build" / "sverdc"))

# What the kernels take from a `core` library that is not written yet.
# What `sverdc` does not compile yet, and what stands for it meanwhile
# (plan §9, M4). Each line removed from this table is a step forward: it is
# empty since `Numeric` is in the prelude and pointers have `offset`.
SVERD_GAPS = []


def build_sverdc(src, obj, log):
    """The kernel as `sverdc` compiles it today."""
    text = src.read_text()
    used = []
    for pattern, repl in SVERD_GAPS:
        text, n = re.subn(pattern, repl, text, flags=re.M)
        if n:
            used.append(f"{n} x {pattern}")
    adapted = obj.with_suffix(".sverd")
    adapted.write_text(text)
    log.write_text("\n".join(used) + "\n")
    flags = ["-O3", "-march=native", "-fveclib=libmvec"]
    run([str(SVERDC), *flags, "-c", str(adapted), "-o", str(obj)])
    r = run([str(SVERDC), *flags, "--emit-llvm", str(adapted), "-o", "-"])
    obj.with_suffix(".opt.ll").write_text(r.stdout)


# id, description, source file name, builder
VARIANTS = [
    ("1", "C++ idiomatique, `-O3 -march=native`", "idiomatic.cpp",
     build_clang(["-O3", "-march=native"])),
    ("2", "C++ expert (`__restrict`, `omp simd`, `-fno-math-errno`, libmvec)",
     "expert.cpp", build_clang(EXPERT)),
    ("3f", "Fortran, flang `-O3 -march=native`", "fortran.f90",
     build_flang(["-O3", "-march=native"])),
    ("3g", "Fortran, gfortran `-O3 -march=native`", "fortran.f90",
     build_gfortran(["-O3", "-march=native"])),
    ("3f+", "Fortran, flang `-O3 -ffast-math -march=native -fveclib=libmvec`",
     "fortran.f90",
     build_flang(["-O3", "-ffast-math", "-march=native", "-fveclib=libmvec"])),
    ("3g+", "Fortran, gfortran `-Ofast -march=native`", "fortran.f90",
     build_gfortran(["-Ofast", "-march=native"])),
    ("4", "LLVM IR annoté à la main (cible de `sverdc`), `opt -O3` puis `llc`",
     "sverd.ll", build_ir),
    ("S", "Sverd compilé par `sverdc -O3 -march=native -fveclib=libmvec`",
     None, build_sverdc),
    ("5p", "plafond : source de (2) avec Polly", "expert.cpp",
     build_clang(EXPERT + ["-mllvm", "-polly"])),
    ("5h", "plafond : tuilage à la main", "tiled.cpp", build_clang(EXPERT)),
]
VARIANT_IDS = [v[0] for v in VARIANTS]
# Variants 5 exist only for the two loop-nest kernels.
ONLY = {"5p": ["dgemm", "stencil"], "5h": ["dgemm", "stencil"]}


def vdir(vid):
    return BUILD / ("v" + vid.replace("+", "fast"))


def build(kernels, variants):
    BUILD.mkdir(exist_ok=True)
    driver = BUILD / "driver.o"
    run([CLANGXX, "-O2", "-c", str(ROOT / "harness" / "driver.cpp"), "-o",
         str(driver)])
    built = {}
    for vid, _, srcname, builder in VARIANTS:
        if vid not in variants:
            continue
        d = vdir(vid)
        d.mkdir(exist_ok=True)
        objs = {}
        for k in kernels:
            if vid in ONLY and k not in ONLY[vid]:
                continue
            src = ROOT / "kernels" / k / (srcname or k + ".sverd")
            if not src.exists():
                continue
            obj = d / (k + ".o")
            try:
                builder(src, obj, d / (k + ".remarks"))
            except subprocess.CalledProcessError as e:
                sys.exit(f"build failed: {vid} {k}\n{e.stderr}")
            objs[k] = obj
        exe = d / "bench"
        rt = [str(SVERDC.parent / "libsverd_rt.a"), "-lmvec"] if vid == "S" else []
        run([CLANGXX, str(driver), *map(str, objs.values()), *rt, "-lm", "-o",
             str(exe)])
        built[vid] = (exe, objs)
        print(f"built variant {vid}: {len(objs)} kernels", flush=True)
    return built


def text_size(obj):
    out = run([SIZE, "-A", str(obj)]).stdout
    return sum(int(l.split()[1]) for l in out.splitlines()
               if l.startswith(".text"))


PACKED = re.compile(r"\bv?(add|sub|mul|div|sqrt|max|min|fn?m(add|sub)\d+)p[ds]\b")


def vector_width(obj):
    """Widest vector register used: 512, 256, 128 (packed arithmetic) or 0."""
    asm = run([OBJDUMP, "-d", "--no-show-raw-insn", str(obj)]).stdout
    if "%zmm" in asm:
        return 512
    if "%ymm" in asm:
        return 256
    if any(PACKED.search(l) for l in asm.splitlines()):
        return 128
    return 0


def measure(built, kernels, rounds):
    rows = {}
    for rnd in range(rounds):
        for k in kernels:
            for size in SIZES:
                for vid, (exe, objs) in built.items():
                    if k not in objs:
                        continue
                    r = subprocess.run(["taskset", "-c", CPU, str(exe), k, size],
                                       text=True, capture_output=True)
                    if r.returncode != 0:
                        sys.exit(f"run failed: {vid} {k} {size}\n{r.stderr}")
                    _, _, n, ns, chk = r.stdout.split()
                    row = rows.setdefault((k, size, vid),
                                          {"n": int(n), "runs": [], "checksum": float(chk)})
                    row["runs"].append(float(ns))
                    print(f"round {rnd + 1} {k:10} {size:5} {vid:4} {float(ns):10.4f} ns",
                          flush=True)
    for (k, size, vid), row in rows.items():
        settle(row)
        obj = built[vid][1][k]
        row["text_bytes"] = text_size(obj)
        row["vector_bits"] = vector_width(obj)
    return rows


def settle(row):
    """The median of the runs of a cell, and their extremes."""
    runs = row["runs"]
    row["ns"] = statistics.median(runs)
    row["ns_min"], row["ns_max"] = min(runs), max(runs)


def spread(row):
    """Relative spread of a cell: (max - min) / median."""
    return (row["ns_max"] - row["ns_min"]) / row["ns"] if row["ns"] else 0.0


def conditions():
    """What PROTOCOLE.md asks to record about the machine, and what it refuses."""
    def read(path, default="?"):
        try:
            return Path(path).read_text().strip()
        except OSError:
            return default
    sys_cpu = Path("/sys/devices/system/cpu")
    try:  # exits with 1 on a physical machine
        virt = subprocess.run(["systemd-detect-virt"], text=True,
                              capture_output=True).stdout.strip() or "?"
    except OSError:
        virt = "?"
    gov = read(sys_cpu / f"cpu{CPU}/cpufreq/scaling_governor")
    lo = read(sys_cpu / f"cpu{CPU}/cpufreq/scaling_min_freq")
    hi = read(sys_cpu / f"cpu{CPU}/cpufreq/scaling_max_freq")
    boost = read(sys_cpu / "cpufreq/boost")
    if boost == "?":
        no_turbo = read(sys_cpu / "intel_pstate/no_turbo")
        boost = {"0": "1", "1": "0"}.get(no_turbo, "?")
    siblings = read(sys_cpu / f"cpu{CPU}/topology/thread_siblings_list", CPU)
    twins = [c for c in re.split(r"[,-]", siblings) if c and c != CPU]
    twin_on = [c for c in twins if read(sys_cpu / f"cpu{c}/online", "1") == "1"]
    load = read("/proc/loadavg").split()[0]
    facts = [f"virtualisation : {virt}", f"gouverneur : {gov}",
             f"fréquence du cœur : {lo}–{hi} kHz", f"boost : {boost}",
             f"jumeau SMT allumé : {', '.join(twin_on) or 'non'}",
             f"charge à la fin : {load}"]
    faults = []
    if virt not in ("none", "?"):
        faults.append(f"machine virtualisée ({virt}) : aucune conclusion à en tirer")
    if gov not in ("performance", "?"):
        faults.append(f"gouverneur {gov} au lieu de performance")
    if lo != hi:
        faults.append("fréquence non fixée")
    if boost == "1":
        faults.append("boost allumé")
    if twin_on:
        faults.append("jumeau SMT du cœur de mesure allumé")
    return facts, faults


def check(rows):
    """Compare each checksum with the lowest-numbered variant of the cell."""
    bad = []
    for (k, size, vid), row in rows.items():
        ref = next(rows[(k, size, v)] for v in VARIANT_IDS if (k, size, v) in rows)
        a, b = row["checksum"], ref["checksum"]
        if not math.isclose(a, b, rel_tol=1e-9, abs_tol=1e-12):
            bad.append(f"{k} {size} {vid}: {a!r} vs {b!r}")
    return bad


def geomean(xs):
    return math.exp(sum(map(math.log, xs)) / len(xs)) if xs else float("nan")


def fmt(x):
    if x is None:
        return "–"
    return f"{x:.3f}" if x < 10 else f"{x:.2f}" if x < 100 else f"{x:.1f}"


def table(header, lines):
    out = ["| " + " | ".join(header) + " |",
           "|" + "|".join(["---"] + ["---:"] * (len(header) - 1)) + "|"]
    out += ["| " + " | ".join(l) + " |" for l in lines]
    return "\n".join(out)


def machine():
    cpu = "?"
    for line in Path("/proc/cpuinfo").read_text().splitlines():
        if line.startswith("model name"):
            cpu = line.split(":", 1)[1].strip()
            break
    vers = {
        "clang": run([CLANGXX, "--version"]).stdout.splitlines()[0],
        "flang": run([FLANG, "--version"]).stdout.splitlines()[0],
        "gfortran": run([GFORTRAN, "--version"]).stdout.splitlines()[0],
    }
    return cpu, vers


def report(rows, kernels, variants, bad, rounds, env=None):
    def t(k, size, vid):
        r = rows.get((k, size, vid))
        return r["ns"] if r else None

    present = [v for v in VARIANT_IDS if v in variants]
    cpu, vers = machine()
    md = ["# M-1 : résultats de l'expérience oracle", "",
          f"Produit par `bench/run.py` le {datetime.date.today().isoformat()}. "
          "Ne pas modifier à la main.", "",
          f"- Machine : {cpu}, {platform.machine()}, cœur {CPU}, "
          f"médiane de {rounds} passes (`bench/PROTOCOLE.md`)",
          *[f"- {v}" for v in vers.values()], ""]
    if env:
        facts, faults = env
        md += ["Conditions : " + " ; ".join(facts) + ".", ""]
        md += ([f"**Hors protocole** : {', '.join(faults)}.", ""] if faults else [])
    md += [
          "## Variantes", ""]
    md += [f"- **{vid}** : {desc}" for vid, desc, _, _ in VARIANTS if vid in variants]
    md += ["", "Les variantes 6 (Mojo) et 7 (Chapel) ne sont pas encore mesurées.", ""]

    for size, title in [("small", "en cache"), ("large", "hors cache")]:
        md += [f"## Temps, taille {title} (ns par unité de travail)", ""]
        lines = []
        for k in kernels:
            n = next((rows[(k, size, v)]["n"] for v in present if (k, size, v) in rows), None)
            lines.append([f"{k} (n = {n})"] + [fmt(t(k, size, v)) for v in present])
        md += [table(["kernel"] + present, lines), ""]
        md += [f"## Accélération par rapport à (1), taille {title}", ""]
        lines = []
        for k in kernels:
            base = t(k, size, "1")
            lines.append([k] + [fmt(base / t(k, size, v)) if base and t(k, size, v) else "–"
                                for v in present])
        md += [table(["kernel"] + present, lines), ""]

    md += ["## Vectorisation et taille de code", "",
           "Largeur du plus grand registre vectoriel utilisé (bits, 0 = scalaire) "
           "et taille de la section `.text` de l'objet (octets).", ""]
    lines = []
    for k in kernels:
        cells = []
        for v in present:
            r = rows.get((k, "small", v))
            cells.append(f"{r['vector_bits']} / {r['text_bytes']}" if r else "–")
        lines.append([k] + cells)
    md += [table(["kernel"] + present, lines), ""]

    md += ["## Critères de décision (plan §9, M-1)", ""]
    # A: parity of (4) with the best of (2) and (3).
    for label, rivals in [("(2), (3f), (3g)", ["2", "3f", "3g"]),
                          ("(2) et les quatre Fortran, fast-math compris",
                           ["2", "3f", "3g", "3f+", "3g+"])]:
        ratios, worst = [], []
        for k in kernels:
            for size in SIZES:
                mine = t(k, size, "4")
                others = [t(k, size, v) for v in rivals if t(k, size, v)]
                if mine and others:
                    ratios.append(min(others) / mine)
                    worst.append((min(others) / mine, k, size))
        if ratios:
            g = geomean(ratios)
            worst.sort()
            w = ", ".join(f"{k} {s} ({r:.2f})" for r, k, s in worst[:3])
            md += [f"- **A, parité** contre le meilleur de {label} : performance de (4) = "
                   f"**{g * 100:.0f} %** en moyenne géométrique (seuil 95 %). "
                   f"Cas les moins favorables : {w}."]
    # B: default value, (4) against (1), in cache.
    wins = []
    for k in kernels:
        a, b = t(k, "small", "1"), t(k, "small", "4")
        if a and b:
            wins.append((a / b, k))
    if wins:
        ok = sorted([w for w in wins if w[0] >= 1.3], reverse=True)
        names = ", ".join(f"{k} (×{r:.2f})" for r, k in ok) or "aucun"
        md += [f"- **B, valeur par défaut** : (4) dépasse (1) d'au moins 30 % sur "
               f"**{len(ok)} kernels** en cache (seuil : 3) : {names}."]
    # C: loop-nest ceiling.
    for k in ["dgemm", "stencil"]:
        for size, title in [("small", "en cache"), ("large", "hors cache")]:
            mine = t(k, size, "4")
            ceil = [(t(k, size, v), v) for v in ["5p", "5h"] if t(k, size, v)]
            if mine and ceil:
                best, v = min(ceil)
                md += [f"- **C, plafond** {k} {title} : (4) / ({v}) = "
                       f"**{mine / best:.2f}** (au-delà de 2, l'étude MLIR est avancée)."]
    md += ["- **D, positionnement** : non mesuré (variantes 6 et 7 absentes).", ""]

    if "S" in variants and "4" in variants:
        md += ["## Code généré par `sverdc` contre l'IR oracle (plan §9, M4)", "",
               "Performance de (S) rapportée à celle de (4) : 1 est la parité, "
               "moins de 1 est plus lent.", ""]
        lines, ratios = [], []
        for k in kernels:
            cells = []
            for size in SIZES:
                a, b = t(k, size, "4"), t(k, size, "S")
                cells.append(f"{a / b:.2f}" if a and b else "–")
                if a and b:
                    ratios.append(a / b)
            lines.append([k] + cells)
        md += [table(["kernel", "en cache", "hors cache"], lines), ""]
        if ratios:
            md += [f"- **M4, critère 1** : performance de (S) = "
                   f"**{geomean(ratios) * 100:.0f} %** de (4) en moyenne "
                   "géométrique (cible : 90 %).", ""]

    fortran = [v for v in ["3f", "3g", "3f+", "3g+"] if v in variants]
    if "S" in variants and fortran:
        md += ["## Sverd contre Fortran", "",
               "Temps du Fortran rapporté à celui de (S) : plus de 1, Sverd est "
               "plus rapide. (3f) et (3g) suivent IEEE comme Sverd ; (3f+) et "
               "(3g+) sont en fast-math global.", ""]
        lines, ratios = [], {v: [] for v in fortran}
        for k in kernels:
            for size, title in [("small", "en cache"), ("large", "hors cache")]:
                mine = t(k, size, "S")
                cells = []
                for v in fortran:
                    other = t(k, size, v)
                    cells.append(f"{other / mine:.2f}" if mine and other else "–")
                    if mine and other:
                        ratios[v].append(other / mine)
                lines.append([f"{k}, {title}"] + cells)
        lines.append(["**moyenne géométrique**"] +
                     [f"**{geomean(ratios[v]):.2f}**" for v in fortran])
        md += [table(["kernel"] + fortran, lines), ""]
        for label, rivals in [("IEEE, (3f) et (3g)", ["3f", "3g"]),
                              ("tous, fast-math compris", fortran)]:
            best = []
            for k in kernels:
                for size in SIZES:
                    mine = t(k, size, "S")
                    others = [t(k, size, v) for v in rivals
                              if v in fortran and t(k, size, v)]
                    if mine and others:
                        best.append((min(others) / mine, k, size))
            if best:
                best.sort()
                w = ", ".join(f"{k} {s} ({r:.2f})" for r, k, s in best[:3])
                md += [f"- Contre le meilleur Fortran de chaque cas ({label}) : "
                       f"**{geomean([b[0] for b in best]):.2f}** en moyenne "
                       f"géométrique. Cas les moins favorables à Sverd : {w}."]
        md.append("")

    md += ["## Dispersion", "",
           "Écart relatif entre la plus lente et la plus rapide des passes d'une "
           "case, rapporté à la médiane. Au-delà de 3 %, le protocole demande de "
           "refaire la mesure avant d'en tirer une conclusion.", ""]
    spreads = sorted(((spread(r), k, s, v) for (k, s, v), r in rows.items()
                      if "ns_min" in r), reverse=True)
    if spreads:
        noisy = [x for x in spreads if x[0] > 0.03]
        md += [f"- Médiane des écarts : {statistics.median(x[0] for x in spreads) * 100:.1f} %, "
               f"le plus grand : {spreads[0][0] * 100:.1f} % ({spreads[0][1]} "
               f"{spreads[0][2]}, {spreads[0][3]})."]
        md += ([f"- Au-delà de 3 % : " +
                ", ".join(f"{k} {s} {v} ({x * 100:.1f} %)" for x, k, s, v in noisy) + "."]
               if noisy else ["- Aucune case au-delà de 3 %."])
    else:
        md += ["- Non mesurée : résultats antérieurs au protocole."]
    md.append("")

    md += ["## Contrôle des résultats", ""]
    md += (["Les sommes de contrôle diffèrent pour :", ""] + [f"- {b}" for b in bad]
           if bad else ["Toutes les variantes rendent la même somme de contrôle "
                        "(tolérance relative 1e-9)."])
    md.append("")
    (ROOT / "RESULTS.md").write_text("\n".join(md))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--kernels", default=",".join(KERNELS))
    ap.add_argument("--variants", default=",".join(VARIANT_IDS))
    ap.add_argument("--rounds", type=int, default=5)
    ap.add_argument("--build-only", action="store_true")
    ap.add_argument("--report-only", action="store_true",
                    help="write RESULTS.md again from results/results.csv")
    args = ap.parse_args()
    kernels = [k for k in KERNELS if k in args.kernels.split(",")]
    variants = [v for v in VARIANT_IDS if v in args.variants.split(",")]

    if args.report_only:
        with open(RESULTS / "results.csv", newline="") as f:
            table_rows = list(csv.DictReader(f))
        runs = [int(r["runs"]) for r in table_rows if r.get("runs")]
        if runs:
            args.rounds = min(runs)
        rows = {(r["kernel"], r["size"], r["variant"]):
                {"n": int(r["n"]), "ns": float(r["ns_per_unit"]),
                 **({"ns_min": float(r["ns_min"]), "ns_max": float(r["ns_max"])}
                    if r.get("ns_min") else {}),
                 "checksum": float(r["checksum"]),
                 "text_bytes": int(r["text_bytes"]),
                 "vector_bits": int(r["vector_bits"])}
                for r in table_rows}
        kernels = [k for k in KERNELS if any(key[0] == k for key in rows)]
        variants = [v for v in VARIANT_IDS if any(key[2] == v for key in rows)]
        report(rows, kernels, variants, check(rows), args.rounds)
        print("wrote", ROOT / "RESULTS.md")
        return

    built = build(kernels, variants)
    if args.build_only:
        return
    rows = measure(built, kernels, args.rounds)
    env = conditions()
    for f in env[1]:
        print("warning: outside the protocol:", f)
    bad = check(rows)
    RESULTS.mkdir(exist_ok=True)
    with open(RESULTS / "results.csv", "w", newline="") as f:
        w = csv.writer(f)
        w.writerow(["kernel", "size", "variant", "n", "ns_per_unit", "checksum",
                    "text_bytes", "vector_bits", "ns_min", "ns_max", "runs"])
        for (k, size, vid), r in sorted(rows.items()):
            w.writerow([k, size, vid, r["n"], f"{r['ns']:.6f}", repr(r["checksum"]),
                        r["text_bytes"], r["vector_bits"], f"{r['ns_min']:.6f}",
                        f"{r['ns_max']:.6f}", len(r["runs"])])
    report(rows, kernels, variants, bad, args.rounds, env)
    print("wrote", RESULTS / "results.csv", "and", ROOT / "RESULTS.md")
    if bad:
        print("CHECKSUM MISMATCH:\n  " + "\n  ".join(bad))
        sys.exit(1)


if __name__ == "__main__":
    main()
