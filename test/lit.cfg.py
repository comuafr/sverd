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

config.substitutions.append(("%sverdc", sverdc))
config.substitutions.append(("%rt", os.path.join(os.path.dirname(sverdc), "libsverd_rt.a")))
for tool in ["FileCheck", "not", "opt", "clang"]:
    config.substitutions.append(("%" + tool, os.path.join(tools, tool)))
config.excludes = ["Inputs"]

# The tests that call Fortran (plan §3.15) need a Fortran compiler.
import shutil

gfortran = shutil.which("gfortran")
if gfortran:
    config.available_features.add("gfortran")
    config.substitutions.append(("%gfortran", gfortran))
