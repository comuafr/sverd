#!/bin/sh
# Fetches the RAJA Performance Suite fork at the commit named in PIN, into
# src/ next to this script. A git submodule cannot do it: this repository
# names its objects with SHA-256, the fork with SHA-1.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
url=$(sed -n 's/^url *= *//p' "$here/PIN")
commit=$(sed -n 's/^commit *= *//p' "$here/PIN")
if [ ! -d "$here/src/.git" ]; then
  git clone --no-checkout "$url" "$here/src"
fi
git -C "$here/src" fetch --quiet origin "$commit"
git -C "$here/src" checkout --quiet --detach "$commit"
git -C "$here/src" submodule update --quiet --init --recursive --depth 1
echo "RAJAPerf at $(git -C "$here/src" rev-parse --short HEAD) in $here/src"
