#!/bin/sh
# Build MK: Unchained for Windows from YOUR OWN dump (Git Bash). Nothing from the game is in this repo.
#
#   tools/build_win.sh <BOOT.BIN>     translate the executable and build everything
#   tools/build_win.sh                rebuild with the executable translated before
#
# BOOT.BIN is in PSP_GAME/SYSDIR of the disc (ULUS-10102 v1.03); it is a plain ELF, nothing to decrypt.
# Needs: Python 3, CMake + Ninja + an llvm-mingw (UCRT) clang on PATH or in $TOOLCHAIN, and MSYS2 in
# $MSYS (default C:\msys64) for the make/sh that FFmpeg's configure wants (first build only).
set -e
ROOT=$(cd "$(dirname "$0")/.." && pwd)
BOOT_SHA1=f7cbf2481d3ced20ba45aa683ed50b3db7124a86
TOOLCHAIN=${TOOLCHAIN:-$HOME/.local/share/retcomm/toolchains/cmake-clang-v1/latest/bin}
MSYS=${MSYS:-/c/msys64}
SDL=2.32.10
[ -d "$TOOLCHAIN" ] && PATH="$TOOLCHAIN:$PATH"
for t in python cmake ninja clang; do
  command -v $t >/dev/null || { echo "missing tool: $t" >&2; exit 1; }
done
BOOT=$1
[ -z "$BOOT" ] || BOOT=$(cd "$(dirname "$BOOT")" && pwd)/$(basename "$BOOT")
cd "$ROOT"

# 1. translate (build/gen is derived from the game: never commit it)
if [ -n "$BOOT" ]; then
  [ "$(sha1sum "$BOOT" | cut -d' ' -f1)" = $BOOT_SHA1 ] || {
    echo "error: $BOOT is not BOOT.BIN of ULUS-10102 v1.03 (addresses in coro.c/emit.py depend on it)" >&2; exit 1; }
  mkdir -p game && cp "$BOOT" game/mku.elf
fi
[ -f game/mku.elf ] || { sed -n '2,11p' "$0"; exit 2; }
python -m recomp.emit game/mku.elf build/gen

# 2. SDL2
if [ ! -d third_party/sdl2/SDL2-$SDL ]; then
  mkdir -p third_party/sdl2
  curl -fsSL --retry 3 "https://github.com/libsdl-org/SDL/releases/download/release-$SDL/SDL2-devel-$SDL-mingw.tar.gz" |
    tar xz -C third_party/sdl2
fi

# 3. FFmpeg (H.264 only)
if [ ! -f third_party/ffmpeg/native/lib/libavcodec.a ]; then
  "$MSYS/usr/bin/sh.exe" -c "PATH='$(cd "$(dirname "$(command -v clang)")" && pwd)':/usr/bin TARGETS=windows '$(cygpath -m "$ROOT")/tools/build_ffmpeg.sh'"
fi

# 4. tests (no game needed), then the game
SDL2_DIR=$(cygpath -m "$ROOT/third_party/sdl2/SDL2-$SDL/x86_64-w64-mingw32/lib/cmake/SDL2")
cmake -S tests -B build/tests -G Ninja -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ \
  -DCMAKE_BUILD_TYPE=Release -DSDL2_DIR="$SDL2_DIR" >/dev/null
ninja -C build/tests
build/tests/test_interp.exe  # run directly: the toolchain ships no ctest
build/tests/test_coro.exe
build/tests/test_input.exe
build/tests/test_glr.exe
build/tests/test_thread.exe
build/tests/test_launcher.exe
(cd build/tests && ./test_savedata.exe)  # writes to ms0/ in the current folder
cmake -S . -B build/native -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_FLAGS_RELEASE=-O2 \
  -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ \
  -DSDL2_DIR="$SDL2_DIR" >/dev/null
ninja -C build/native
echo "ready: build/native/MK Unchained.exe"
echo "to hand it out: tools/package_win.sh"
