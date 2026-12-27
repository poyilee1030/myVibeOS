#!/usr/bin/env python3
"""寫作用：產生 Step 22 章裡的機制圖，寫進 docs/_build/src/step22.body.html 的 <!--gen:id--> 標記之間。

用法：python3 docs/_build/tools/svg_step22.py            # 全部重寫進原稿
      python3 docs/_build/tools/svg_step22.py f-disk     # 只印一張
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from svgkit import Fig, figure, inject  # noqa: E402

BODY = Path(__file__).resolve().parents[1] / "src" / "step22.body.html"


# ---------------------------------------------------------------- 映像的佈局
def f_disk():
    f = Fig("f-disk", 330, "os.img 的佈局：LBA 0 是 Stage 1，LBA 1 到 128 是 Stage 2 與 kernel，LBA 129 到 384 是 FAT12，"
            "LBA 385 是這一章的寫入測試用的空磁區。Step 16 到 21 由 Stage 1 用 BIOS 把 FAT12 整個讀到記憶體 0x60000；"
            "Step 22 起 Stage 1 只讀 kernel，kernel 自己用 ATA 去硬碟上讀 FAT12")
    f.text(20, 24, "os.img（386 個磁區）", "s-head")
    segs = [(20, 60, "LBA 0", "Stage 1", "asm"), (80, 200, "LBA 1–128", "kernel", "c"),
            (280, 470, "LBA 129–384", "FAT12（256 個磁區）", "dev"), (750, 130, "LBA 385", "測試磁區", "bios")]
    for x, w, a, b, role in segs:
        f.labeled(x, 36, w, 52, b, sub=a, role=role)
    f.text(20, 136, "Step 16–21", "s-head")
    f.labeled(20, 150, 260, 40, "Stage 1：BIOS int 0x13", role="asm", title_cls="s-sm")
    f.labeled(340, 150, 260, 40, "記憶體 0x60000（RAM disk）", role="c", title_cls="s-sm")
    f.line(284, 170, 336, 170)
    f.text(20, 236, "Step 22 起", "s-head")
    f.labeled(20, 250, 260, 40, "Stage 1 只讀 kernel", role="asm", title_cls="s-sm")
    f.labeled(340, 250, 260, 40, "kernel：ATA，要用時才讀", role="cpu", title_cls="s-sm")
    f.labeled(660, 250, 220, 40, "硬碟上的 FAT12", role="dev", title_cls="s-sm")
    f.line(604, 270, 656, 270)
    f.line(656, 280, 604, 280)
    return figure(f, "檔案系統從「開機時整個抄進記憶體」變成「留在硬碟上、要用時才讀」，寫入才有地方寫。")


# ---------------------------------------------------------------- 暫存器
def f_ports():
    f = Fig("f-ports", 340, "主通道的 ATA 暫存器：0x1F0 資料（16 位元），0x1F1 錯誤，0x1F2 磁區數，0x1F3 到 0x1F5 是 LBA 的低 24 位，"
            "0x1F6 磁碟選擇（含 LBA 的高 4 位），0x1F7 讀是狀態、寫是命令，0x3F6 讀是另一個狀態、寫是控制（nIEN）")
    regs = [("0x1F0", "資料", "16 位元：insw / outsw"), ("0x1F1", "錯誤", "讀"), ("0x1F2", "磁區數", "0 = 256"),
            ("0x1F3", "LBA 0–7", ""), ("0x1F4", "LBA 8–15", ""), ("0x1F5", "LBA 16–23", ""),
            ("0x1F6", "磁碟選擇", "1110 + LBA 24–27"), ("0x1F7", "狀態／命令", "讀是狀態、寫是命令"),
            ("0x3F6", "另一個狀態／控制", "寫 0x02 = nIEN：不要 IRQ14")]
    for i, (port, name, note) in enumerate(regs):
        y = 20 + i * 34
        f.labeled(20, y, 100, 28, port, role="cpu", title_cls="s-sm")
        f.labeled(130, y, 220, 28, name, role="c", title_cls="s-sm")
        if note:
            f.text(370, y + 19, note, "s-sm")
    return figure(f, "整顆硬碟從 CPU 看過去只是九個 I/O port。驅動就是照順序讀寫它們。")


# ---------------------------------------------------------------- 讀一個磁區的順序
def f_steps():
    f = Fig("f-steps", 380, "ata_read 讀一個磁區的順序：等 BSY 清掉；寫磁碟選擇，等 400 ns；寫磁區數與 LBA；寫 READ SECTORS 命令，等 400 ns；"
            "等 BSY 清掉而且 DRQ 舉起；從資料暫存器讀 256 個 word；多個磁區就每個都重複等 DRQ")
    steps = [("① 等 BSY = 0", "忙的時候寫暫存器會被忽略", "c"),
             ("② 磁碟選擇 0xE0 | LBA 24–27", "等 400 ns：讀 4 次 0x3F6", "asm"),
             ("③ 磁區數、LBA 0–23", "0x1F2–0x1F5", "asm"),
             ("④ 命令 0x20 READ SECTORS", "等 400 ns：BSY 舉起來", "asm"),
             ("⑤ 等 BSY = 0 且 DRQ = 1", "ERR 或 DF：失敗", "c"),
             ("⑥ insw：256 個 word", "一個磁區 512 bytes", "dev")]
    for i, (t, sub, role) in enumerate(steps):
        y = 20 + i * 58
        f.labeled(20, y, 420, 46, t, sub=sub, role=role)
        if i:
            f.line(230, y - 10, 230, y - 2)
    f.path("M440,309 C520,309 520,250 444,250")
    f.text(520, 284, "還有下一個磁區：回到 ⑤", "s-sm")
    f.text(520, 60, "沒有中斷：每一步都是", "s-sm")
    f.text(520, 82, "反覆讀 0x1F7 等狀態（輪詢）", "s-sm")
    return figure(f, "ATA 的常見錯誤幾乎都是「少等了一步」。QEMU 很寬容，真的硬碟不會。")


# ---------------------------------------------------------------- 狀態暫存器
def f_status():
    f = Fig("f-status", 250, "狀態暫存器 0x1F7 的 8 個位元，從 bit 7 到 bit 0：BSY 忙、DRDY 準備好、DF 裝置錯誤、DSC、DRQ 資料要求、"
            "CORR、IDX、ERR 錯誤。BSY = 1 的時候其他位元都不可信")
    bits = [("7", "BSY", "bios"), ("6", "DRDY", "c"), ("5", "DF", "bios"), ("4", "DSC", None),
            ("3", "DRQ", "dev"), ("2", "CORR", None), ("1", "IDX", None), ("0", "ERR", "bios")]
    for i, (b, name, role) in enumerate(bits):
        x = 20 + i * 106
        f.text(x + 46, 26, b, "s-sm")
        f.labeled(x, 34, 100, 44, name, role=role, faint=role is None)
    f.text(20, 112, "BSY = 1：硬碟在忙，其他位元都不可信，暫存器也不能寫", "s-sm")
    f.text(20, 136, "DRQ = 1：資料暫存器準備好搬一個磁區（讀：可以讀；寫：等我們給）", "s-sm")
    f.text(20, 160, "ERR、DF：命令失敗，原因在錯誤暫存器 0x1F1", "s-sm")
    f.text(20, 196, "空的匯流排讀到 0xFF（沒有控制器）；IDENTIFY 之後讀到 0：這個位置沒有硬碟", "s-sm")
    return figure(f, "驅動只看三種位元：BSY、DRQ、ERR 與 DF。其他的是歷史留下來的。")


# ---------------------------------------------------------------- LBA28
def f_lba():
    f = Fig("f-lba", 270, "LBA28 的 28 個位元怎麼放進四個暫存器：bit 0 到 7 放 0x1F3，8 到 15 放 0x1F4，16 到 23 放 0x1F5，"
            "24 到 27 放進 0x1F6 的低 4 位，0x1F6 的高 4 位是 1110（LBA 模式、master）。例子：LBA 385 = 0x181，"
            "0x1F3 = 0x81、0x1F4 = 0x01、0x1F5 = 0、0x1F6 = 0xE0")
    parts = [("24–27", "0x1F6 低 4 位", "bios", 120), ("16–23", "0x1F5", "c", 200), ("8–15", "0x1F4", "c", 200),
             ("0–7", "0x1F3", "c", 200)]
    x = 20
    f.text(20, 24, "LBA 的 28 個位元", "s-head")
    for bitsr, reg, role, w in parts:
        f.labeled(x, 36, w, 50, bitsr, sub=reg, role=role)
        x += w + 10
    f.labeled(20, 120, 220, 44, "0x1F6 = 1110 + LBA 24–27", role="bios", title_cls="s-sm")
    f.text(260, 142, "bit 6 = 1：LBA 模式；bit 4 = 0：master；bit 7、5 照慣例是 1", "s-sm")
    f.text(20, 200, "LBA 385 = 0x181：0x1F3 = 0x81、0x1F4 = 0x01、0x1F5 = 0x00、0x1F6 = 0xE0", "s-sm")
    f.text(20, 226, "高 4 位忘了放：LBA 超過 16M 個磁區（8 GB）才會出錯，要用夠大的映像才測得出來", "s-sm")
    return figure(f, "28 個位元最多 2^28 個磁區 = 128 GB。更大的硬碟要用 LBA48（另一組命令）。")


# ---------------------------------------------------------------- 三層
def f_layers():
    f = Fig("f-layers", 320, "從 FAT 到硬碟的三層：FAT 說讀分割區的磁區 0；disk_read 檢查範圍、加上 FS_LBA 129，呼叫 ata_read(129)；"
            "ata_read 寫 I/O port、輪詢、insw。Step 16 到 21 的同一個位置是 ramdisk_read，從記憶體 0x60000 抄")
    f.labeled(20, 20, 400, 52, "fat.c：read_sector(0)", sub="boot sector；它不知道下面是什麼", role="dev")
    f.labeled(20, 110, 400, 52, "disk.c：disk_read(0)", sub="檢查 0 ≤ lba < 256，再加 FS_LBA = 129", role="asm")
    f.labeled(20, 200, 400, 52, "ata.c：ata_read(129)", sub="I/O port、輪詢、insw", role="cpu")
    f.line(220, 74, 220, 106)
    f.line(220, 164, 220, 196)
    f.labeled(500, 110, 380, 52, "Step 16–21：ramdisk_read(0)", sub="從 0x60000 + 0 × 512 抄", role="c", faint=True)
    f.text(500, 200, "換掉的只有 disk 這一層的下面：", "s-sm")
    f.text(500, 224, "fat.c 只把 ramdisk_read 改名成 disk_read", "s-sm")
    f.text(20, 290, "實驗：disk_read 忘了加 129 → FAT 讀到的是 Stage 1 的程式碼", "s-sm")
    return figure(f, "分割區裡的磁區號和整顆硬碟的磁區號只差一個加法，但這個加法只能做在一個地方。")


# ---------------------------------------------------------------- 不等 DRQ
def f_nodrq():
    f = Fig("f-nodrq", 330, "實驗：送出 READ 命令之後不等 DRQ 就 insw。硬碟還沒準備好，第一次讀到全 0；"
            "資料晚一點才到、沒人拿，DRQ 一直是 1，所以下一個命令被硬碟忽略，這時搬到的是上一個命令的資料。於是一次 0、一次舊的，輪流出現。boot sector 的 55 aa 讀成 00 00，"
            "根目錄讀成亂碼")
    lanes = [("kernel", 150), ("資料暫存器", 450), ("硬碟", 750)]
    for t, x in lanes:
        f.labeled(x - 110, 20, 220, 34, t, role="cpu" if t == "kernel" else ("c" if "暫存器" in t else "dev"),
                  title_cls="s-sm")
        f.path(f"M{x:g},56 L{x:g},316", arrow=False, dashed=True)
    msgs = [(150, 750, 86, "READ LBA 129"), (150, 450, 122, "立刻 insw：還沒有資料 → 0"),
            (750, 450, 158, "LBA 129 的資料準備好（沒人拿），DRQ = 1"), (150, 750, 200, "READ 下一個磁區：DRQ 還是 1，被忽略"),
            (150, 450, 236, "insw：拿到的是上一個的資料"), (150, 750, 272, "再下一個 READ：這次有收，但又太早搬 → 0")]
    for x1, x2, y, t in msgs:
        f.line(x1, y, x2 + (6 if x2 < x1 else -6), y)
        f.text(min(x1, x2) + 12, y - 6, t, "s-sm")
    return figure(f, "不等 DRQ 不會當機，只會安靜地拿錯資料：最難查的那一種錯。")


# ---------------------------------------------------------------- 寫入與 flush
def f_flush():
    f = Fig("f-flush", 300, "寫入的路徑：outsw 把 256 個 word 交給硬碟，硬碟先放在自己的快取裡就回報完成；"
            "送 CACHE FLUSH（0xE7）之後，等 BSY 清掉，快取裡的資料才真的寫進碟片或快閃記憶體。"
            "QEMU 的硬碟是主機上的檔案，flush 的效果是主機那邊的 fsync")
    f.labeled(20, 30, 200, 52, "kernel", sub="outsw 256 個 word", role="cpu")
    f.labeled(300, 30, 240, 52, "硬碟的快取", sub="斷電就沒了", role="bios")
    f.labeled(620, 30, 260, 52, "碟片／快閃記憶體", sub="斷電還在", role="dev")
    f.line(224, 56, 296, 56)
    f.line(544, 56, 616, 56)
    f.text(560, 104, "CACHE FLUSH", "s-sm")
    f.text(20, 150, "順序：最後一個磁區送完 → 等 BSY = 0、看 ERR → 送 0xE7 → 等 400 ns → 等 BSY = 0", "s-sm")
    f.text(20, 174, "BSY 還在的時候送 flush：命令可能被忽略，函式卻回報成功（自審時修的）", "s-sm")
    f.text(20, 210, "QEMU：硬碟是主機上的 os.img，資料一寫就到主機的檔案快取，", "s-sm")
    f.text(20, 234, "所以少了 flush 在 QEMU 裡測不出來；真的硬碟斷電才會掉資料。", "s-sm")
    return figure(f, "「寫完了」有兩種意思：硬碟收下了，或硬碟存好了。檔案系統要的是後者。")


FIGS = {"f-disk": f_disk, "f-ports": f_ports, "f-steps": f_steps, "f-status": f_status, "f-lba": f_lba,
        "f-layers": f_layers, "f-nodrq": f_nodrq, "f-flush": f_flush}

if __name__ == "__main__":
    if len(sys.argv) > 1:
        for k in sys.argv[1:]:
            print(FIGS[k]())
    else:
        inject(BODY, {k: fn() for k, fn in FIGS.items()})
