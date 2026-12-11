#!/bin/bash
# usage: inc.sh SVERDC DIR [options...]
# Builds DIR/src/main.sverd with --build-dir DIR/b and whole-program, compares the
# two (status, and for a program its output and exit status), prints which modules
# were compiled and the last line of the output.
sv=$1; d=$2; shift 2
rm -f "$d/inc" "$d/whole"
"$sv" -v "$@" --build-dir "$d/b" "$d/src/main.sverd" -o "$d/inc" 2> "$d/inc.err"; a=$?
"$sv" "$@" "$d/src/main.sverd" -o "$d/whole" 2> "$d/whole.err"; b=$?
grep -E '^sverdc: (compiling|up to date):' "$d/inc.err" | sed 's/^sverdc: //'
if [ $a != $b ]; then echo "STATUS DIFFERS: separate $a, whole-program $b"; exit 1; fi
if [ $a != 0 ]; then echo "refused: $(sed -n 's/.*error: //p' "$d/inc.err" | head -1)"; exit 0; fi
"$d/inc" > "$d/inc.out"; ia=$?
"$d/whole" > "$d/whole.out"; ib=$?
if [ $ia != $ib ] || ! cmp -s "$d/inc.out" "$d/whole.out"; then echo "OUTPUT DIFFERS"; diff "$d/inc.out" "$d/whole.out"; exit 1; fi
echo "exit $ia: $(tail -1 "$d/inc.out")"
