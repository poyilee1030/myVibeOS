#!/usr/bin/env python3
"""實跑教材裡的指令，把輸出存檔（章裡的輸出塊只從這些存檔取）。

用法：
  python3 docs/_build/run.py step01/boot      # 跑一支
  python3 docs/_build/run.py step01           # 跑這一章的全部
  python3 docs/_build/run.py --renorm         # 只從 .raw 重新正規化成 .txt（改了下面的規則時）

指令檔 runs/<章>/<名字>.sh 的格式：

  # rev: a12b06b              （可省；預設是這一章釘的 commit）
  # setup: make -s            （可省、可多行；正式指令之前先跑，輸出不存）
  # timeout: 120              （可省；秒）
  # path: system              （可省；不把 $HOME/opt/cross/bin 加進 PATH，模擬 Step 0 之前）
  # env: HOME=/tmp/s0home     （可省、可多行；實跑時覆蓋的環境變數，章裡要寫明）
  # start: 起點狀態的說明      （可省；會加在指令塊的標籤後面）
  # after: step03/a20on       （可省；正式指令之前先靜默跑完那一支，模擬「接續上一段」）
  # ---
  make                        ← 這一行之後就是讀者要貼的指令，原樣出現在章裡的指令塊
  timeout 8 qemu-system-x86_64 ...

讀者的起點狀態：剛 checkout 那個 commit 的乾淨 repo（沒有 build/），在 repo 根目錄，
PATH 裡有 Step 0 裝好的 $HOME/opt/cross/bin。這支腳本照這個狀態重建：
每次都開一個新的 git worktree，跑完就移除，不碰你的工作目錄。

存檔：
  runs/<章>/<名字>.raw   原始輸出（stdout + stderr）
  runs/<章>/<名字>.txt   正規化之後的輸出：去掉終端控制碼（ESC 開頭的序列），
                         照終端機的行為處理單獨的 CR（回到行首）與 BS（左移一格），之後的字蓋掉原本的，
                         去掉行尾空白。這就是 `cat` 到終端機上看到的樣子。
  runs/<章>/<名字>.json  日期、commit、結束碼、耗時
"""
import datetime
import json
import os
import re
import subprocess
import sys
import tempfile
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from book import BY_KEY, REPO, RUNS  # noqa: E402

WORK = Path(os.environ.get("BOOK_WORK", Path(tempfile.gettempdir()) / "myvibeos-book"))
# ESC 序列：CSI（ESC [ … 字母）、OSC（ESC ] … BEL）、字元集（ESC ( B）、其餘兩字元的（ESC c 重置等）
ESC = re.compile(r"\x1b(\[[0-9;?]*[ -/]*[@-~]|\][^\x07]*\x07|[()][0-9A-Za-z]|[@-~])")


def parse(path):
    head, body, seen = {}, [], False
    setup, envs = [], []
    for line in path.read_text(encoding="utf-8").splitlines():
        if not seen:
            if line.strip() == "# ---":
                seen = True
                continue
            m = re.match(r"#\s*(\w+):\s*(.*)$", line)
            if m:
                if m.group(1) == "setup":
                    setup.append(m.group(2))
                elif m.group(1) == "env":
                    envs.append(m.group(2).strip())
                else:
                    head[m.group(1)] = m.group(2).strip()
            continue
        body.append(line)
    if not seen:
        sys.exit(f"{path}: 缺少 '# ---' 分隔行")
    while body and not body[-1].strip():
        body.pop()
    head["env"] = envs
    return head, setup, body


def normalize(raw):
    text = raw.decode("utf-8", errors="replace")
    text = ESC.sub("", text)
    out = []
    for line in text.split("\n"):
        line = line.rstrip("\r")
        if "\r" in line or "\b" in line:      # 照終端機的行為：CR 回到行首、BS 左移一格，之後的字蓋掉原本的
            buf, col = [], 0
            for ch in line:
                if ch == "\r":
                    col = 0
                elif ch == "\b":
                    col = max(0, col - 1)
                else:
                    if col < len(buf):
                        buf[col] = ch
                    else:
                        buf.append(ch)
                    col += 1
            line = "".join(buf)
        line = "".join(ch for ch in line if ch == "\t" or ch >= " ")
        out.append(line.rstrip())
    while out and not out[-1]:
        out.pop()
    return "\n".join(out) + "\n"


def run_one(key, name):
    chap = BY_KEY[key]
    script = RUNS / key / f"{name}.sh"
    head, setup, body = parse(script)
    rev = head.get("rev", chap["rev"])
    timeout = int(head.get("timeout", "300"))

    WORK.mkdir(parents=True, exist_ok=True)
    if rev == "WT":
        # 教材範例（docs/examples/）：在 repo 根目錄直接跑；指令只准寫到 /tmp
        wt = REPO
    else:
        wt = WORK / f"wt-{key}-{name}"
        if wt.exists():
            subprocess.run(["git", "-C", str(REPO), "worktree", "remove", "--force", str(wt)],
                           capture_output=True)
        subprocess.run(["git", "-C", str(REPO), "worktree", "add", "--detach", "--force", str(wt), rev],
                       check=True, capture_output=True)
    env = dict(os.environ)
    if head.get("path") != "system":       # path: system → 讀者還沒裝 cross toolchain（Step 0 之前）
        env["PATH"] = f"{Path.home()}/opt/cross/bin:" + env.get("PATH", "")
    for kv in head["env"]:                 # env: NAME=值 → 實跑時覆蓋的環境變數（章裡要註明）
        k, _, v = kv.partition("=")
        env[k] = v
    env["LC_ALL"] = "C.UTF-8"
    env.pop("MAKEFLAGS", None)
    try:
        if "after" in head:                # after: 章/名字 → 先靜默跑完那一支（含它的 setup），模擬「接續上一段」
            akey, aname = head["after"].split("/", 1)
            _, asetup, abody = parse(RUNS / akey / f"{aname}.sh")
            for cmd in asetup + ["\n".join(abody)]:
                subprocess.run(["bash", "-c", cmd], cwd=wt, env=env, stdin=subprocess.DEVNULL,
                               capture_output=True, timeout=timeout)
        for cmd in setup:
            subprocess.run(["bash", "-c", cmd], cwd=wt, env=env, stdin=subprocess.DEVNULL,
                           capture_output=True, timeout=timeout)
        body_file = WORK / f"body-{key}-{name}.sh"
        body_file.write_text("\n".join(body) + "\n", encoding="utf-8")
        t0 = time.time()
        p = subprocess.run(["bash", str(body_file)], cwd=wt, env=env, stdin=subprocess.DEVNULL,
                           stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=timeout)
        dt = time.time() - t0
    finally:
        if wt != REPO:
            subprocess.run(["git", "-C", str(REPO), "worktree", "remove", "--force", str(wt)],
                           capture_output=True)
    raw = p.stdout
    txt = normalize(raw)
    if (wt != REPO and str(wt) in txt) or str(WORK) in txt or str(Path.home()) in txt:
        print(f"⚠ {key}/{name}: 輸出裡出現暫存 worktree 或家目錄的路徑，請改寫指令（章裡不能放這種路徑）")
    (RUNS / key / f"{name}.raw").write_bytes(raw)
    (RUNS / key / f"{name}.txt").write_text(txt, encoding="utf-8")
    meta = dict(date=datetime.date.today().isoformat(), rev=rev, exit=p.returncode,
                seconds=round(dt, 1))
    (RUNS / key / f"{name}.json").write_text(json.dumps(meta, ensure_ascii=False) + "\n",
                                             encoding="utf-8")
    print(f"{key}/{name}: exit={p.returncode} {dt:.1f}s {len(txt.splitlines())} 行")


def renorm():
    """只從 .raw 重新產生 .txt（改了正規化規則時用，不重跑指令）。"""
    for raw in sorted(RUNS.glob("*/*.raw")):
        txt = raw.with_suffix(".txt")
        new = normalize(raw.read_bytes())
        if txt.read_text(encoding="utf-8") != new:
            txt.write_text(new, encoding="utf-8")
            print(f"更新 {txt.relative_to(RUNS)}")


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    if sys.argv[1] == "--renorm":
        renorm()
        return
    for arg in sys.argv[1:]:
        if "/" in arg:
            key, name = arg.split("/", 1)
            run_one(key, name)
        else:
            for sh in sorted((RUNS / arg).glob("*.sh")):
                run_one(arg, sh.stem)


if __name__ == "__main__":
    main()
