#!/bin/sh
# What tools/version.py says along a history, in a repository made here:
#
#   test/version.sh <python>
set -eu
python=$1
script=$(realpath "$(dirname "$0")/../tools/version.py")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cd "$work"
unset SVERD_VERSION GIT_DIR GIT_WORK_TREE
export GIT_AUTHOR_NAME=a GIT_AUTHOR_EMAIL=a@example.com GIT_COMMITTER_NAME=a GIT_COMMITTER_EMAIL=a@example.com
export GIT_CEILING_DIRECTORIES="$work" GIT_CONFIG_GLOBAL=/dev/null

say() { "$python" "$script" --source . "$@"; }
is() { # <expected> <arguments>
  expected=$1
  shift
  got=$(say "$@")
  test "$got" = "$expected" || { echo "version.py $*: '$got', not '$expected'" >&2; exit 1; }
}
commit() { git commit -q --allow-empty -m "$1"; }
hash() { git rev-parse --short=7 HEAD; }

is 0.0.0-dev # no git
git init -q .
commit first
is "0.0.0-dev+$(hash)" # no tag
if say --next 2> err; then exit 1; fi
grep -q "no tag" err
git tag v0.1.4
is 0.1.4
is "" --next
commit second
is "0.1.5-dev.1+$(hash)"
is "" --next # nobody asked
commit "third

Version: patch"
is "0.1.5-dev.2+$(hash)"
is 0.1.5 --next
commit "fourth, that says Version: major in its text

Version: minor"
commit fifth
is 0.2.0 --next # the greatest of those asked
is "- fifth
- fourth, that says Version: major in its text
- third
- second" --notes
git tag latest # not a version
is 0.2.0 --next
git tag v0.2.0
is 0.2.0
is "" --next # already published
commit "sixth

Version: major"
is 1.0.0 --next
SVERD_VERSION=7.8.9 is 7.8.9
commit "seventh

Version: 3.0"
if say --next 2> err; then exit 1; fi
grep -q "expected patch, minor or major" err
git tag v1.x
commit eighth
if say 2> err; then exit 1; fi
grep -q "is not a version" err
echo "the versions are right"
