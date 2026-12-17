#!/usr/bin/env python3
"""The version of Sverd, which the tags of git give (plan D97).

  version.py           the version of this source: 0.2.0 on the tag v0.2.0,
                       0.2.1-dev.3+1a2b3c4 three commits later
  version.py --next    the version to publish, or nothing: it is asked for by
                       a line `Version: patch`, `Version: minor` or `Version:
                       major` in the message of a commit since the last tag
                       (the greatest, if there are several)
  version.py --notes   the subjects of the commits since the last tag

SVERD_VERSION, where git cannot answer (a container without it), gives the
version. A source without git nor tag is 0.0.0-dev. --source <dir> reads
another repository."""
import argparse
import os
import re
import subprocess
import sys

PARTS = ["major", "minor", "patch"]


def git(source, *args):
    try:
        p = subprocess.run(["git", "-C", source, *args], capture_output=True, text=True)
    except OSError:
        return None
    return p.stdout.strip() if p.returncode == 0 else None


def last_tag(source):
    """(tag, [major, minor, patch]) of the last version before HEAD."""
    tag = git(source, "describe", "--tags", "--abbrev=0", "--match", "v[0-9]*")
    if tag is None:
        return None
    m = re.fullmatch(r"v(\d+)\.(\d+)\.(\d+)", tag)
    if not m:
        sys.exit(f"version.py: the tag '{tag}' is not a version, v<major>.<minor>.<patch>")
    return tag, [int(n) for n in m.groups()]


def raised(numbers, part):
    """0.1.4 raised by `minor` is 0.2.0."""
    i = PARTS.index(part)
    return numbers[:i] + [numbers[i] + 1] + [0] * (2 - i)


def text(numbers):
    return ".".join(map(str, numbers))


def version(source):
    if given := os.environ.get("SVERD_VERSION"):
        return given
    commit = git(source, "rev-parse", "--short=7", "HEAD")
    if commit is None:
        return "0.0.0-dev"
    last = last_tag(source)
    if last is None:  # a clone without the tags
        return f"0.0.0-dev+{commit}"
    tag, numbers = last
    count = git(source, "rev-list", "--count", f"{tag}..HEAD")
    if count == "0":
        return text(numbers)
    return f"{text(raised(numbers, 'patch'))}-dev.{count}+{commit}"


def following(source):
    last = last_tag(source)
    if last is None:
        sys.exit("version.py: no tag of a version to start from")
    tag, numbers = last
    asked = []
    for line in (git(source, "log", "--format=%B", f"{tag}..HEAD") or "").splitlines():
        if m := re.fullmatch(r"Version:\s*(\S+)\s*", line):
            if m[1] not in PARTS:
                sys.exit(f"version.py: 'Version: {m[1]}' in a commit: expected patch, minor or major")
            asked.append(m[1])
    return text(raised(numbers, min(asked, key=PARTS.index))) if asked else None


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--next", action="store_true")
    parser.add_argument("--notes", action="store_true")
    parser.add_argument("--source", default=os.path.join(os.path.dirname(os.path.abspath(__file__)), ".."))
    args = parser.parse_args()
    if args.next:
        if found := following(args.source):
            print(found)
    elif args.notes:
        last = last_tag(args.source)
        since = [f"{last[0]}..HEAD"] if last else []
        print(git(args.source, "log", "--format=- %s", *since) or "")
    else:
        print(version(args.source))


main()
