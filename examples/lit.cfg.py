# The examples (examples/README.md): each `main.sverd` is a lit test that
# builds the program and its C, C++ and Fortran references, runs the four
# and compares what they wrote.
#
#   lit-23 -v examples --param sverdc=$PWD/build/sverdc
#
# The configuration is that of the test suite, with its features (`numpy`,
# `gfortran`) and substitutions, and a C++ compiler more.
import os

_here = os.path.dirname(os.path.abspath(__file__))
_suite = os.path.join(os.path.dirname(_here), "test", "lit.cfg.py")
exec(compile(open(_suite).read(), _suite, "exec"))

config.name = "Sverd examples"
config.test_source_root = _here
config.test_exec_root = os.path.join(os.path.dirname(sverdc), "examples")
config.excludes = ["common"]
config.substitutions.append(("%cxx", os.path.join(tools, "clang++")))
