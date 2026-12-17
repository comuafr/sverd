#!/bin/sh
# Makes the archive of a release: sverd-<version>-linux-<machine>.tar.xz, with
# LLVM inside the programs, which then need the C library only.
#
#   tools/package.sh <output directory>
#
# To be run in a container of Ubuntu 22.04, the oldest system that has the
# packages of this LLVM: what is built with a C library runs with the later
# ones. `docker run --rm -e SVERD_VERSION="$(tools/version.py)" -v "$PWD":/src:ro -v "$PWD/dist":/out ubuntu:22.04
# sh /src/tools/package.sh /out` does it (plan D95).
set -eu
out=$(realpath "$1")
source=$(realpath "$(dirname "$0")/..")
llvm=23

if ! command -v clang++-$llvm > /dev/null; then
  export DEBIAN_FRONTEND=noninteractive
  apt-get update -qq
  apt-get install -y -qq ca-certificates wget lsb-release > /dev/null
  wget -qO /etc/apt/trusted.gpg.d/apt.llvm.org.asc https://apt.llvm.org/llvm-snapshot.gpg.key
  codename=$(lsb_release -cs)
  echo "deb https://apt.llvm.org/$codename/ llvm-toolchain-$codename-$llvm main" > /etc/apt/sources.list.d/llvm.list
  apt-get update -qq
  apt-get install -y -qq clang-$llvm lld-$llvm llvm-$llvm-dev libclang-$llvm-dev \
    libclang-common-$llvm-dev libomp-$llvm-dev libpolly-$llvm-dev zlib1g-dev libzstd-dev \
    ninja-build cmake python3 xz-utils > /dev/null
fi

build=$(mktemp -d)
cmake -S "$source" -B "$build" -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_C_COMPILER=clang-$llvm -DCMAKE_CXX_COMPILER=clang++-$llvm \
  -DCMAKE_EXE_LINKER_FLAGS=-fuse-ld=lld -DSVERD_STATIC_LLVM=ON
cmake --build "$build" ${JOBS:+-j$JOBS}
(cd "$build" && cpack)

# Nothing but the C library, and the licences of what is inside.
if ldd "$build/sverdc" "$build/sverd-lsp" | grep "=>" | grep -vE "lib(c|m|dl|pthread|rt)\.so"; then
  echo "package.sh: the programs need a library that is not of the system" >&2
  exit 1
fi
for package in libclang-common-$llvm-dev zlib1g-dev libzstd-dev; do
  tar -tf "$build"/sverd-*.tar.xz | grep -q "/licenses/$package.txt"
done
cp "$build"/sverd-*.tar.xz "$build"/sverd.vsix "$out"
