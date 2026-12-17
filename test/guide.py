#!/usr/bin/env python3
"""Compiles and runs every program of the guide (docs/guide/*.md), and
compares what it writes with what the page shows.

  guide.py [--sverdc build/sverdc] [--update] [chapter.md ...]

A block ```sverd is a whole program: it is compiled at -O0 and at -O2, and
run. The block ```text that follows it (a ```bash may come between) is what it
writes, exactly; a program without one writes nothing. A comment before the block, which the reader does
not see, says what is different:

  <!-- sverdc: -O3 -fthreads -->   these options, and this compilation only
  <!-- refused -->                 sverdc refuses it: the text is its message
  <!-- panics -->                  it stops on a panic, at -O0: the text is all
                                   that it writes
  <!-- file: geom.sverd -->        a file that the programs after it use, in
                                   any language: nothing is compiled
  <!-- run: cc -c mean.c -->       a command to run before the compilation, or
                                   once the file is written
  <!-- needs: gfortran -->         left out on a machine without this command;
                                   `cblas`, `numpy` and `sqlite` are the
                                   libraries

Several comments may follow one another. The files of a chapter share a
directory, where a program is `essai.sverd`. --update writes what the
programs give in the pages, to be read again before it is committed."""
import argparse
import concurrent.futures
import glob
import os
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
REPOSITORY = "https://github.com/comuafr/sverd/blob/main/"
DIRECTIVE = re.compile(r"<!--\s*(sverdc|refused|panics|file|run|needs)\s*(?::\s*(.*?))?\s*-->$")


def blocks(lines):
    """(line, language, text, directives, first, last) of each fenced block."""
    out, notes, i = [], [], 0
    while i < len(lines):
        line = lines[i].rstrip("\n")
        if m := DIRECTIVE.match(line):
            notes.append((m[1], m[2] or ""))
        elif line.startswith("```"):
            first = i + 1
            last = next(k for k in range(first, len(lines)) if lines[k].startswith("```"))
            out.append((i + 1, line[3:].strip(), "".join(lines[first:last]), notes, first, last))
            notes, i = [], last
        elif line.strip():
            if notes:
                sys.exit(f"line {i + 1}: a comment that says how to run a program is not before one")
        i += 1
    return out


def find_blas():
    """The directory of OpenBLAS: of the system, or under SVERD_CBLAS (as in
    lit.cfg.py)."""
    for prefix in filter(None, [os.environ.get("SVERD_CBLAS"), "/usr"]):
        for pattern in ("lib", "lib64", "lib/*", "lib/*/*"):
            if found := glob.glob(os.path.join(prefix, pattern, "libopenblas.so")):
                return os.path.dirname(found[0])
    return None


BLAS = find_blas()
SQLITE = [l for d in ("lib", "lib64", "lib/*") for l in glob.glob(f"/usr/{d}/libsqlite3.so*")]


def have(need):
    if need == "numpy":
        python = os.environ.get("SVERD_PYTHON", sys.executable)
        return subprocess.run([python, "-c", "import numpy"], capture_output=True).returncode == 0
    if need == "sqlite":
        return bool(SQLITE)
    return BLAS is not None if need == "cblas" else shutil.which(need) is not None


class Wrong(Exception):
    pass


def run(args, cwd, env=None):
    p = subprocess.run(args, cwd=cwd, env=env, capture_output=True, text=True, timeout=120)
    return p.returncode, p.stdout, p.stderr


def commands(notes, cwd, sverdc):
    env = dict(os.environ, PATH=os.path.dirname(sverdc) + ":" + os.environ["PATH"])
    for kind, command in notes:
        if kind == "run":
            status, out, err = run(["sh", "-c", command], cwd, env)
            if status:
                raise Wrong(f"the command '{command}' fails:\n{out}{err}")


def program(text, notes, cwd, sverdc):
    """What the page is to show for this program."""
    kinds = dict(notes)
    with open(os.path.join(cwd, "essai.sverd"), "w") as f:
        f.write(text)
    commands(notes, cwd, sverdc)
    given = kinds.get("sverdc")
    ways = [given.split()] if given is not None else [["-O0"]] if "panics" in kinds else [["-O0"], ["-O2"]]
    env = dict(os.environ, OMP_NUM_THREADS="4")
    if "needs" in kinds and BLAS:
        ways[0].insert(0, "-L" + BLAS)
        env["LD_LIBRARY_PATH"] = BLAS
    if kinds.get("needs") == "sqlite":
        for way in ways:
            way.append("-l:" + os.path.basename(min(SQLITE)))
    seen = None
    for options in ways:
        status, out, err = run([sverdc, *options, "essai.sverd", "-o", "essai"], cwd)
        if "refused" in kinds:
            if status != 1:
                raise Wrong(f"is not refused with {options}")
            got = err
        else:
            if status:
                raise Wrong(f"does not compile with {options}:\n{err}")
            status, out, more = run(["./essai"], cwd, env)
            got = err + out + more
            if ("panics" in kinds) != (status != 0):
                raise Wrong(f"ends with status {status} with {options}:\n{got}")
        if seen is not None and got != seen:
            raise Wrong(f"does not write the same with {options}:\n{got}")
        seen = got
    return seen


def chapter(path, sverdc, update):
    with open(path) as f:
        lines = f.readlines()
    errors, count, left_out, changes = [], 0, 0, []
    with tempfile.TemporaryDirectory() as cwd:
        found = blocks(lines)
        for i, (line, language, text, notes, first, last) in enumerate(found):
            kinds = dict(notes)
            if "file" in kinds:
                with open(os.path.join(cwd, kinds["file"]), "w") as f:
                    f.write(text)
                try:
                    if all(have(v) for k, v in notes if k == "needs"):
                        commands(notes, cwd, sverdc)
                except (Wrong, subprocess.TimeoutExpired) as e:
                    errors.append(f"{path}:{line}: {e}")
                continue
            if language != "sverd":
                continue
            if any(k == "needs" and not have(v) for k, v in notes):
                left_out += 1
                continue
            after = next((b for b in found[i + 1:] if b[1] != "bash"), None)
            shown = after if after and after[1] == "text" else None
            count += 1
            try:
                got = program(text, notes, cwd, sverdc)
            except (Wrong, subprocess.TimeoutExpired) as e:
                errors.append(f"{path}:{line}: the program {e}")
                continue
            if got == (shown[2] if shown else ""):
                continue
            if update and shown:
                changes.append((shown[4], shown[5], got))
            else:
                errors.append(f"{path}:{line}: the program writes\n{got}and the page shows\n{shown[2] if shown else '(nothing)'}")
    for first, last, got in reversed(changes):
        lines[first:last] = [got]
    if changes:
        with open(path, "w") as f:
            f.writelines(lines)
        print(f"{path}: {len(changes)} outputs written")
    return path, errors, count, left_out


def links(paths):
    """The links lead to files that exist. Those out of the guide and the
    examples, which are not installed, are links to the repository."""
    for path in paths:
        text = re.sub(r"```.*?```", "", open(path).read(), flags=re.S)
        for target in re.findall(r"\]\(([^)#\s]+)(?:#[^)]*)?\)", text):
            if target.startswith(REPOSITORY):
                file = os.path.join(ROOT, target[len(REPOSITORY):])
            elif "://" in target:
                continue
            else:
                file = os.path.join(os.path.dirname(path), target)
            if not os.path.exists(file):
                yield f"{path}: the link '{target}' leads nowhere"


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--sverdc", default=os.path.join(ROOT, "build", "sverdc"))
    parser.add_argument("--update", action="store_true")
    parser.add_argument("chapters", nargs="*")
    args = parser.parse_args()
    every = sorted(glob.glob(os.path.join(ROOT, "docs", "guide", "*.md")))
    paths = args.chapters or every
    sverdc = os.path.abspath(args.sverdc)
    failed = total = 0
    with concurrent.futures.ThreadPoolExecutor(4) as pool:
        for path, errors, count, left_out in pool.map(lambda p: chapter(p, sverdc, args.update), paths):
            total += count
            failed += len(errors)
            for e in errors:
                print(e)
            print(f"{os.path.basename(path)}: {count} programs" + (f", {left_out} left out" if left_out else ""))
    for e in links(paths):
        print(e)
        failed += 1
    print(f"{total} programs, {failed} errors")
    return 1 if failed else 0


sys.exit(main())
