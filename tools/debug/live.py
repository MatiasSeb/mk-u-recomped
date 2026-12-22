"""Drive a headless run started with LIVE=<dir>: live.py <dir> CROSS:0.15,:0.5,UP:2 [...]

Each argument is played in turn and gets a screenshot; all go to <dir>/live.png in reading order.
"name*n" repeats, e.g. "(CROSS:0.1,:0.4)*5"."""
import os
import re
import subprocess
import sys
import time

d = sys.argv[1]
shots = os.path.join(d, "live")
os.makedirs(shots, exist_ok=True)
for f in os.listdir(shots):
    os.remove(os.path.join(shots, f))
for k, a in enumerate(sys.argv[2:]):
    a = re.sub(r"\(([^)]*)\)\*(\d+)", lambda m: ",".join([m[1]] * int(m[2])), a)
    tmp, cmd = os.path.join(d, "cmd.tmp"), os.path.join(d, "cmd")
    with open(tmp, "w") as fh:
        fh.write(a)
    os.replace(tmp, cmd)
    limit = time.time() + 30 + sum(float(x) for x in re.findall(r":([\d.]+)", a))
    while os.path.exists(cmd):
        if time.time() > limit:
            sys.exit("no answer: is the run still alive?")
        time.sleep(0.05)
    os.replace(os.path.join(d, "shot_000.ppm"), os.path.join(shots, f"shot_{k:03d}.ppm"))
subprocess.run([sys.executable, os.path.join(os.path.dirname(os.path.abspath(__file__)), "shots.py"), shots,
                os.path.join(d, "live.png"), "30"], check=True)
