#!/usr/bin/env bash
# Mirror the pinned Dusklight checkout (with Aurora/Borealis) into a work tree and apply
# patches/<module>/*.patch there. The checkout itself is never modified.
# Files whose patched content did not change keep their mtime, so builds stay incremental.
# Adapted from DuskOnVita's tools/vita_build.sh (MIT).
set -euo pipefail
repo=$(cd "$(dirname "$0")/.." && pwd)
upstream=${TP3_DUSKLIGHT:-$(cd "$repo/../dusklight" && pwd)}
out=${TP3_SRC:-$repo/../work/src/dusklight}
declare -A module_dir=([dusklight]=. [aurora]=extern/aurora [borealis]=extern/borealis)

mkdir -p "$out"
exclude=$(mktemp); trap 'rm -f "$exclude"' EXIT
printf '%s\n' '.git' '/build*' > "$exclude"
patched=()
for p in "$repo"/patches/{dusklight,aurora,borealis}/*.patch; do
  [ -e "$p" ] || continue
  mod=$(basename "$(dirname "$p")"); dir=${module_dir[$mod]}
  while read -r f; do patched+=("$dir/$f"); echo "/${dir#./}/$f" | sed 's#^/\./#/#; s#^//#/#' >> "$exclude"; done \
    < <(sed -n 's#^+++ b/\([^[:space:]]*\).*#\1#p' "$p")
done
rsync -a --delete --exclude-from="$exclude" "$upstream/" "$out/"

stage=$(mktemp -d); trap 'rm -rf "$stage" "$exclude"' EXIT
for f in "${patched[@]}"; do
  mkdir -p "$stage/$(dirname "$f")"
  [ -f "$upstream/$f" ] && cp -p "$upstream/$f" "$stage/$f"
done
n=0
for p in "$repo"/patches/{dusklight,aurora,borealis}/*.patch; do
  [ -e "$p" ] || continue
  mod=$(basename "$(dirname "$p")")
  patch -s -p1 --no-backup-if-mismatch -d "$stage/${module_dir[$mod]}" < "$p" || { echo "FAILED: $p" >&2; exit 1; }
  n=$((n+1))
done
[ -n "$(ls -A "$stage")" ] && rsync -rlc "$stage/" "$out/"
echo "synced $out ($n patches)"
