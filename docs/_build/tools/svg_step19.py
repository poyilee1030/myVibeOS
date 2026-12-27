#!/usr/bin/env python3
"""寫作用：產生 Step 19 章裡的機制圖，寫進 docs/_build/src/step19.body.html 的 <!--gen:id--> 標記之間。

用法：python3 docs/_build/tools/svg_step19.py            # 全部重寫進原稿
      python3 docs/_build/tools/svg_step19.py f-layers   # 只印一張
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from svgkit import Fig, figure, inject  # noqa: E402

BODY = Path(__file__).resolve().parents[1] / "src" / "step19.body.html"


# ---------------------------------------------------------------- 三層：fd → 開檔物件 → 檔案
def f_layers():
    f = Fig("f-layers", 330, "一個 fd 背後有三層：使用者手上只有整數 3；kernel 用它查 PCB 裡的 files[3]，"
            "得到一個開檔物件 struct file，裡面記著位移 off 和 FAT 的檔案資訊（名字、大小、第一個 cluster）；"
            "fat_read 再照 FAT 的 cluster 鏈到 RAM disk 上讀資料")
    f.labeled(20, 40, 180, 56, "使用者：int fd = 3", sub="只是一個小整數", role="host")
    f.labeled(250, 40, 190, 56, "PCB：files[3]", sub="kernel 的表，查之前先檢查範圍", role="asm")
    f.labeled(490, 40, 190, 56, "struct file", sub="off = 讀到哪裡（每次開檔各一份）", role="c")
    f.labeled(730, 40, 150, 56, "struct fat_file", sub="名字、大小、cluster", role="dev")
    for x1, x2 in ((204, 246), (444, 486), (684, 726)):
        f.line(x1, 68, x2, 68)
    f.labeled(560, 150, 320, 52, "FAT 的 cluster 鏈：2 → 9 → 16 → 23", sub="fat_read 照鏈讀 RAM disk 的磁區", role="dev")
    f.line(805, 100, 760, 146)
    f.text(20, 140, "使用者看得到的", "s-head")
    f.text(20, 164, "只有第一格。", "s-sm")
    f.text(20, 188, "其他每一格都在 kernel 裡，", "s-sm")
    f.text(20, 212, "使用者改不到、也拿不到它們的位址。", "s-sm")
    f.text(20, 260, "fd 是「這個行程的第幾格」：同一個數字在兩個行程裡是不同的檔案；", "s-sm")
    f.text(20, 284, "同一個檔案開兩次是兩個 struct file，位移各自獨立；三層各管一件事：", "s-sm")
    f.text(20, 308, "誰開的（PCB）、讀到哪（struct file）、檔案在哪（FAT）。", "s-sm")
    return figure(f, "fd 是一張表的索引，不是指標。kernel 每次都重新查表、檢查，使用者只能指定格子，不能指定記憶體。")


# ---------------------------------------------------------------- 兩個行程的 fd 表
def f_tables():
    f = Fig("f-tables", 346, "兩個行程各有自己的 fd 表（每個 8 格，0 到 2 是主控台）。行程 A 的 fd 3 指向一個開檔物件"
            "（NOTES.TXT，off 1600），fd 4 指向另一個（README.TXT，off 0）；行程 B 的 fd 3 指向第三個開檔物件"
            "（NOTES.TXT，off 300）。A 與 B 的 fd 3 是不同的東西，同一個 NOTES.TXT 也有兩個各自的位移")
    for col, (who, rows) in enumerate((("行程 A 的 files[]", ["主控台", "主控台", "主控台", "→ ①", "→ ②", "空", "空", "空"]),
                                        ("行程 B 的 files[]", ["主控台", "主控台", "主控台", "→ ③", "空", "空", "空", "空"]))):
        x = 20 + col * 440
        f.text(x, 26, who, "s-head")
        for i, t in enumerate(rows):
            y = 36 + i * 32
            role = "asm" if i < 3 else ("c" if "→" in t else None)
            f.box(x, y, 56, 28, role=role, rx=3, faint=role is None)
            f.ctext(x + 28, y + 19, str(i), "s-mono")
            f.text(x + 66, y + 19, t, "s-sm")
    objs = [(200, 132, "① NOTES.TXT，off 1600"), (200, 164, "② README.TXT，off 0"), (640, 132, "③ NOTES.TXT，off 300")]
    for x, y, t in objs:
        f.labeled(x, y - 4, 200, 28, t, role="c", title_cls="s-sm")
    f.text(20, 330, "fd 是每個行程自己的編號；開檔物件記位移。A 讀完 NOTES 不會影響 B 讀到哪裡。", "s-sm")
    return figure(f, "fd 表在 PCB 裡，一個行程一張。open 兩次同一個檔案，得到兩個開檔物件、兩個獨立的位移。")


# ---------------------------------------------------------------- 最小的空號
def f_lowest():
    f = Fig("f-lowest", 300, "FILES.ELF 的 fd 分配順序：open 拿到 3，再 open 拿到 4，再開三個拿到 5、6、7，"
            "表滿了第六個回 -24（EMFILE）；close(3) 之後，下一個 open 拿回最小的空號 3")
    steps = [("open notes", [3]), ("open readme", [3, 4]), ("open × 3", [3, 4, 5, 6, 7]), ("open → -24", [3, 4, 5, 6, 7]),
             ("close(3)", [4, 5, 6, 7]), ("open → 3", [3, 4, 5, 6, 7])]
    for r, (t, used) in enumerate(steps):
        y = 36 + r * 40
        f.text(20, y + 20, t, "s-sm")
        for fd in range(8):
            x = 150 + fd * 60
            role = "asm" if fd < 3 else ("c" if fd in used else None)
            if r == 3 and fd >= 3:
                role = "bios"
            f.box(x, y, 52, 30, role=role, rx=3, faint=role is None)
            f.ctext(x + 26, y + 20, str(fd), "s-mono")
    f.text(650, 56, "0–2：主控台，不在表裡", "s-sm")
    f.text(650, 176, "8 格都滿了：-EMFILE", "s-sm")
    f.text(650, 256, "3 空出來：再給 3", "s-sm")
    f.text(20, 290, "「最小的空號」是 POSIX 的規定：shell 先 close(1) 再 open 一個檔案，新的 fd 就是 1，輸出就導進檔案了（Step 27 用的是 dup2）。", "s-sm")
    return figure(f, "open 從 3 起找第一個空格。規則簡單到可以預測，這正是 I/O 重導向依賴的性質。")


# ---------------------------------------------------------------- read 的路
def f_read():
    f = Fig("f-read", 320, "read(fd, buf, len) 在 kernel 裡的路：lookup 檢查 fd 的範圍、查表；先確認 buf 本身可寫"
            "（長度 0 也查）；然後迴圈：fat_read 從 off 讀最多 512 bytes 進 kernel 堆疊上的 buf，copy_to_user 交給使用者，"
            "成功才把 off 往前推；fat_read 回 0 就是檔尾，回傳讀到的總數")
    boxes = [(20, 160, "lookup(fd)", "範圍 3–7、表裡有東西", "asm"), (200, 200, "copy_to_user(buf, \"\", 0)", "buf 本身要可寫", "c"),
             (420, 220, "fat_read(off, kbuf, ≤ 512)", "讀進 kernel 堆疊", "dev"), (660, 220, "copy_to_user(buf + done)", "交給使用者", "c")]
    for x, w, t, sub, role in boxes:
        f.labeled(x, 40, w, 56, t, sub=sub, role=role)
    f.line(182, 68, 196, 68)
    f.line(402, 68, 416, 68)
    f.line(642, 68, 656, 68)
    f.labeled(660, 150, 220, 44, "off += got；done += got", role="c", title_cls="s-sm")
    f.line(770, 100, 770, 146)
    f.path("M660,172 L520,172 L520,100")
    f.text(540, 190, "還沒滿 len：再讀一段", "s-sm")
    f.text(20, 140, "錯誤：", "s-head")
    f.text(20, 164, "fd 不對 → -9（EBADF）", "s-sm")
    f.text(20, 188, "buf 不能寫 → -14（EFAULT）", "s-sm")
    f.text(20, 212, "FAT 壞了 → -5（EIO）", "s-sm")
    f.text(20, 236, "中途出錯但已經交出一些 → 回傳已交出的數量", "s-sm")
    f.text(20, 276, "檔尾：fat_read 回 0，迴圈結束。讀 100、讀 100 … 第 17 次 read 拿到 0：使用者就知道讀完了。", "s-sm")
    f.text(20, 300, "位移只在 copy_to_user 成功之後才前進：交不出去的資料下一次還讀得到。", "s-sm")
    return figure(f, "資料先進 kernel、再交給使用者；位移跟著「已經交出去的」走，不跟著「已經讀到的」走。")


# ---------------------------------------------------------------- 位移與 cluster
def f_offset():
    f = Fig("f-offset", 270, "NOTES.TXT 有 1600 bytes，在 cluster 2、9、16、23（各 512 bytes，最後一個只用 64）。"
            "FILES.ELF 每次讀 100 bytes：第 1 次讀 0–99，第 6 次讀 500–599 跨過 cluster 2 與 9 的交界，"
            "第 16 次讀 1500–1599，第 17 次 off = 1600 已在檔尾，回 0")
    x0, scale = 20, 860 / 1600
    for i, (c, a, b) in enumerate(((2, 0, 512), (9, 512, 1024), (16, 1024, 1536), (23, 1536, 1600))):
        f.labeled(x0 + a * scale, 40, (b - a) * scale - 4, 40, f"cluster {c}" if c != 23 else "23", role="dev", title_cls="s-sm")
    for k in range(16):
        a = k * 100
        role = "bios" if k in (0, 5, 15) else None
        f.box(x0 + a * scale, 96, 100 * scale - 3, 24, role=role, rx=2, faint=role is None)
    f.text(x0, 140, "第 1 次", "s-sm")
    f.text(x0 + 500 * scale, 140, "第 6 次：跨 cluster", "s-sm")
    f.text(x0 + 1500 * scale - 40, 140, "第 16 次", "s-sm")
    for v in (0, 512, 1024, 1536):
        f.text(x0 + v * scale, 164, str(v), "s-mono", anchor="middle" if v else None)
    f.text(x0 + 1600 * scale, 182, "1600（檔尾）", "s-sm", anchor="end")
    f.text(20, 204, "使用者只說「再讀 100」；從哪裡開始讀由開檔物件的 off 決定，哪個 cluster 由 fat_read 照 FAT 找。", "s-sm")
    f.text(20, 228, "第 17 次：off = 1600 = 檔案大小，fat_read 回 0，read 回 0。", "s-sm")
    f.text(20, 252, "16 次 read、每次 1 次 system call：一個 byte 一個 byte 讀的話要 1600 次。", "s-sm")
    return figure(f, "read 的「讀到哪裡」記在 kernel 的開檔物件裡，不在使用者的程式裡。")


# ---------------------------------------------------------------- 檔名：一個 byte 一個 byte
def f_name():
    f = Fig("f-name", 320, "copy_str_from_user 把使用者的檔名一個 byte 一個 byte 抄進 kernel 的 name[13]：每個 byte 先檢查那一頁，"
            "碰到 0 就回傳長度；抄了 13 個 byte 都沒有 0 就回 -36（ENAMETOOLONG）；中途碰到不能讀的頁回 -14。"
            "不能先用 copy_from_user 抄固定 13 bytes：字串可能就在一頁的最後，後面那一頁沒映射")
    f.text(20, 26, "name[13]（kernel 堆疊上）", "s-head")
    cases = [("notes.txt", "n o t e s . t x t \\0", "回 9：長度", "c", 10),
             ("averylongname.txt", "a v e r y l o n g n a m e", "13 個 byte 都不是 0：-36", "bios", 13),
             ("0x00100000", "（第一個 byte 那一頁沒有 U）", "-14", "bios", 0)]
    for r, (arg, chars, res, role, n) in enumerate(cases):
        y = 40 + r * 64
        f.text(20, y + 22, f"open(\"{arg}\")" if r < 2 else "open(kernel address)", "s-mono")
        for i in range(13 if r < 2 else 0):   # 第三列：第一個 byte 就讀不到，什麼都沒抄
            x = 230 + i * 34
            fill = role if i < n else None
            f.box(x, y + 4, 30, 30, role=fill, rx=3, faint=fill is None)
        toks = chars.split(" ")
        if r < 2:
            for i, t in enumerate(toks[:13]):
                f.ctext(230 + i * 34 + 15, y + 24, t, "s-mono")
        else:
            f.text(240, y + 24, chars, "s-sm")
        f.text(230, y + 52, res, "s-sm")
    f.text(20, 248, "為什麼不直接 copy_from_user(name, ptr, 13)？字串 \"a.txt\" 可能放在一頁的最後 6 個 byte，", "s-sm")
    f.text(20, 272, "後面那一頁沒映射：抄固定 13 bytes 會回 -14，可是這個字串本身完全合法。", "s-sm")
    f.text(20, 296, "長度事先不知道的資料（字串）只能邊抄邊查，碰到 0 就停。", "s-sm")
    return figure(f, "從使用者那裡拿字串有兩個上限：一個是頁（每個 byte 都要能讀），一個是長度（不能讓使用者決定 kernel 抄多少）。")


# ---------------------------------------------------------------- close 的順序
def f_close():
    f = Fig("f-close", 348, "file_close 先把 files[fd] 設成 0，再 kfree 開檔物件；第二次 close 查表查到 0，回 -9，不會再 kfree。"
            "實驗裡不清表格：第二次 close 把同一塊記憶體 kfree 兩次（heap 擋下來），read(3) 用的是已經釋放的物件，"
            "下一個 open 找不到空格回 -24，結束時 file_close_all 又把它們全部 kfree 一次")
    f.text(20, 26, "正確：先清表格、再釋放", "s-head")
    f.labeled(20, 40, 200, 44, "files[3] = 0", role="c", title_cls="s-sm")
    f.labeled(260, 40, 200, 44, "kfree(f)", role="c", title_cls="s-sm")
    f.labeled(500, 40, 380, 44, "再 close(3)：查到 0 → -9，什麼都不做", role="c", title_cls="s-sm")
    f.line(224, 62, 256, 62)
    f.line(464, 62, 496, 62)
    f.text(20, 126, "錯誤（實驗）：只釋放、不清表格", "s-head")
    rows = [("files[3] 還指著已釋放的記憶體", "dangling pointer"),
            ("再 close(3)：kfree 同一塊第二次", "double free（heap 的檢查擋下）"),
            ("read(3, …)：用的是已經釋放的物件", "use after free"),
            ("open 找不到空格", "-24：表格永遠是滿的"),
            ("結束：file_close_all 再釋放一次", "又是 double free")]
    for i, (a, b) in enumerate(rows):
        y = 140 + i * 36
        f.labeled(20, y, 400, 30, a, role="bios", title_cls="s-sm")
        f.text(440, y + 20, b, "s-sm")
    f.text(20, 336, "heap 的 kfree 會驗證區塊（Step 11），所以這次只是印警告；沒有這層檢查的配置器，這就是記憶體損毀。", "s-sm")
    return figure(f, "釋放之前先把唯一的參照拿掉：表裡不能留著指向已釋放記憶體的指標。")


# ---------------------------------------------------------------- 資源跟著行程走
def f_life():
    f = Fig("f-life", 300, "開檔物件從 heap 拿，什麼時候還？行程呼叫 close 時還一個；行程 exit（或被 ring 3 例外殺掉）時，"
            "task_exit 呼叫 file_close_all 全部還；被別的 task 用 task_kill 殺掉的不會走 task_exit，"
            "由 reap 回收 PCB 之前補關。FILES.ELF 結束時開著 5 個，heap 回到原本的大小")
    f.labeled(20, 40, 200, 50, "open", sub="kmalloc 一個 struct file", role="c")
    f.labeled(260, 40, 200, 50, "close(fd)", sub="kfree 一個", role="c")
    f.line(224, 65, 256, 65)
    paths = [("exit / ring 3 例外", "task_exit → file_close_all(current)", 120),
             ("被 task_kill 殺掉", "reap → file_close_all(t)（回收 PCB 之前）", 176)]
    for t, sub, y in paths:
        f.labeled(20, y, 200, 44, t, role="asm", title_cls="s-sm")
        f.labeled(260, y, 400, 44, sub, role="c", title_cls="s-sm")
        f.line(224, y + 22, 256, y + 22)
    f.labeled(700, 120, 180, 100, "heap 還原", sub="FILES.ELF：5 個沒關", role="dev")
    f.line(664, 142, 696, 160)
    f.line(664, 198, 696, 184)
    f.text(20, 258, "實驗把這兩處都拿掉：FILES.ELF 結束後 heap 少了 5 塊開檔物件，每跑一次就再少 5 塊。", "s-sm")
    f.text(20, 282, "file_close_all 對已經關過的格子什麼都不做（表格是 0），所以兩處都呼叫也不會重複釋放。", "s-sm")
    return figure(f, "行程拿走的每一樣 kernel 資源，都要有一條「行程不在了」也會走到的回收路徑。")


# ---------------------------------------------------------------- 錯誤碼
def f_errno():
    f = Fig("f-errno", 290, "這一章用到的錯誤碼：ENOENT 2（open 找不到檔案）、EIO 5（read 時 FAT 壞了）、EBADF 9（fd 沒開或超出範圍）、"
            "ENOMEM 12（heap 不夠給開檔物件）、EFAULT 14（指標不能用）、EMFILE 24（fd 表滿了）、ENAMETOOLONG 36（檔名超過 12 個字）")
    rows = [("2", "ENOENT", "open", "沒有這個檔案"), ("5", "EIO", "read", "FAT 的鏈壞了"),
            ("9", "EBADF", "read、close、write", "fd 沒開、或超出 0–7"), ("12", "ENOMEM", "open", "heap 給不出開檔物件"),
            ("14", "EFAULT", "open、read", "檔名或緩衝區的指標不能用"), ("24", "EMFILE", "open", "這個行程的 fd 表滿了"),
            ("36", "ENAMETOOLONG", "open", "13 個 byte 裡沒有結尾的 0")]
    hx = [20, 80, 240, 440]
    for x, t in zip(hx, ("值", "名字", "誰會回", "意思")):
        f.text(x, 26, t, "s-head")
    for i, (v, n, who, mean) in enumerate(rows):
        y = 36 + i * 34
        role = "c" if i % 2 == 0 else "dev"
        f.box(20, y, 860, 30, role=role, rx=3)
        f.text(hx[0] + 8, y + 20, "-" + v, "s-mono")
        f.text(hx[1], y + 20, n, "s-mono")
        f.text(hx[2], y + 20, who, "s-sm")
        f.text(hx[3], y + 20, mean, "s-sm")
    f.text(20, 282, "數字和 Linux 的 errno 一樣（kernel/syscall_nr.h），kernel 與使用者程式共用同一份。", "s-sm")
    return figure(f, "錯誤碼是 system call 的一部分介面：同一種錯誤永遠回同一個數字，使用者程式才能據以處理。")


FIGS = {"f-layers": f_layers, "f-tables": f_tables, "f-lowest": f_lowest, "f-read": f_read, "f-offset": f_offset,
        "f-name": f_name, "f-close": f_close, "f-life": f_life, "f-errno": f_errno}

if __name__ == "__main__":
    if len(sys.argv) > 1:
        for k in sys.argv[1:]:
            print(FIGS[k]())
    else:
        inject(BODY, {k: fn() for k, fn in FIGS.items()})
