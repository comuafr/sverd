# Test suite of sverdc: lit + FileCheck (plan §10).
#
#   cmake --build build --target check-sverd
#   lit-23 -sv test --param sverdc=$PWD/build/sverdc
import os

import lit.formats

config.name = "Sverd"
config.test_format = lit.formats.ShTest(execute_external=False)
config.suffixes = [".sverd"]
config.test_source_root = os.path.dirname(__file__)

root = os.path.dirname(config.test_source_root)
sverdc = lit_config.params.get("sverdc", os.path.join(root, "build", "sverdc"))
tools = lit_config.params.get("llvm_tools_dir", "/usr/lib/llvm-23/bin")
config.test_exec_root = os.path.join(os.path.dirname(sverdc), "test")

if not os.path.exists(sverdc):
    lit_config.fatal("sverdc not found at %s; build it first" % sverdc)

# Before `%sverdc`, of which nothing is a prefix.
config.substitutions.append(("%sverd-build", os.path.dirname(sverdc)))
config.substitutions.append(("%sverd-lsp", os.path.join(os.path.dirname(sverdc), "sverd-lsp")))
config.substitutions.append(("%sverdc", sverdc))
config.substitutions.append(("%rt", os.path.join(os.path.dirname(sverdc), "libsverd_rt.a")))
for tool in ["FileCheck", "not", "opt", "clang"]:
    config.substitutions.append(("%" + tool, os.path.join(tools, tool)))
config.excludes = ["Inputs"]
# The variant of OpenBLAS (plan §13, point 71): lit passes to the tests only
# the variables it knows.
if "OPENBLAS_CORETYPE" in os.environ:
    config.environment["OPENBLAS_CORETYPE"] = os.environ["OPENBLAS_CORETYPE"]

# The tests that call Fortran (plan §3.15) need a Fortran compiler.
import shutil

gfortran = shutil.which("gfortran")
if gfortran:
    config.available_features.add("gfortran")
    config.substitutions.append(("%gfortran", gfortran))

# The test that calls CBLAS (plan §9, M5) needs `cblas.h` and OpenBLAS:
# those of the system (`libopenblas-dev`), or under the prefix that
# `SVERD_CBLAS` names (the `usr` of an extracted package).
import glob


def find_cblas():
    prefixes = [os.environ.get("SVERD_CBLAS"), "/usr"]
    for prefix in [p for p in prefixes if p]:
        headers = [
            h
            for pattern in ("include/cblas.h", "include/*/cblas.h", "include/*/*/cblas.h")
            for h in glob.glob(os.path.join(prefix, pattern))
        ]
        libs = [
            l
            for pattern in ("lib/libopenblas.so", "lib64/libopenblas.so", "lib/*/libopenblas.so", "lib/*/*/libopenblas.so")
            for l in glob.glob(os.path.join(prefix, pattern))
        ]
        if headers and libs:
            return os.path.dirname(headers[0]), os.path.dirname(libs[0])
    return None


if "SVERD_CBLAS" in os.environ:
    config.environment["SVERD_CBLAS"] = os.environ["SVERD_CBLAS"]
cblas = find_cblas()
if cblas:
    config.available_features.add("cblas")
    config.substitutions.append(("%cblas_inc", cblas[0]))
    config.substitutions.append(("%cblas_lib", cblas[1]))

# The library of SQLite, for the module `sqlite`; its header is not needed.
sqlite = [
    l
    for pattern in ("/usr/lib/libsqlite3.so*", "/usr/lib64/libsqlite3.so*", "/usr/lib/*/libsqlite3.so*")
    for l in sorted(glob.glob(pattern))
]
if sqlite:
    config.available_features.add("sqlite")
    config.substitutions.append(("%sqlite_lib", "-l:" + os.path.basename(sqlite[0])))

# A server of PostgreSQL that the tests may use: SVERD_PG says how to reach
# it, as `host=localhost user=... password=... dbname=...`.
libpq = [
    l
    for pattern in ("/usr/lib/libpq.so*", "/usr/lib64/libpq.so*", "/usr/lib/*/libpq.so*")
    for l in sorted(glob.glob(pattern))
]
if os.environ.get("SVERD_PG") and libpq:
    config.environment["SVERD_PG"] = os.environ["SVERD_PG"]
    config.available_features.add("postgres")
    config.substitutions.append(("%postgres_lib", "-l:" + os.path.basename(libpq[0])))

# A test of a file that may not be read says nothing when run as root.
if hasattr(os, "geteuid") and os.geteuid() != 0:
    config.available_features.add("non-root")

# NumPy, for the test that exchanges `.npy` files with it: that of the
# Python given by SVERD_PYTHON, or of the one that runs lit.
import subprocess
import sys

python = os.environ.get("SVERD_PYTHON", sys.executable)
config.substitutions.append(("%python", python))
if subprocess.run([python, "-c", "import numpy"], capture_output=True).returncode == 0:
    config.available_features.add("numpy")

# CMake, for the test of the installation.
if shutil.which("git"):
    config.available_features.add("git")
if shutil.which("cmake") and os.path.exists(os.path.join(os.path.dirname(sverdc), "cmake_install.cmake")):
    config.available_features.add("cmake")

# Node.js, for the test of the VS Code extension.
node = shutil.which("node")
if node:
    config.available_features.add("node")
    config.substitutions.append(("%node", node))
