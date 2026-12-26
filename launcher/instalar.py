"""Turns the player's BOOT.BIN into juego/mku.exe. Run by the launcher with the Python and clang of motor/.

instalar.py <BOOT.BIN> <juego>     prints "<percent> <text>" lines; anything else it prints is an error to show.
"""
import os
import shutil
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor, as_completed

MOTOR = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, MOTOR)
sys.stdout.reconfigure(encoding="utf-8", line_buffering=True)
sys.stderr = sys.stdout
from recomp import emit  # noqa: E402

CLANG = [os.path.join(MOTOR, "llvm", "bin", "clang.exe"), "--target=x86_64-w64-mingw32"]
# the same options as CMakeLists.txt gives the generated code
CFLAGS = ["-O2", "-fwrapv", "-fno-strict-aliasing", "-w", "-I", os.path.join(MOTOR, "include")]


def run(cmd, cwd):
    r = subprocess.run(cmd, cwd=cwd, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                       creationflags=subprocess.CREATE_NO_WINDOW | subprocess.BELOW_NORMAL_PRIORITY_CLASS)
    if r.returncode:
        sys.exit(f"{os.path.basename(cmd[0])} {r.returncode}\n" + r.stdout.decode("utf-8", "replace")[-3000:])


def main(boot, out):
    tmp = os.path.join(out, "armando")
    print("2 Traduciendo el juego...")
    emit.generate(boot, tmp)
    files = sorted(f for f in os.listdir(tmp) if f.endswith(".c"))
    print("10 Compilando...")
    with ThreadPoolExecutor(os.cpu_count() or 2) as pool:
        jobs = [pool.submit(run, CLANG + CFLAGS + ["-c", f, "-o", f[:-2] + ".o"], tmp) for f in files]
        try:
            for n, job in enumerate(as_completed(jobs), 1):
                job.result()
                print(f"{10 + 82 * n // len(files)} Compilando: {n} de {len(files)}")
        except BaseException:
            pool.shutdown(cancel_futures=True)
            raise
    print("93 Uniendo las piezas...")
    lib = os.path.join(MOTOR, "lib")
    run(CLANG + ["--driver-mode=g++", "-static", "-mwindows", "-o", "mku.exe"] + [f[:-2] + ".o" for f in files] +
        [os.path.join(lib, f"lib{n}.a") for n in ("mku", "at3", "imgui", "avcodec", "avutil", "SDL2.dll")] +
        ["-lbcrypt", "-lopengl32", "-lpthread", "-lgdi32", "-lole32", "-luuid", "-lcomdlg32"], tmp)
    shutil.copy(os.path.join(MOTOR, "..", "SDL2.dll"), out)
    for name in ("image.bin", "mku.exe"):
        os.replace(os.path.join(tmp, name), os.path.join(out, name))
    shutil.copy(os.path.join(MOTOR, "version.txt"), out)  # last: it marks the installation as complete
    print("100 Listo")


if __name__ == "__main__":
    main(*sys.argv[1:])
