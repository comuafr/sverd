#!/usr/bin/env bash
# Sverd benchmarks for an AVX-512 machine. Needs Linux on x86-64, glibc and a
# C++ compiler (g++ or clang++); no LLVM, no root, nothing is installed.
#
#   ./run.sh            about 25 minutes
#   ./run.sh --quick    about 6 minutes, without the largest matrices
#   ./run.sh --build-only  every build, AVX-512 or not, and no measure
#
# Other settings: CXX=<compiler>, BENCH_CPU=<core>, BENCH_AVX2=1 (the AVX2
# builds too, on a machine that has AVX-512), BENCH_SIZES="200 1000" and
# BENCH_KERNELS="dot spmv" (only those).
# Everything to send back is in one text file, whose name is printed last.
set -u
export LC_ALL=C
cd "$(dirname "${BASH_SOURCE[0]}")" || exit 1
here=$PWD

die() { echo "run.sh: $*" >&2; exit 1; }

quick=0
build_only=0
case "${1:-}" in
  "") ;;
  --quick) quick=1 ;;
  --build-only) build_only=1 ;;
  *) die "unknown argument '$1' (--quick or --build-only)" ;;
esac

[ "$(uname -s)" = Linux ] || die "this needs Linux"
[ "$(uname -m)" = x86_64 ] || die "this needs an x86-64 processor"

if [ -z "${CXX:-}" ]; then
  for c in g++ clang++ c++ icpx; do
    command -v "$c" > /dev/null 2>&1 && CXX=$c && break
  done
fi
[ -n "${CXX:-}" ] || die "no C++ compiler found; set CXX=<compiler>"

has() {
  local f
  for f in "$@"; do
    grep -m1 '^flags' /proc/cpuinfo | grep -qw -- "$f" || return 1
  done
}
flavours=()
if [ "$build_only" = 1 ]; then
  flavours=(avx512-256 avx512-512 avx2)
elif has avx512f avx512bw avx512cd avx512dq avx512vl; then
  flavours=(avx512-256 avx512-512)
  [ "${BENCH_AVX2:-0}" = 1 ] && flavours+=(avx2)
elif has avx2 fma bmi2; then
  echo "run.sh: this processor has no AVX-512: only the AVX2 builds run" >&2
  flavours=(avx2)
else
  die "this processor has neither AVX-512 nor AVX2"
fi

# One core, the last this shell may use: the first ones serve interrupts.
pin=()
if command -v taskset > /dev/null 2>&1; then
  cpu=${BENCH_CPU:-$(taskset -cp $$ | sed 's/.*[:, -]//')}
  taskset -c "$cpu" true 2> /dev/null && pin=(taskset -c "$cpu")
fi

build=$(mktemp -d "${TMPDIR:-/tmp}/sverd-bench.XXXXXX") || exit 1
trap 'rm -rf "$build"' EXIT
trap 'exit 130' INT TERM

model=$(grep -m1 '^model name' /proc/cpuinfo | sed 's/.*: //')
slug=$(echo "$model" | tr -cs 'A-Za-z0-9' '-' | sed 's/^-*//; s/-*$//')
out=$here/results/$(date +%Y%m%d-%H%M%S)-$slug.txt
if [ "$build_only" = 1 ]; then
  out=$build/results.txt
else
  mkdir -p "$here/results" || exit 1
fi

machine() {
  echo "== machine"
  echo "model: $model"
  echo "kernel: $(uname -r)"
  echo "compiler: $("$CXX" --version | head -1)"
  echo "core: ${cpu:-not pinned}"
  echo "load: $(cut -d' ' -f1-3 /proc/loadavg)"
  local g=/sys/devices/system/cpu/cpu${cpu:-0}/cpufreq
  echo "governor: $(cat "$g/scaling_governor" 2> /dev/null || echo unknown)"
  echo "max frequency (kHz): $(cat "$g/cpuinfo_max_freq" 2> /dev/null || echo unknown)"
  echo "flags: $(grep -m1 '^flags' /proc/cpuinfo | tr ' ' '\n' | grep -E 'avx|fma|amx|hypervisor' | tr '\n' ' ')"
  lscpu 2> /dev/null | grep -E '^(CPU\(s\)|Thread|Core|Socket|NUMA node\(s\)|L1d|L2|L3|CPU (max )?MHz)'
  local c
  for c in /sys/devices/system/cpu/cpu"${cpu:-0}"/cache/index*; do
    [ -r "$c/size" ] &&
      echo "cache L$(cat "$c/level") $(cat "$c/type"): $(cat "$c/size"), $(cat "$c/ways_of_associativity") ways"
  done
  cat asm/VERSION
  echo "repository: $(git rev-parse --short HEAD 2> /dev/null || echo unknown)"
  echo "options: quick=$quick"
}
machine > "$out"

echo "building with $CXX..."
"$CXX" -O2 -std=c++17 -c dgemm.cpp -o "$build/dgemm.o" || die "dgemm.cpp does not compile"
"$CXX" -O2 -std=c++17 -c ../harness/driver.cpp -o "$build/driver.o" || die "driver.cpp does not compile"

# link <main object> <assembly> <program>: a failure leaves the program out
# and says so in the results.
link() {
  "$CXX" "$1" "$2" -o "$3" -lmvec -lm 2> "$build/log" ||
    "$CXX" "$1" "$2" -o "$3" -lm 2> "$build/log" ||
    { echo "skipped: ${2#asm/} does not link: $(head -1 "$build/log")" | tee -a "$out" >&2; }
}
kernels=${BENCH_KERNELS-daxpy dot norm expsum prefix stencil dgemm spmv nbody integrate transpose}
for f in "${flavours[@]}"; do
  for s in asm/"$f"/dgemm.*.s; do
    v=$(basename "$s" .s)
    link "$build/dgemm.o" "$s" "$build/$f.matrix.${v#dgemm.}"
  done
  for k in $kernels; do
    for v in sverd clang gfortran flang; do
      link "$build/driver.o" "asm/$f/$k.$v.s" "$build/$f.kernel.$k.$v"
    done
  done
done

if [ "$build_only" = 1 ]; then
  grep '^skipped' "$out" && exit 1
  echo "$(ls "$build" | grep -cE 'matrix|kernel') programs built, none run"
  exit 0
fi

start=$SECONDS
progress() { printf '\r%-70s' "[$(((SECONDS - start) / 60)) min] $*" >&2; }

# The rounds go through every program in turn: a slow moment of the machine
# does not fall on one of them only.
if [ "$quick" = 1 ]; then
  sizes="200 1000 2000"; rounds=1
else
  sizes="200 500 1000 2000 4000"; rounds=2
fi
sizes=${BENCH_SIZES-$sizes}
echo "== matrix product: vectors variant n seconds gflops checksum" >> "$out"
for round in $(seq $rounds); do
  for n in $sizes; do
    [ "$n" = 4000 ] && [ "$round" -gt 1 ] && continue
    for f in "${flavours[@]}"; do
      for p in "$build/$f".matrix.*; do
        [ -x "$p" ] || continue
        v=${p##*.matrix.}
        progress "matrix product, n=$n, $f, $v"
        r=$("${pin[@]+"${pin[@]}"}" "$p" "$n") || r="$n failed"
        echo "$f $v $r" >> "$out"
      done
    done
  done
done

echo "== kernels: vectors variant kernel size n ns/unit checksum" >> "$out"
for round in $(seq $rounds); do
  for k in $kernels; do
    for size in small large; do
      for f in "${flavours[@]}"; do
        for v in sverd clang gfortran flang; do
          p=$build/$f.kernel.$k.$v
          [ -x "$p" ] || continue
          progress "$k, $size, $f, $v"
          r=$("${pin[@]+"${pin[@]}"}" "$p" "$k" "$size") || r="$k $size failed"
          echo "$f $v $r" >> "$out"
        done
      done
    done
  done
done
printf '\r%-70s\r' "" >&2
echo "load at the end: $(cut -d' ' -f1-3 /proc/loadavg); $((SECONDS - start)) s" >> "$out"

# Best of the rounds, in tables; and every build of a kernel must have
# computed the same thing.
summary() {
  awk '
    /^== / { part = $2; next }
    part == "matrix" && NF == 6 {
      key = $1 " " $2; id = key " " $3
      if (!(key in seen)) { seen[key] = 1; row[++nr] = key }
      if (!($3 in sz)) { sz[$3] = 1; col[++nc] = $3 }
      if ($5 > best[id]) best[id] = $5
      same("matrix product n=" $3, $6, key)
    }
    part == "kernels:" && NF == 7 {
      k = $3 " " $4; id = k " " $1 " " $2
      if (!(k in kseen)) { kseen[k] = 1; krow[++kr] = k }
      c = $1 " " $2
      if (!(c in cseen)) { cseen[c] = 1; kcol[++kc] = c }
      if (!(id in t) || $6 < t[id]) t[id] = $6
      same($3 " " $4, $7, c)
    }
    function same(what, x, who,   d, m) {
      if (!(what in ref)) { ref[what] = x; return }
      d = x - ref[what]; if (d < 0) d = -d
      m = ref[what] < 0 ? -ref[what] : ref[what]
      if (d > 1e-9 * m) bad[++nb] = what ", " who ": " x " instead of " ref[what]
    }
    END {
      print "== summary"
      print "matrix product, GFlop/s (higher is better)"
      printf "%-12s %-14s", "vectors", "variant"
      for (j = 1; j <= nc; ++j) printf " %8s", "n=" col[j]
      print ""
      for (i = 1; i <= nr; ++i) {
        split(row[i], w, " ")
        printf "%-12s %-14s", w[1], w[2]
        for (j = 1; j <= nc; ++j) {
          id = row[i] " " col[j]
          printf " %8s", (id in best) ? sprintf("%.1f", best[id]) : "-"
        }
        print ""
      }
      print ""
      print "kernels, ns per unit of work (lower is better)"
      printf "%-16s", "kernel"
      for (j = 1; j <= kc; ++j) { c = kcol[j]; sub(/ /, ":", c); printf " %20s", c }
      print ""
      for (i = 1; i <= kr; ++i) {
        printf "%-16s", krow[i]
        for (j = 1; j <= kc; ++j) {
          id = krow[i] " " kcol[j]
          printf " %20s", (id in t) ? sprintf("%.4f", t[id]) : "-"
        }
        print ""
      }
      print ""
      if (nb == 0) print "checksums: all agree"
      for (i = 1; i <= nb; ++i) print "CHECKSUM DIFFERS: " bad[i]
    }' "$1"
}
summary "$out" > "$build/summary"
cat "$build/summary" >> "$out"
cat "$build/summary"
grep -q ' failed$' "$out" && echo "some runs failed: they are marked 'failed' in the results"
echo
echo "Done. Please send back this file:"
echo "  $out"
