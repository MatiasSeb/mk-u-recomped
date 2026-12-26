#!/bin/sh
# Zip for players: launcher, runtime and a cut-down compiler that builds the game from their own disc.
# Run tools/build_win.sh first. Result: dist/MK-Unchained-Recomp-v<VERSION>-windows-x64.zip, with nothing from the game.
set -e
ROOT=$(cd "$(dirname "$0")/.." && pwd)
LLVM=$(dirname "${TOOLCHAIN:-$HOME/.local/share/retcomm/toolchains/cmake-clang-v1/latest/bin}")
PATH="$LLVM/bin:$PATH"
cd "$ROOT"
V=$(tr -d ' \r\n' < VERSION)
SDL=$(ls -d third_party/sdl2/SDL2-*/ | tail -1)
FF=third_party/ffmpeg
NAME=MK-Unchained-Recomp-v$V-windows-x64
D=dist/$NAME
ninja -C build/native
rm -rf "$D" "dist/$NAME.zip"
M=$D/motor
mkdir -p "$M/lib" "$M/include" "$M/recomp" "$M/python" "$D/licencias"

cp "build/native/MK Unchained.exe" "$SDL/x86_64-w64-mingw32/bin/SDL2.dll" tools/release/LEEME.txt recomplauncher.json "$D"
cp launcher/instalar.py "$M"
cp recomp/*.py recomp/nids.json "$M/recomp"
cp runtime/recomp.h runtime/func_table.h "$M/include"

# the runtime, without the objects of build/gen: those are the game
find build/native/CMakeFiles/tkdr.dir/runtime -name '*.obj' | sort | xargs llvm-ar rcsD "$M/lib/libmku.a"
cp build/native/libat3.a build/native/libimgui.a $FF/native/lib/libavcodec.a $FF/native/lib/libavutil.a \
  "$SDL/x86_64-w64-mingw32/lib/libSDL2.dll.a" "$M/lib"

# clang: x86-64 only, and just the headers and libraries that instalar.py needs
C=$M/llvm; X=x86_64-w64-mingw32
mkdir -p "$C/bin" "$C/$X/lib"
cp "$LLVM"/bin/clang-[0-9]*.exe "$C/bin/clang.exe"
cp "$LLVM"/bin/ld.lld.exe "$LLVM"/bin/libLLVM-*.dll "$LLVM"/bin/libclang-cpp.dll "$LLVM"/bin/libc++.dll \
  "$LLVM"/bin/libunwind.dll "$LLVM"/bin/x86_64-w64-windows-gnu.cfg "$LLVM"/bin/mingw32-common.cfg "$C/bin"
printf '#include "recomp.h"\n#include "func_table.h"\n' | clang -M -Iruntime -x c - | tr -d '\\\r' | tr -s ' ' '\n' |
  sed -nE -e 's#^.*/(lib/clang/.*)#\1#p;t' -e 's#^.*/(include/.*)#\1#p' | while read -r f; do
  mkdir -p "$C/$(dirname "$f")"; cp "$LLVM/$f" "$C/$f"; done
(cd "$LLVM" && find lib/clang/*/lib -path '*windows*' -name 'libclang_rt.builtins-x86_64.a') | while read -r f; do
  mkdir -p "$C/$(dirname "$f")"; cp "$LLVM/$f" "$C/$f"; done
for l in crt2.o crtbegin.o crtend.o libc++.a libc++abi.a libunwind.a libmingw32.a libmingwex.a libmoldname.a libmsvcrt.a \
  libucrt.a libpthread.a libwinpthread.a libm.a libkernel32.a libuser32.a libadvapi32.a libshell32.a libgdi32.a \
  libole32.a libuuid.a libcomdlg32.a libbcrypt.a libopengl32.a; do
  [ ! -f "$LLVM/$X/lib/$l" ] || cp "$LLVM/$X/lib/$l" "$C/$X/lib"; done

# the cut-down compiler has to work alone: build a program with the headers and libraries the game uses
printf '#include "recomp.h"\n#include "func_table.h"\nint main(void) { return (int)sqrtf(0.0f); }\n' > "$D/x.c"
(cd "$D" && PATH=/c/Windows/System32 motor/llvm/bin/clang.exe --target=$X --driver-mode=g++ -x c -O2 -w -Imotor/include x.c \
  -static -mwindows -lbcrypt -lopengl32 -lpthread -lgdi32 -lole32 -luuid -lcomdlg32 -o x.exe && ./x.exe)
rm "$D/x.c" "$D/x.exe"

# Python: interpreter and standard library in one zip
P=$LLVM/python
cp "$P"/python.exe "$P"/python3[0-9]*.dll "$P"/vcruntime140*.dll "$M/python"
PY=$(basename "$P"/python3[0-9]*.dll .dll)
printf '%s.zip\n' "$PY" > "$M/python/$PY._pth"
"$P/python.exe" -I - "$(cygpath -m "$P/Lib")" "$M/python/$PY.zip" <<'PYEOF'
import os, sys, zipfile
lib, out = sys.argv[1:]
skip = {"test", "idlelib", "tkinter", "turtledemo", "ensurepip", "site-packages", "__pycache__", "lib2to3", "venv", "pydoc_data"}
with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as z:
    for d, dirs, files in os.walk(lib):
        dirs[:] = [x for x in dirs if x not in skip]
        for f in files:
            if f.endswith(".py"):
                z.write(os.path.join(d, f), os.path.relpath(os.path.join(d, f), lib))
PYEOF

cp LICENSE "$D/licencias/mku-recomp.txt"
cp "$LLVM/LICENSE.TXT" "$D/licencias/llvm-mingw.txt"
cp "$P/LICENSE.txt" "$D/licencias/python.txt"
cp third_party/imgui/LICENSE.txt "$D/licencias/imgui.txt"
cp third_party/at3_standalone/LICENSE.md "$D/licencias/at3_standalone.txt"
cp $FF/ffmpeg-*/COPYING.LGPLv2.1 "$D/licencias/ffmpeg-LGPL-2.1.txt"
cp "$SDL"/LICENSE.txt "$D/licencias/SDL2.txt" 2>/dev/null || cp "$SDL"/COPYING.txt "$D/licencias/SDL2.txt"

# the build is identified by what it is made of: a different one makes the launcher offer ACTUALIZAR
{ echo "$V"; (cd "$M" && find lib include recomp instalar.py -type f | sort | xargs sha1sum | sha1sum | cut -c1-12); } > "$M/version.txt"

# nothing from the game, nothing about whoever packs it
if find "$D" -type f | grep -iE '\.(iso|cso|prx|elf|bin)$|mku\.exe$|funcs_'; then echo "error: game files in the package" >&2; exit 1; fi
if grep -rlaiE 'users[\\/]+'"$(basename "$HOME")" "$D"; then echo "error: local paths in the package" >&2; exit 1; fi

"$P/python.exe" -I -c 'import shutil,sys; shutil.make_archive(sys.argv[1], "zip", "dist", sys.argv[2])' "dist/$NAME" "$NAME"
(cd dist && sha256sum "$NAME.zip" > "$NAME.zip.sha256")
du -sh "$D" "dist/$NAME.zip"
