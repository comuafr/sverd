#!/usr/bin/env python3
"""Compare le code généré des kernels de bench/rajaperf, sans rien exécuter.

Pour chaque kernel qui a une variante Sverd, compile pour la cible donnée
(-march, défaut znver4 : AVX-512, vecteurs de 512 bits) le C++ de la suite (Base_Seq et
RAJA_Seq, dans KERNEL-Seq.cpp), le Sverd, et le Fortran avec flang et
gfortran, puis décrit les boucles internes de chaque variante : largeur des
vecteurs, nombre d'instructions, appels.

    bench/rajaperf/asm.py                  # tous les kernels, écrit ASM.md
    bench/rajaperf/asm.py lcals/EOS -v     # un kernel, avec le désassemblage

Les boucles du C++ sont attribuées à leur variante par les informations de
debug (-g ne change pas le code) : la ligne de KERNEL-Seq.cpp d'où vient
chaque instruction, pile d'inlining comprise.
"""
import argparse
import collections
import json
import os
import re
import shlex
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
SRC = os.path.join(HERE, "src", "src")
LLVM = "-23"

VARIANTS = ["Base_Seq", "RAJA_Seq", "Sverd", "flang", "gfortran"]


def run(cmd, cwd=None, check=True):
    r = subprocess.run(cmd, cwd=cwd, capture_output=True, text=True)
    if check and r.returncode != 0:
        sys.exit("failed: %s\n%s" % (" ".join(cmd), r.stderr[-3000:]))
    return r


def newer(target, *sources):
    if not os.path.exists(target):
        return False
    t = os.path.getmtime(target)
    return all(os.path.getmtime(s) <= t for s in sources if os.path.exists(s))


def shared(obj):
    """An object as a shared library: one address for each instruction."""
    so = obj + ".so"
    if not newer(so, obj):
        run(["clang" + LLVM, "-shared", "-nostdlib", "-fuse-ld=lld",
             "-Wl,--unresolved-symbols=ignore-all", "-Wl,-z,notext",
             "-o", so, obj])
    return so


INSN = re.compile(r"^\s*([0-9a-f]+):\s+(\S+)\s*(.*)$")
FUNC = re.compile(r"^[0-9a-f]+ <(.+)>:$")
JUMP = re.compile(r"^(j[a-z]+|loop[a-z]*)$")
TARGET = re.compile(r"^(?:0x)?([0-9a-f]+)\b")


def disassemble(so):
    """The functions of \\p so: name, list of (address, mnemonic, operands)."""
    out = run(["llvm-objdump" + LLVM, "-d", "--no-show-raw-insn", so]).stdout
    funcs, cur = [], None
    for line in out.splitlines():
        m = FUNC.match(line)
        if m:
            cur = (m.group(1), [])
            funcs.append(cur)
            continue
        m = INSN.match(line)
        if m and cur:
            cur[1].append((int(m.group(1), 16), m.group(2), m.group(3)))
    return funcs


def loops(insns):
    """The innermost loops: (first, last) indices into \\p insns."""
    index = {a: k for k, (a, _, _) in enumerate(insns)}
    found = []
    for k, (addr, mn, ops) in enumerate(insns):
        if not JUMP.match(mn):
            continue
        m = TARGET.match(ops)
        if not m:
            continue
        t = int(m.group(1), 16)
        if t <= addr and t in index:
            found.append((index[t], k))
    inner = [l for l in found
             if not any(o != l and l[0] <= o[0] and o[1] <= l[1]
                        for o in found)]
    return sorted(set(inner))


PACKED = re.compile(r"^v?(?!mov|broadcast|extract|insert|zero|pxor|xorp)"
                    r"[a-z0-9]*p[sd]$|^v?p(add|sub|mul|min|max|cmp)")
SHUFFLE = re.compile(r"^v?(perm|shuf|unpck|pshuf|palign|blend|insert|extract"
                     r"|punpck)")
GATHER = re.compile(r"gather|scatter")


def describe(insns, first, last):
    body = insns[first:last + 1]
    text = " ".join(ops for _, _, ops in body)
    if "%zmm" in text:
        width = "zmm"
    elif "%ymm" in text:
        width = "ymm"
    elif any(PACKED.match(mn) and "%xmm" in ops for _, mn, ops in body):
        width = "xmm"
    elif "%xmm" in text:
        width = "scalaire"
    else:
        width = "entier"
    notes = []
    calls = [re.sub(r".*<([^>+@]+).*", r"\1", ops)
             for _, mn, ops in body if mn.startswith("call")]
    for c in sorted(set(calls)):
        notes.append("appel %s" % c)
    # A vector loop whose sum is still added lane after lane: the order of
    # the source is kept, and the additions wait for one another.
    n = sum(1 for _, mn, _ in body if mn in ("vaddsd", "vaddss"))
    if width in ("zmm", "ymm") and n >= 4:
        notes.append("somme dans l'ordre, %d additions scalaires" % n)
    n = sum(1 for _, mn, _ in body if GATHER.search(mn))
    if n:
        notes.append("%d gather/scatter" % n)
    n = sum(1 for _, mn, _ in body if SHUFFLE.match(mn))
    if n and width != "scalaire":
        notes.append("%d mélanges" % n)
    other = [c for c in calls
             if not re.match(r"^(exp|log|sin|cos|pow|sqrt|tanh?|mem(cpy|set|"
                             r"move)|_ZGV\w+)\w*$", c)]
    return {"width": width, "count": len(body), "notes": notes,
            "other_calls": other,
            "first": body[0][0], "last": body[-1][0]}


def case_ranges(source):
    """Line ranges of `case X_Seq` in a KERNEL-Seq.cpp."""
    cases = []
    with open(source) as f:
        for n, line in enumerate(f, 1):
            m = re.match(r"\s*case\s+(\w+)\s*:", line)
            if m:
                cases.append((n, m.group(1)))
            elif re.match(r"\s*default\s*:", line):
                cases.append((n, None))
    return cases


def variant_of(line, cases):
    name = None
    for n, v in cases:
        if n > line:
            break
        name = v
    return name


def attribute(so, source, found, cases):
    """Sets the variant each loop of the C++ object belongs to."""
    addrs = sorted({a for d in found
                    for a, _, _ in d["insns"][d["loop"][0]:d["loop"][1] + 1]})
    if not addrs:
        return
    out = subprocess.run(
        ["llvm-symbolizer" + LLVM, "--inlines", "--output-style=JSON",
         "--obj=" + so], input="\n".join("0x%x" % a for a in addrs),
        capture_output=True, text=True).stdout
    base = os.path.basename(source)
    where = {}
    entries = []
    for line in out.splitlines():
        try:
            parsed = json.loads(line)
        except ValueError:
            continue
        entries += parsed if isinstance(parsed, list) else [parsed]
    for entry in entries:
        # The outermost frame in the kernel file is where the loop was
        # written; the frames inside come from RAJA or the lambdas.
        for frame in reversed(entry.get("Symbol", [])):
            if os.path.basename(frame.get("FileName", "")) == base:
                v = variant_of(frame.get("Line", 0), cases)
                if v:
                    where[int(entry["Address"], 16)] = v
                break
    for d in found:
        votes = collections.Counter(
            where[a] for a, _, _ in d["insns"][d["loop"][0]:d["loop"][1] + 1]
            if a in where)
        d["variant"] = votes.most_common(1)[0][0] if votes else None


def analyse(obj, only=None):
    """Innermost loops of \\p obj; \\p only filters functions by name."""
    so = shared(obj)
    result = []
    for name, insns in disassemble(so):
        if only and not only(name):
            continue
        for loop in loops(insns):
            d = describe(insns, *loop)
            d.update(func=name, insns=insns, loop=loop, so=so)
            result.append(d)
    return result


def cxx_command(build, source):
    with open(os.path.join(build, "compile_commands.json")) as f:
        for entry in json.load(f):
            if os.path.realpath(entry["file"]) == os.path.realpath(source):
                return shlex.split(entry["command"]), entry["directory"]
    sys.exit("no compile command for " + source)


def compile_all(group, kernel, args):
    """Compiles the variants of one kernel; returns {variant: object}."""
    out = os.path.join(args.out, group)
    os.makedirs(out, exist_ok=True)
    base = os.path.join(SRC, group, kernel)
    march = "-march=" + args.march
    objs = {}

    source = base + "-Seq.cpp"
    obj = os.path.join(out, kernel + "-Seq.cpp.o")
    if not newer(obj, source, base + ".hpp"):
        cmd, cwd = cxx_command(args.build, source)
        keep, skip = [], False
        for a in cmd:
            if skip:
                skip = False
            elif a == "-o":
                skip = True
            elif not a.startswith("-march=") and a != source and a != "-c":
                keep.append(a)
        run(keep + [march, "-g", "-c", source, "-o", obj], cwd=cwd)
    objs["C++"] = obj

    obj = os.path.join(out, kernel + ".sverd.o")
    if not newer(obj, base + ".sverd", args.sverdc):
        run([args.sverdc, "-O3", march, "-c", base + ".sverd", "-o", obj])
    objs["Sverd"] = obj

    if os.path.exists(base + ".f90"):
        obj = os.path.join(out, kernel + ".flang.o")
        if not newer(obj, base + ".f90"):
            run(["flang" + LLVM, "-O3", march, "-J", out, "-c", base + ".f90",
                 "-o", obj])
        objs["flang"] = obj
        obj = os.path.join(out, kernel + ".gfortran.o")
        if not newer(obj, base + ".f90"):
            run(["gfortran", "-O3", march, "-J", out, "-c", base + ".f90",
                 "-o", obj])
        objs["gfortran"] = obj
    return objs


def kernel_loops(group, kernel, args):
    objs = compile_all(group, kernel, args)
    source = os.path.join(SRC, group, kernel + "-Seq.cpp")
    cases = case_ranges(source)
    by = {v: [] for v in VARIANTS}
    found = analyse(objs["C++"], lambda n: "runSeqVariant" in n)
    attribute(shared(objs["C++"]), source, found, cases)
    for d in found:
        if d["variant"] in by:
            by[d["variant"]].append(d)
    for v in ("Sverd", "flang", "gfortran"):
        if v in objs:
            by[v] = analyse(objs[v])
    # The repetition loop, the tunings and the dispatch of the C++ file are
    # loops too: only those that compute are kept, and none that calls
    # anything but a math function.
    for v in by:
        real = [d for d in by[v] if not d["other_calls"]]
        if any(d["width"] != "entier" for d in real):
            real = [d for d in real if d["width"] != "entier"]
        by[v] = real
    return by


ORDER = {"zmm": 0, "ymm": 1, "xmm": 2, "scalaire": 3, "entier": 4}


def summary(found):
    """`zmm 9 · scalaire 5` : the loops, widest first."""
    if not found:
        return "aucune boucle"
    parts = []
    for d in sorted(found, key=lambda d: (ORDER[d["width"]], d["first"])):
        s = "%s %d" % (d["width"], d["count"])
        if d["notes"]:
            s += " (%s)" % ", ".join(d["notes"])
        parts.append(s)
    return " · ".join(parts)


def verdict(by):
    """The widest loop of each variant, to sort the kernels."""
    best = {}
    for v, found in by.items():
        if found:
            best[v] = min(found, key=lambda d: ORDER[d["width"]])["width"]
    return best


def main():
    p = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    p.add_argument("kernels", nargs="*", help="groupe/KERNEL (défaut : tous)")
    p.add_argument("--march", default="znver4")
    p.add_argument("--build", default=os.path.join(HERE, "build"),
                   help="build de la suite, pour compile_commands.json")
    p.add_argument("--out", default=os.path.join(HERE, "asm"))
    p.add_argument("--sverdc", default=os.path.join(ROOT, "build", "sverdc"))
    p.add_argument("--report", default=os.path.join(HERE, "ASM.md"))
    p.add_argument("-v", "--verbose", action="store_true",
                   help="désassemble les boucles")
    args = p.parse_args()

    kernels = list(args.kernels)
    if not kernels:
        for group in sorted(os.listdir(SRC)):
            d = os.path.join(SRC, group)
            if os.path.isdir(d):
                kernels += [group + "/" + f[:-6] for f in sorted(os.listdir(d))
                            if f.endswith(".sverd")]

    rows = []
    for name in kernels:
        group, kernel = name.split("/")
        by = kernel_loops(group, kernel, args)
        rows.append((name, by))
        print(name, file=sys.stderr)
        if args.verbose:
            for v in VARIANTS:
                for d in by[v]:
                    print("== %s %s: %s %d  [%s]" % (name, v, d["width"],
                                                     d["count"], d["func"]))
                    a, b = d["loop"]
                    for addr, mn, ops in d["insns"][a:b + 1]:
                        print("    %x: %-14s %s" % (addr, mn, ops))

    if args.kernels:
        for name, by in rows:
            print("## " + name)
            for v in VARIANTS:
                print("- %s : %s" % (v, summary(by[v])))
        return

    with open(args.report, "w") as f:
        f.write("# Boucles internes des kernels, cible `-march=%s`\n\n"
                % args.march)
        f.write("Produit par `bench/rajaperf/asm.py` ; rien n'est exécuté. "
                "Pour chaque variante, ses boucles internes, de la plus "
                "large à la plus étroite : registres (`zmm` 512 bits, `ymm` "
                "256, `xmm` 128, `scalaire`, `entier`) et nombre "
                "d'instructions du corps. Une boucle vectorielle vient "
                "souvent avec sa boucle de reste, plus étroite.\n\n")
        f.write("## Vue d'ensemble : la boucle la plus large de chaque "
                "variante\n\n")
        f.write("| Kernel | " + " | ".join(VARIANTS) + " |\n")
        f.write("|---|" + "---|" * len(VARIANTS) + "\n")
        for name, by in rows:
            best = verdict(by)
            f.write("| %s | %s |\n" % (name, " | ".join(
                best.get(v, "–") for v in VARIANTS)))
        f.write("\n## Détail\n")
        for name, by in rows:
            f.write("\n### %s\n\n" % name)
            for v in VARIANTS:
                f.write("- **%s** : %s\n" % (v, summary(by[v])))


if __name__ == "__main__":
    main()
