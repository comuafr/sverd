#!/usr/bin/env python3
"""Runs Sverd programs with the runtime under AddressSanitizer and
UndefinedBehaviorSanitizer (plan §9, M5b).

The code sverdc generates is not instrumented; the runtime is, and the
allocator and the functions of the C library it calls (memmove, read, write,
fwrite) are those of the sanitizer. So this sees what the library of the
prelude and of `io` can get wrong with memory: a block freed twice or never,
used after it was freed, read or written past its end by the runtime or the
system.

    test/sanitize.py --sverdc build/sverdc [program.sverd ...]

Without programs: those of test/torture/execute. Each is compiled at -O0,
linked with a runtime built here with the sanitizers, and run in a
directory of its own. With --threads, ThreadSanitizer instead, which also
instruments the code of sverdc (through its LLVM IR): for the programs whose
library reads by threads (`io::ahead`). The exit status is 1 when a sanitizer reported
something, or a program did not compile, link or return 0.
"""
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
FLAGS = ["-fsanitize=address,undefined", "-fno-omit-frame-pointer", "-g", "-O1"]
THREAD_FLAGS = ["-fsanitize=thread", "-fno-omit-frame-pointer", "-g", "-O1"]
REPORTS = ("WARNING: ThreadSanitizer", "FATAL: ThreadSanitizer", "ERROR: AddressSanitizer", "ERROR: LeakSanitizer", "runtime error:")


def find_cc(given):
    for name in [given] if given else ["clang-23", "clang", "gcc", "cc"]:
        path = shutil.which(name)
        if path:
            return path
    sys.exit("sanitize.py: no C compiler found")


def build_runtime(cc, work, flags):
    objects = []
    for source in ("sverd_rt.c", "sverd_io.c", "sverd_thread.c", "sverd_process.c",
                   "sverd_net.c"):
        obj = os.path.join(work, source[:-2] + ".o")
        subprocess.run([cc, "-std=c11", "-D_GNU_SOURCE", *flags, "-c",
                        os.path.join(ROOT, "runtime", source), "-o", obj], check=True)
        objects.append(obj)
    return objects


def run_one(sverdc, cc, runtime, program, work, index, include, threads, link):
    name = os.path.splitext(os.path.basename(program))[0]
    here = os.path.join(work, "%d-%s" % (index, name))
    os.makedirs(here)
    obj = os.path.join(here, "t.o")
    exe = os.path.join(here, "t")
    dirs = [flag for d in include for flag in ("-I", d)]
    flags = THREAD_FLAGS if threads else FLAGS
    if threads:
        # The pass of the sanitizer takes the functions that ask for it.
        obj = os.path.join(here, "t.ll")
        r = subprocess.run([sverdc, "-O0", *dirs, "--emit-llvm", program], capture_output=True, text=True)
        with open(obj, "w") as out:
            out.write(re.sub(r"^(define [^{]*?)( !dbg ![0-9]+)? \{$", r"\1 sanitize_thread\2 {", r.stdout, flags=re.M))
    else:
        r = subprocess.run([sverdc, "-O0", *dirs, "-c", program, "-o", obj], capture_output=True, text=True)
    if r.returncode != 0:
        return program, "does not compile", r.stderr
    r = subprocess.run([cc, *flags, obj, *runtime, *link, "-lm", "-o", exe], capture_output=True, text=True)
    if r.returncode != 0:
        return program, "does not link", r.stderr
    env = dict(os.environ, ASAN_OPTIONS="detect_leaks=1:abort_on_error=0",
               UBSAN_OPTIONS="halt_on_error=1:print_stacktrace=1")
    try:
        r = subprocess.run([exe], cwd=here, env=env, stdin=subprocess.DEVNULL,
                           capture_output=True, text=True, errors="replace", timeout=300)
    except subprocess.TimeoutExpired:
        return program, "does not end", ""
    if any(mark in r.stderr for mark in REPORTS):
        return program, "sanitizer report", r.stderr
    if r.returncode != 0:
        return program, "returns %d" % r.returncode, r.stderr
    return program, None, ""


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--sverdc", default=os.path.join(ROOT, "build", "sverdc"))
    parser.add_argument("--cc")
    parser.add_argument("-j", type=int, default=os.cpu_count() or 1)
    parser.add_argument("-I", dest="include", action="append", default=[],
                        help="a directory of modules, passed to sverdc")
    parser.add_argument("--threads", action="store_true", help="ThreadSanitizer instead")
    parser.add_argument("--link", action="append", default=[], help="given to the linker: --link=-lsqlite3")
    parser.add_argument("programs", nargs="*")
    args = parser.parse_args()
    programs = args.programs or sorted(glob.glob(os.path.join(ROOT, "test", "torture", "execute", "*.sverd")))
    cc = find_cc(args.cc)
    failed = 0
    with tempfile.TemporaryDirectory() as work:
        runtime = build_runtime(cc, work, THREAD_FLAGS if args.threads else FLAGS)
        with concurrent.futures.ThreadPoolExecutor(args.j) as pool:
            jobs = [pool.submit(run_one, os.path.abspath(args.sverdc), cc, runtime, os.path.abspath(p), work, i,
                                [os.path.abspath(d) for d in args.include], args.threads, args.link)
                    for i, p in enumerate(programs)]
            for job in jobs:
                program, why, output = job.result()
                if why:
                    failed += 1
                    print("FAIL: %s: %s\n%s" % (os.path.relpath(program, ROOT), why, output[-4000:]))
    print("%d programs, %d failed" % (len(programs), failed))
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
