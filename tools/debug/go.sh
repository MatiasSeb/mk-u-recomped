#!/bin/sh
# go.sh <name> <seconds> [VAR=value...]: scripted run without a window. Log, screenshots and
# contact sheet go to run/<name>. ISO=<path> if it is not the only .iso in ../game.
# Each name has its own memory stick (run/<name>/ms0), kept between runs; the player's is run/ms0.
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
name=${1:?name}; n=${2:?seconds}; shift 2
ISO=${ISO:-$(ls "$ROOT"/../game/*.iso | head -1)}
mkdir -p "$ROOT/run/$name/shots" && cd "$ROOT/run/$name" || exit 1
rm -f ./shots/*.ppm
code=0
env HEADLESS=1 RUN_SECONDS="$n" SHOTS=shots "$@" timeout $((n+15)) ../../build/native/mku.exe ../../build/gen/image.bin \
  "$(cygpath -m "$ISO")" > out.txt 2> log.txt || code=$?
echo "exit $code"
python "$ROOT/tools/debug/shots.py" shots sheet.png "${MAX_SHOTS:-12}"
grep -aE 'unimplemented|TRAP|interp|\*\*\*|  bt|cannot|unsupported|not found|subintr|vfpu|deadlock|savedata' log.txt |
  sort | uniq -c | sort -rn | head -40
exit $code
