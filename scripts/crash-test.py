#!/usr/bin/env python3
"""crash-test.py — 在每一個寫入點「斷電」一次，檔案系統都不能壞（Step 39）

用法：python3 scripts/crash-test.py [-j 幾個一起跑] [--keep] [--no-journal] [--edit]        先跑 make

【怎麼假裝斷電】
  直接殺掉 QEMU 不算：主機的快取還在，寫過的都在。QEMU 的 blklogwrites 會把 guest 送出的每一次寫入與 flush
  照順序記成一個檔案。所以只要錄一次（在 shell 裡跑 CRASH.ELF，每一種會改硬碟的動作各做一次），
  就可以在主機上做出「停在第 k 次寫入」的硬碟。

  硬碟自己也有快取：flush 之前的寫入，斷電時哪幾個真的寫進去了不一定，順序也不一定。所以每一個 k 有好幾種：
    全部都寫進去了；上一次 flush 之後的都沒有；只有最後一次寫進去了；只有第一次的沒寫進去
  （一個命令寫好幾個磁區時，QEMU 的 ATA 是一個磁區一個磁區寫的，所以「寫到一半的命令」也在裡面。）

【怎麼檢查】每一種都用真的 kernel 開機（重做日誌），再在主機上檢查：
    fsck.py 要通過；目錄樹與每個檔案的內容，不是這個動作之前的、就是之後的，不能是別的樣子；
    日誌的標記已經 flush 過，就一定要是之後的；標記還沒寫，就一定要是之前的。
  開機時重做的那幾次寫入也錄下來，在中間再斷電一次、再開機，結果要一樣。

【--edit】Step 57：不跑 CRASH.ELF，改成用編輯器打開 notes.txt、改一個字、存檔。除了上面那些，
  不管斷在哪裡，NOTES.TXT 都要是完整的舊的或完整的新的。
"""
import argparse
import hashlib
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import time
from concurrent.futures import ThreadPoolExecutor

import fsck

SECTOR = 512
OK = "[test] PASS: fat\n"                    # 開機到這一行：檔案系統掛好了（日誌也重做過了），還沒有人寫它


def record(image, log, serial, keys, wait, limit):
    """開機、錄下每一次寫入。keys 是要打的字（等到 wait 才打）；看到最後的字就關掉"""
    open(log, "wb").close()
    drive = f"driver=blklogwrites,file.driver=raw,file.file.driver=file,file.file.filename={image},log.driver=file,log.filename={log},if=ide"
    q = subprocess.Popen(["qemu-system-x86_64", "-drive", drive, "-nic", "none", "-display", "none", "-serial", f"file:{serial}", "-monitor", "stdio"],
                         stdin=subprocess.PIPE, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, text=True)
    text, typed, start, mark = "", not keys, time.time(), 0
    try:
        while q.poll() is None and time.time() - start < limit:
            text = open(serial, encoding="utf-8", errors="replace").read().replace("\r", "") if os.path.exists(serial) else ""
            if not typed and keys[0] in text:
                mark = len(entries(log))               # 打字之前就有的，是開機測試寫的
                for k in keys[1]:
                    q.stdin.write(f"sendkey {k}\n")
                    q.stdin.flush()
                    time.sleep(0.1)
                typed = True
            if typed and wait in text:
                time.sleep(0.1)
                break
            time.sleep(0.03)
        if q.poll() is None:
            q.stdin.write("quit\n")
            q.stdin.flush()
        q.wait(10)
    finally:
        if q.poll() is None:
            q.kill()
    return text, mark


def entries(log):
    """blklogwrites 的檔案 → [(磁區, 內容)]；flush 是 None"""
    d = open(log, "rb").read()
    out, at = [], SECTOR
    while at + SECTOR <= len(d):
        sector, n, flags, _ = struct.unpack("<4Q", d[at:at + 32])
        at += SECTOR
        if flags & 1:
            out.append(None)
        if n:
            out.append((sector, d[at:at + n * SECTOR]))
            at += n * SECTOR
    return out


def put(img, write):
    img[write[0] * SECTOR:write[0] * SECTOR + len(write[1])] = write[1]


def cuts(base, writes):
    """在每一次寫入之後斷電：(k, 哪一種, 硬碟)。writes 裡的 None 是 flush"""
    safe, loose = bytearray(base), []                  # safe：flush 過的；loose：之後寫的，斷電時不一定在
    for k in range(len(writes) + 1):
        kinds = {"全部寫進去": loose, "flush 之後的都沒有": [], "只有最後一次": loose[-1:], "第一次的沒有": loose[1:]}
        for kind, landed in kinds.items():
            img = bytearray(safe)
            for w in landed:
                put(img, w)
            yield k, kind, img
        if k < len(writes):
            if writes[k] is None:
                for w in loose:
                    put(safe, w)
                loose = []
            else:
                loose.append(writes[k])


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("-j", type=int, default=os.cpu_count() or 2)
    ap.add_argument("--no-journal", action="store_true", help="沒有日誌的 kernel：只看 fsck.py（看它壞成什麼樣子用的）")
    ap.add_argument("--keep", action="store_true", help="留著暫存的映像檔")
    ap.add_argument("--edit", action="store_true", help="錄編輯器存檔，不是 CRASH.ELF")
    opt = ap.parse_args()
    tmp = tempfile.mkdtemp(prefix="crash.")
    try:
        return run(tmp, opt)
    finally:
        if not opt.keep:
            shutil.rmtree(tmp)


def run(tmp, opt):
    disk = f"{tmp}/disk.img"
    shutil.copy("build/os.img", disk)
    base = bytearray(open(disk, "rb").read())
    fs = fsck.find_fs(base)
    size = struct.unpack("<H", base[fs * SECTOR + 19:fs * SECTOR + 21])[0]
    keys, last = ["c", "r", "a", "s", "h", "ret"], "crash: done"
    if opt.edit:
        keys, last = [*"edit", "spc", *"notes", "dot", *"txt", "ret", "x", "ctrl-s"], "saved, bytes: 1601"
    text, mark = record(disk, f"{tmp}/log", f"{tmp}/serial", ("vibeOS> ", keys), last, 90)
    if last not in text or "FAILED" in text[text.index("vibeOS> "):]:
        sys.exit("FAIL: 沒有做完：\n" + text[-1500:])
    for w in entries(f"{tmp}/log")[0:mark]:             # 開機測試的寫入：全部算數，這是一開始的硬碟
        if w:
            put(base, w)
    writes = [w for w in entries(f"{tmp}/log")[mark:] if w is None or fs <= w[0] < fs + size]
    print(f"crash: 錄到 {sum(w is not None for w in writes)} 次寫入、{sum(w is None for w in writes)} 次 flush（各算一步）")

    # 每一批做完（標記清掉）之後，目錄樹是什麼樣子
    clears = [i for i, w in enumerate(writes) if w and fsck.is_clear(base, w)]
    trees, img, bad = [fsck.tree(base)], bytearray(base), 0
    for i, w in enumerate(writes):
        if w:
            put(img, w)
        if i in clears:
            trees.append(fsck.tree(img))
    if opt.edit:
        old = trees[0]["NOTES.TXT"]
        kinds = [{old: "舊", b"x" + old: "新"}.get(t.get("NOTES.TXT"), "壞") for t in trees]
        print(f"crash: 每一批做完之後的 NOTES.TXT：{''.join(kinds)}")
        if "壞" in kinds or kinds[-1] != "新":
            sys.exit("FAIL: 存檔的中間有一段時間，NOTES.TXT 不是舊的也不是新的")
    has_log = not opt.no_journal
    if has_log and not clears:
        sys.exit("FAIL: 沒有錄到日誌的標記：kernel 沒有照日誌寫")
    if has_log:
        sizes = [struct.unpack("<I", w[1][8:12])[0] for w in writes if w and fsck.is_commit(base, w)]
        print(f"crash: 分成 {len(clears)} 批，每一批 {min(sizes)} 到 {max(sizes)} 個磁區")
    else:
        print("crash: 沒有日誌，只看 fsck.py")

    jobs, seen = [], set()
    for k, kind, img in cuts(base, writes):
        done = sum(c < k for c in clears)
        after = writes[clears[done - 1] + 1:k] if done else writes[:k]
        issued = [i for i, w in enumerate(after) if w and fsck.is_commit(base, w)]
        allowed = [done] if not issued else [done + 1] if None in after[issued[0]:] else [done, done + 1]
        key = (hashlib.md5(img[fs * SECTOR:(fs + size) * SECTOR]).digest(), tuple(allowed))
        if key not in seen:
            seen.add(key)
            jobs.append((f"第 {k} 步之後斷電（{kind}）", img, allowed))
    print(f"crash: {len(jobs)} 種斷電後的硬碟")
    if has_log:                                        # 檢查和對、位置卻是 boot sector 的標記：不能照做
        img = bytearray(base)
        forged = struct.pack("<16I", 1, *[0] * 15).ljust(SECTOR - 8, b"\0")
        put(img, (fsck.log_area(base)[0], struct.pack("<2I", fsck.MAGIC, fsck.fnv(forged + bytes(SECTOR))) + forged + bytes(SECTOR)))
        jobs.append(("假的日誌，要寫到 boot sector", img, [0]))

    def one(job, name):
        """開機、重做、檢查。回傳（問題的清單, 開機時的寫入）"""
        what, img, allowed = job
        redo, replay = fsck.journal(img), []
        if redo or fsck.half_written(img):              # 標記是 0 的不用開機：kernel 不會動它（正常開機的測試就是這種）
            path = f"{tmp}/{name}"
            open(path + ".img", "wb").write(img)
            text, _ = record(path + ".img", path + ".log", path + ".serial", None, OK, 60)
            said = f"journal: redid {len(redo)} sector" if redo else "journal: nothing to redo"
            if said not in text or OK not in text:
                return [f"{what}：kernel 應該說「{said}」，然後掛得起來"], []
            for w in entries(path + ".log"):
                if redo and (w is None or fs <= w[0] < fs + size):
                    replay.append(w)
                    if w and fsck.is_clear(img, w):
                        break
            img = bytearray(img)
            for w in replay:
                if w:
                    put(img, w)
            for ext in (".img", ".log", ".serial"):
                os.remove(path + ext)
        problems = [f"{what}：{b}" for b in fsck.check(img)[0]]
        if has_log and not problems:
            now = fsck.tree(img)
            if now not in [trees[a] for a in allowed]:
                want = trees[allowed[-1]]
                diff = {p for p in now.keys() | want.keys() if now.get(p) != want.get(p)}
                problems.append(f"{what}：內容不是第 {allowed} 批之後的樣子，不一樣的是 {sorted(diff)}")
        return problems, replay

    with ThreadPoolExecutor(opt.j) as ex:
        results = list(ex.map(one, jobs, [f"a{i}" for i in range(len(jobs))]))
        boots = sum(bool(fsck.journal(j[1]) or fsck.half_written(j[1])) for j in jobs)
        again = []
        # 重做到一半又斷電：挑日誌最長的三批，在它重做的每一次寫入之後再停一次
        longest = sorted((i for i, r in enumerate(results) if r[1] and len(jobs[i][2]) == 1), key=lambda i: -len(results[i][1]))
        picked = {jobs[i][2][0]: i for i in reversed(longest)}
        for i in sorted(picked.values(), key=lambda i: -len(results[i][1]))[:3]:
            for k, kind, img in cuts(jobs[i][1], results[i][1]):
                key = hashlib.md5(img).digest()
                if key not in seen:
                    seen.add(key)
                    again.append((f"{jobs[i][0]}，重做到第 {k} 步又斷電（{kind}）", img, jobs[i][2]))
        results += ex.map(one, again, [f"b{i}" for i in range(len(again))])
    problems = [p for r in results for p in r[0]]
    for p in problems[:12]:
        print("FAIL:", p)
    if len(problems) > 12:
        print(f"FAIL: ……一共 {len(problems)} 個問題")
    if not problems:
        print(f"PASS: 在 {len(jobs)} 個地方斷電，加上重做到一半又斷電 {len(again)} 次，檔案系統都是好的（真的開機 {boots + len(again)} 次左右）")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
