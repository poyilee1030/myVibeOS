#!/usr/bin/env python3
"""寫作用：在某個 commit 的乾淨 worktree 裡 make，開 QEMU（不開視窗），
等幾秒後用 monitor 的 screendump 截下 VGA 畫面，存成 PNG（給章裡的「畫面 N.M」用）。

用法：python3 docs/_build/tools/vgashot.py <rev> <秒數> <輸出.png> [映像檔，預設 build/os.img]
需要 Pillow。截圖只在寫作時做，不是讀者要跑的指令。
"""
import os
import subprocess
import sys
import tempfile
from pathlib import Path

from PIL import Image

REPO = Path(__file__).resolve().parents[3]
rev, secs, out = sys.argv[1], float(sys.argv[2]), Path(sys.argv[3]).resolve()
image = sys.argv[4] if len(sys.argv) > 4 else "build/os.img"
work = Path(tempfile.mkdtemp(prefix="vgashot-"))
wt = work / "wt"
subprocess.run(["git", "-C", str(REPO), "worktree", "add", "--detach", str(wt), rev], check=True, capture_output=True)
try:
    env = dict(os.environ, PATH=f"{Path.home()}/opt/cross/bin:" + os.environ["PATH"])
    subprocess.run(["make"], cwd=wt, env=env, check=True, capture_output=True)
    ppm = work / "screen.ppm"
    cmds = f"screendump {ppm}\nquit\n"
    p = subprocess.Popen(["qemu-system-x86_64", "-drive", f"format=raw,file={image}", "-display", "none",
                          "-monitor", "stdio"], cwd=wt, stdin=subprocess.PIPE, stdout=subprocess.DEVNULL,
                         stderr=subprocess.DEVNULL, text=True)
    import time
    time.sleep(secs)
    p.communicate(cmds, timeout=30)
    Image.open(ppm).save(out)
    print(f"{out}: {Image.open(out).size}")
finally:
    subprocess.run(["git", "-C", str(REPO), "worktree", "remove", "--force", str(wt)], capture_output=True)
