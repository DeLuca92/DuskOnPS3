#!/usr/bin/env bash
# Configure and build tp-ps3 on the host with the PS3DK PPU toolchain.
#   tools/ps3_build.sh [build-dir] [target] [extra cmake -D args...]
set -euo pipefail
repo=$(cd "$(dirname "$0")/.." && pwd)
export PS3DEV=${PS3DEV:-$(cd "$repo/../toolchain/ps3dev" && pwd)}
deps=${TP3_DEPS_DIR:-$(cd "$repo/../work/deps" && pwd)}
build=${1:-build-ps3}; shift || true
target=${1:-tp3_m0_game_libs}; shift || true
jobs=${TP3_JOBS:-3}
mkdir -p "$repo/$build/logs"
cmake -S "$repo" -B "$repo/$build" -G "Unix Makefiles" \
  -DCMAKE_TOOLCHAIN_FILE="$repo/cmake/ps3-ppu.toolchain.cmake" -DPS3DEV="$PS3DEV" \
  -DCMAKE_BUILD_TYPE=RelWithDebInfo -DTP3_DEPS_DIR="$deps" "$@" > "$repo/$build/logs/configure.log" 2>&1 \
  || { tail -30 "$repo/$build/logs/configure.log"; exit 1; }
set +e
cmake --build "$repo/$build" --target "$target" -j "$jobs" -- -k > "$repo/$build/logs/build.log" 2>&1
code=$?
set -e
echo "$code" > "$repo/$build/logs/build.exit"
tail -n 5 "$repo/$build/logs/build.log"
echo "exit $code (log: $build/logs/build.log)"
exit "$code"
