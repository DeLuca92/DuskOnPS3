#!/usr/bin/env bash
# tools/mkpatch.sh <module-root> <out.patch> <relpath>...  — diff edited copies under
# $TP3_EDIT/<relpath> against <module-root>/<relpath> into a git-style patch.
set -euo pipefail
root=$1; out=$2; shift 2
edit=${TP3_EDIT:?set TP3_EDIT to the folder holding the edited copies}
: > "$out.tmp"
for f in "$@"; do
  diff -u --label "a/$f" --label "b/$f" "$root/$f" "$edit/$f" >> "$out.tmp" || true
done
{ [ -n "${TP3_PATCH_MSG:-}" ] && printf '%s\n\n' "$TP3_PATCH_MSG"; cat "$out.tmp"; } > "$out"; rm "$out.tmp"
echo "wrote $out"
