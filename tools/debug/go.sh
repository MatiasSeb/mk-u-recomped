#!/bin/sh
# go.sh <name> <seconds> [VAR=value...]: scripted run without a window. Log, screenshots and
# contact sheet go to run/<name>. ISO=<path> if it is not the only .iso in ../game.
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
name=${1:?name}; n=${2:?seconds}; shift 2
ISO=${ISO:-$(ls "$ROOT"/../game/*.iso | head -1)}
mkdir -p "$ROOT/run/$name" && cd "$ROOT/run" || exit 1
rm -f "${name:?}"/*.ppm
code=0
env HEADLESS=1 RUN_SECONDS="$n" SHOTS="$name" "$@" timeout $((n+15)) ../build/native/mku.exe ../build/gen/image.bin \
  "$(cygpath -m "$ISO")" > "$name/out.txt" 2> "$name/log.txt" || code=$?
echo "exit $code"
python "$ROOT/tools/debug/shots.py" "$name" "$name/sheet.png"
grep -aE 'unimplemented|TRAP|interp|\*\*\*|  bt|cannot|unsupported|not found|subintr|vfpu|deadlock' "$name/log.txt" |
  sort | uniq -c | sort -rn | head -40
exit $code
