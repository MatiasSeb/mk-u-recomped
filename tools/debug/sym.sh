#!/bin/sh
# sym.sh <log.txt>: function names for the "bt 0x14..." lines of a crash
TOOLCHAIN=${TOOLCHAIN:-$HOME/.local/share/retcomm/toolchains/cmake-clang-v1/latest/bin}
grep -aoE 'bt 0x14[0-9a-f]+' "$1" | cut -c4- | tr -d '\r' |
  "$TOOLCHAIN/llvm-symbolizer" --obj="$(dirname "$0")/../../build/native/mku.exe" --functions=linkage 2>&1 |
  grep -v '^$' | paste - - | head -40
