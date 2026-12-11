"""The lit format of the torture suite: see README.md."""
import os
import resource
import shutil
import subprocess

import lit.formats
import lit.Test

OPTION_SETS = [
    ["-O0"],
    ["-O0", "-fno-checks"],
    ["-O1"],
    ["-O2"],
    ["-O2", "-fchecks", "-g"],
    ["-O3"],
    ["-O3", "-march=native"],
]

# The sets with the debug checks on.
PANIC_SETS = [
    ["-O0"],
    ["-O1", "-fchecks"],
    ["-O2", "-fchecks"],
    ["-O3", "-fchecks", "-march=native"],
]


def _no_core():
    # A panic aborts. A core limit of 1 keeps the kernel from handing the
    # dump to a crash reporter, which takes seconds per test.
    resource.setrlimit(resource.RLIMIT_CORE, (1, 1))


def _directives(source, key):
    marker = "// " + key + ":"
    out = []
    for line in source.splitlines():
        at = line.find(marker)
        if at >= 0:
            out.append(line[at + len(marker):].strip())
    return out


class Torture(lit.formats.TestFormat):
    def __init__(self, sverdc):
        self.sverdc = sverdc

    def getTestsInDirectory(self, testSuite, path_in_suite, litConfig, localConfig):
        directory = testSuite.getSourcePath(path_in_suite)
        in_modules = "modules" in path_in_suite
        for name in sorted(os.listdir(directory)):
            if not name.endswith(".sverd"):
                continue
            # A case of modules/ is a directory: main.sverd and what it imports.
            if in_modules and name != "main.sverd":
                continue
            yield lit.Test.Test(testSuite, path_in_suite + (name,), localConfig)

    def _run(self, args, timeout):
        try:
            r = subprocess.run(args, capture_output=True, text=True, errors="replace", timeout=timeout,
                               preexec_fn=_no_core)
            return r.returncode, r.stdout, r.stderr
        except subprocess.TimeoutExpired:
            return "timeout", "", ""

    def execute(self, test, litConfig):
        source_path = test.getSourcePath()
        source = open(source_path).read()
        work = test.getExecPath() + ".dir"
        shutil.rmtree(work, ignore_errors=True)
        os.makedirs(work)
        try:
            if "reject" in test.path_in_suite:
                return self._reject(source_path, source)
            if "panic" in test.path_in_suite:
                return self._panic(source_path, source, work)
            return self._execute(test, source_path, source, work)
        finally:
            shutil.rmtree(work, ignore_errors=True)

    def _reject(self, source_path, source):
        expected = _directives(source, "error")
        if not expected:
            return lit.Test.UNRESOLVED, "no '// error: text' line in the test"
        rc, out, err = self._run([self.sverdc, source_path, "-o", os.devnull], 120)
        if rc != 1:
            return lit.Test.FAIL, "the compiler must refuse the program with status 1, got %s\n%s" % (rc, err)
        for text in expected:
            if text not in err:
                return lit.Test.FAIL, "missing error: %s\n%s" % (text, err)
        return lit.Test.PASS, ""

    def _panic(self, source_path, source, work):
        expected = _directives(source, "panic")
        if not expected:
            return lit.Test.UNRESOLVED, "no '// panic: text' line in the test"
        for options in PANIC_SETS:
            exe = os.path.join(work, "t")
            what = " ".join(options)
            rc, out, err = self._run([self.sverdc, *options, source_path, "-o", exe], 300)
            if rc != 0:
                return lit.Test.FAIL, "[%s] does not compile (status %s)\n%s" % (what, rc, err)
            rc, out, err = self._run([exe], 60)
            # A panic aborts: the status is that of a signal.
            if rc == "timeout" or rc >= 0:
                return lit.Test.FAIL, "[%s] exit status %s, expected a panic\n%s%s" % (what, rc, out, err)
            for text in expected:
                if text not in err:
                    return lit.Test.FAIL, "[%s] missing in the panic message: %s\n%s" % (what, text, err)
        return lit.Test.PASS, ""

    def _execute(self, test, source_path, source, work):
        expected = _directives(source, "stdout")
        sets = [list(s) for s in OPTION_SETS]
        if "modules" in test.path_in_suite:
            sets += [s + ["--build-dir", os.path.join(work, "b%d" % i)] for i, s in enumerate(OPTION_SETS)]
        first = None
        for options in sets:
            exe = os.path.join(work, "t")
            what = " ".join(options)
            rc, out, err = self._run([self.sverdc, *options, source_path, "-o", exe], 300)
            if rc != 0:
                return lit.Test.FAIL, "[%s] does not compile (status %s)\n%s" % (what, rc, err)
            rc, out, err = self._run([exe], 60)
            if rc != 0:
                return lit.Test.FAIL, "[%s] exit status %s, expected 0\n%s%s" % (what, rc, out, err)
            if expected and out.splitlines() != expected:
                return lit.Test.FAIL, "[%s] standard output:\n%s\nexpected:\n%s" % (what, out, "\n".join(expected))
            if first is None:
                first = out
            elif out != first:
                return lit.Test.FAIL, "[%s] standard output differs from that of %s:\n%s\n--- against\n%s" % (
                    what, " ".join(sets[0]), out, first)
        return lit.Test.PASS, ""


