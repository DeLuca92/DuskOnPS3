#!/usr/bin/env bash
# Set up the PS3 toolchain and SDK this project builds with, from PS3DK's release:
#   prebuilt PPU and SPU compilers and host tools (no GCC or Rust build), then the PSL1GHT runtime,
#   the SDK headers, the system stub archives and the SDK libraries built from source.
#
#   tools/setup_ps3dk.sh <root>      (default: the folder that holds this repository)
#
# Result: <root>/toolchain/ps3dev (PS3DEV) and <root>/PS3DK (the source checkout CMake reads).
# Needs: git, gh or curl, make, cmake, ninja, python3, a host C/C++ compiler, libelf, libgmp,
# libssl and zlib headers (Debian/Ubuntu: libelf-dev libgmp-dev libssl-dev zlib1g-dev).
set -euo pipefail
repo=$(cd "$(dirname "$0")/.." && pwd)
root=$(cd "${1:-$repo/..}" && pwd)
tag=v0.29.0
psl1ght_commit=f649a08fd536a9e27c08c7db2d93a2d7ee4c3bbe # PS3DK's pin (scripts/bootstrap.sh)
url=https://github.com/FirebirdTA01/PS3DK/releases/download/$tag
tc=$root/toolchain
export PS3DEV=$tc/ps3dev PS3DK=$tc/ps3dev/ps3dk PSL1GHT=$tc/ps3dev/ps3dk PS3_BUILD_ROOT=$root/work/ps3tc

mkdir -p "$tc/dl" "$root/work"
fetch() { [ -f "$tc/dl/$1" ] || curl -sSfL --retry 3 -o "$tc/dl/$1" "$url/$1"; }
fetch ps3dev-ppu.tar.xz
fetch ps3dev-spu.tar.xz
fetch ps3-sdk-tools-$tag-linux-x86_64.tar.xz
[ -x "$PS3DEV/ppu/bin/powerpc64-ps3-elf-g++" ] || tar -xJf "$tc/dl/ps3dev-ppu.tar.xz" -C "$tc"
[ -x "$PS3DEV/spu/bin/spu-elf-gcc" ] || tar -xJf "$tc/dl/ps3dev-spu.tar.xz" -C "$tc"
mkdir -p "$tc/tools" "$PS3DEV/bin"
tar -xJf "$tc/dl/ps3-sdk-tools-$tag-linux-x86_64.tar.xz" -C "$tc/tools"
hosttools=$tc/tools/ps3-sdk-tools-$tag-linux-x86_64/bin
cp -a "$hosttools/." "$PS3DEV/bin/"

if [ ! -d "$root/PS3DK/.git" ]; then
  git clone -q --depth 1 --branch "$tag" https://github.com/FirebirdTA01/PS3DK.git "$root/PS3DK"
fi
cd "$root/PS3DK"
d=src/ps3dev/PSL1GHT
if [ ! -d "$d/.git" ]; then
  mkdir -p src/ps3dev && git init -q "$d" && git -C "$d" remote add origin https://github.com/ps3dev/PSL1GHT.git
  git -C "$d" fetch -q --depth 1 origin "$psl1ght_commit" && git -C "$d" checkout -q --detach FETCH_HEAD
fi

# The SDK scripts build nidgen with cargo and check rustc; the release's prebuilt host tools are
# used instead, so a shim answers for both.
shim=$root/work/shim; mkdir -p "$shim" tools/target/release
printf '#!/bin/sh\nexit 0\n' > "$shim/cargo"
printf '#!/bin/sh\necho "rustc 1.99.0 (prebuilt PS3DK host tools)"\n' > "$shim/rustc"
chmod +x "$shim/cargo" "$shim/rustc"
cp "$hosttools/nidgen" tools/target/release/nidgen
export PATH="$shim:$PS3DEV/bin:$PS3DEV/ppu/bin:$PATH"

log=$root/work/ps3dk-setup.log
echo "building PSL1GHT and the PS3DK SDK (log: $log)"
{
  ./scripts/build-psl1ght.sh
  # PSL1GHT's own sprxlinker replaces the release's; PS3DK's link rules need the release's.
  cp "$hosttools/sprxlinker" "$PS3DEV/bin/sprxlinker"
  ./scripts/build-sdk.sh --headers-only
  ./scripts/build-cell-stub-archives.sh
  ./scripts/build-sdk.sh --no-host-tools
} > "$log" 2>&1 || { tail -40 "$log"; exit 1; }
echo "PS3DK ready: PS3DEV=$PS3DEV"
