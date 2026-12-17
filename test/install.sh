#!/bin/sh
# Tries an installed Sverd, on a machine that has a C compiler and no LLVM:
#
#   test/install.sh <sverd-...tar.xz>     an archive, unpacked elsewhere
#   test/install.sh <prefix>              what `cmake --install` wrote
#
# Each part that is found from where the programs are is used once: the
# runtime, the modules, the headers of Clang, OpenMP, the language server.
set -eu
given=$(realpath "$1")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cd "$work"
if [ -d "$given" ]; then
  prefix=$given
else
  # A directory whose name has a space, so that nothing depends on it.
  mkdir "a place"
  tar -xf "$given" -C "a place" --strip-components=1
  prefix="$work/a place"
fi
mkdir bin
ln -s "$prefix/bin/sverdc" bin/sverdc # as in ~/.local/bin
sverdc=$work/bin/sverdc

"$sverdc" --version
test -f "$prefix/share/doc/sverd/guide/README.md"

cat > hello.sverd <<'END'
import fft;
import sort;
import stats;
fn main() -> i32 {
    let mut x = Array::<f64, 1>::new(360);
    for i in 0..360 { x[i] = ((i * 7) % 13) as f64; }
    let y = fft::irfft(fft::rfft(x).view(), 360);
    for i in 0..360 { if abs(y[i] - x[i]) > 1e-12 { return 1; } }
    sort::sort(x);
    println($"hello, {x[359]} {stats::median(x)}");
    return 0;
}
END
for options in "-O0" "-O3" "-O3 -march=native" "--build-dir objects -O2"; do
  "$sverdc" $options hello.sverd -o hello
  test "$(./hello)" = "hello, 12 6"
done

# The headers of the system and those of Clang, and a struct by value, which
# goes through a function in C.
cat > here.h <<'END'
#include <math.h>
#include <stddef.h>
#include <stdint.h>
typedef struct { double x; int32_t n; } pair;
static inline int unused(void) { return 0; }
pair twice(pair p);
END
cat > here.c <<'END'
#include "here.h"
pair twice(pair p) { p.x *= 2; p.n *= 2; return p; }
END
cc -c here.c -o here.o
cat > usec.sverd <<'END'
import c "here.h";
fn main() -> i32 {
    unsafe {
        let p = twice(pair { x: 1.5, n: 4 });
        println($"{p.x} {p.n} {fabs(-3.0)}");
    }
    return 0;
}
END
"$sverdc" -O2 usec.sverd here.o -o usec
test "$(./usec)" = "3 8 3"

# Threads: the program finds the OpenMP runtime by itself.
cat > threads.sverd <<'END'
fn main() -> i32 {
    let mut s = 0.0;
    parallel reduce(+: s) for i in 0..4000000 { s += 1.0 / ((i + 1) as f64 * (i + 1) as f64); }
    println($"{s:F5}");
    return 0;
}
END
"$sverdc" -O3 -fthreads threads.sverd -o threads
test "$(OMP_NUM_THREADS=4 ./threads)" = "1.64493"

# A wrong program is refused.
echo 'fn main() -> i32 { return "a"; }' > wrong.sverd
if "$sverdc" wrong.sverd -o wrong 2> errors; then exit 1; fi
grep -q "wrong.sverd:1:" errors

# The language server: a question, an answer.
say() { printf 'Content-Length: %d\r\n\r\n%s' "${#1}" "$1"; }
{
  say '{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"processId":null,"rootUri":null,"capabilities":{}}}'
  say '{"jsonrpc":"2.0","method":"initialized","params":{}}'
  say "{\"jsonrpc\":\"2.0\",\"method\":\"textDocument/didOpen\",\"params\":{\"textDocument\":{\"uri\":\"file://$work/open.sverd\",\"languageId\":\"sverd\",\"version\":1,\"text\":\"import stats;\\nfn main() -> i32 { return stats::nothing(); }\\n\"}}}"
  sleep 5
  say '{"jsonrpc":"2.0","id":2,"method":"shutdown","params":null}'
  say '{"jsonrpc":"2.0","method":"exit","params":null}'
} | "$prefix/bin/sverd-lsp" > answers 2> server.log || { cat server.log; exit 1; }
grep -q "the module 'stats' exports no function 'nothing'" answers

test -s "$prefix/share/sverd/editors/sverd.vsix"
echo "the installation works"
