#!/usr/bin/env bash
# Configure and build tp-ps3 on the host with the PS3DK PPU toolchain.
#   tools/ps3_build.sh [build-dir] [target] [extra cmake -D args...]
set -euo pipefail
repo=$(cd "$(dirname "$0")/.." && pwd)
export PS3DEV=${PS3DEV:-$(cd "$repo/../toolchain/ps3dev" && pwd)}
export PS3DK=${PS3DK:-$PS3DEV/ps3dk} PSL1GHT=${PSL1GHT:-$PS3DEV/ps3dk}
export TP3_PS3DK_SRC=${TP3_PS3DK_SRC:-$(cd "$repo/../PS3DK" && pwd)}
export PATH="$PS3DEV/bin:$PS3DEV/ppu/bin:$PATH"
deps=${TP3_DEPS_DIR:-$(cd "$repo/../work/deps" && pwd)}
build=${1:-build-ps3}; shift || true
target=${1:-tp3_m0_game_libs}; shift || true
jobs=${TP3_JOBS:-3}
mkdir -p "$repo/$build/logs"
cmake -S "$repo" -B "$repo/$build" -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE="$repo/cmake/ps3-ppu.toolchain.cmake" \
  -DCMAKE_BUILD_TYPE=RelWithDebInfo -DTP3_DEPS_DIR="$deps" "$@" > "$repo/$build/logs/configure.log" 2>&1 \
  || { tail -30 "$repo/$build/logs/configure.log"; exit 1; }
set +e
cmake --build "$repo/$build" --target "$target" -j "$jobs" -- -k 0 > "$repo/$build/logs/build.log" 2>&1
code=$?
set -e
echo "$code" > "$repo/$build/logs/build.exit"
# Every symbol the program names but nothing defines becomes a trap (tools/gen_stubs.py) that ends the
# game when reached. tools/stubs_baseline.txt lists the known ones (desktop UI, unused paths); a new one
# usually means a function forgotten in the platform layer (build #37: SDL_GetTicks), so it fails here.
stubs="$repo/$build/generated/tp3_stubs.c"
if [ "$code" = 0 ] && [ -f "$stubs" ]; then
  new=$(grep -oP '__asm__\("\K[^"]+' "$stubs" | sort -u | comm -23 - "$repo/tools/stubs_baseline.txt")
  if [ -n "$new" ]; then
    echo "New unimplemented symbols (would trap on the console):"; echo "$new" | sed 's/^/  /'
    echo "Implement them, or add them to tools/stubs_baseline.txt if they are never reached."
    code=1
  fi
fi
tail -n 5 "$repo/$build/logs/build.log"
echo "exit $code (log: $build/logs/build.log)"
exit "$code"
