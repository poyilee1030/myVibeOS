#!/usr/bin/env python3
"""smp-check.py — kernel 說每一顆 CPU 起來了、暫存器是什麼，和 QEMU 自己說的一不一樣（Step 40）。

tests/smp.keys 請 QEMU monitor 執行 info cpus 與 info registers -a，輸出在 <紀錄檔>.monitor.log。
第一顆（BSP）那時在跑 shell，CR3 會變，只比 TR；其他的比 CR0、CR3、TR，而且要停在 hlt。
這樣驗證的不是「kernel 印了我們寫在期望檔裡的字」，而是「那一顆真的在那個狀態」。

用法：python3 scripts/smp-check.py <紀錄檔> <幾顆>
"""
import re
import sys


def from_kernel(text):
    cpus = {}
    for m in re.finditer(r"^cpu (\d+): APIC ID (\d+), .*CR0 0x(\w+), CR3 0x(\w+), TR 0x(\w+)", text, re.M):
        cpus[int(m[2])] = {"CR0": int(m[3], 16), "CR3": int(m[4], 16), "TR": int(m[5], 16)}
    return cpus


def from_qemu(text):
    """info registers -a：每顆 CPU 一段，以「CPU#n」開頭"""
    cpus = {}
    for part in re.split(r"^CPU#", text, flags=re.M)[1:]:
        regs = {k: re.search(rf"\b{k} ?=\s*([0-9a-f]+)", part) for k in ("CR0", "CR3", "TR")}
        halt = re.search(r"\bHLT=(\d)", part)
        if halt and all(regs.values()):
            cpus[int(part.split()[0])] = dict({k: int(v[1], 16) for k, v in regs.items()}, HLT=int(halt[1]))
    return cpus


def main():
    log, want = sys.argv[1], int(sys.argv[2])
    ours = from_kernel(open(log, encoding="utf-8", errors="replace").read().replace("\r", ""))
    real = from_qemu(open(re.sub(r"\.log$", ".monitor.log", log), encoding="utf-8", errors="replace").read().replace("\r", ""))
    bad = []
    if sorted(ours) != list(range(want)) or sorted(real) != list(range(want)):
        bad.append(f"要有 {want} 顆：kernel 說 {sorted(ours)}，QEMU 說 {sorted(real)}")
    for n in sorted(set(ours) & set(real)):
        for k in ("TR",) if n == 0 else ("CR0", "CR3", "TR"):
            if ours[n][k] != real[n][k]:
                bad.append(f"CPU {n} 的 {k}：kernel 說 {ours[n][k]:#x}，QEMU 說 {real[n][k]:#x}")
        if n and not real[n]["HLT"]:
            bad.append(f"CPU {n} 沒有停在 hlt")
    text = open(log, encoding="utf-8", errors="replace").read().replace("\r", "")
    rows = re.findall(r"^[A-Z]{20,}$", text, re.M)                # Step 41：CALLS.ELF 一次 write 印的整行：60 個一樣的字母
    if len(rows) != 5 * want:
        bad.append(f"CALLS.ELF 應該印 {5 * want} 行，看到 {len(rows)} 行")
    bad += [f"有一行混進了別人的字：{r}" for r in rows if len(r) != 60 or len(set(r)) != 1]
    if len({r["TR"] for r in real.values()}) != len(real):
        bad.append("有兩顆 CPU 用同一個 TSS")
    for b in bad:
        print("FAIL:", b)
    if not bad:
        print(f"PASS: {want} 顆 CPU 和 QEMU 的 info registers 一致")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
