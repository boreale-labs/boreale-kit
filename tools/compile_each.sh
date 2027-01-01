#!/bin/sh
# One compilation per file, as many at once as the machine has cores:
#
#   ls source/ui/*.cpp | compile_each.sh <dir> <command> [argument]…
#
# Each file's output goes to <dir>/<path with "%" for "/">.log, and a failed one
# gets a .failed beside it (tools/ci_summary.py compile reads them). The
# command gets the file as its last argument. Exit status: 0 only if all passed.
set -eu
out=$1
shift
mkdir -p "$out"
OUT=$out xargs -P "$(nproc)" -I {} sh -c '
  file=$0
  name=$(printf %s "$file" | tr / %)
  if "$@" "$file" > "$OUT/$name.log" 2>&1; then
    :
  else
    : > "$OUT/$name.failed"
    printf "%s\n" "== $file"
    cat "$OUT/$name.log"
    exit 1
  fi' {} "$@"
