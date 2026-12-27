#!/usr/bin/env python3
"""寫作用：產生 Step 21 章裡的機制圖，寫進 docs/_build/src/step21.body.html 的 <!--gen:id--> 標記之間。

用法：python3 docs/_build/tools/svg_step21.py            # 全部重寫進原稿
      python3 docs/_build/tools/svg_step21.py f-split    # 只印一張
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from svgkit import Fig, figure, inject  # noqa: E402

BODY = Path(__file__).resolve().parents[1] / "src" / "step21.body.html"


# ---------------------------------------------------------------- 分家前後
def f_split():
    f = Fig("f-split", 330, "左邊是 Step 20：shell 是 kernel 的一部分，在 ring 0，直接呼叫 fat_dir、pit_ticks、process_run、"
            "keyboard_getchar。右邊是 Step 21：kernel 裡只剩 init，shell 是 ring 3 的 SHELL.ELF，"
            "每一件事都經過 int 0x80 的 system call")
    f.text(20, 26, "Step 20：shell 在 kernel 裡", "s-head")
    f.labeled(20, 40, 400, 44, "ring 3：使用者程式（hello、echoline……）", role="dev", title_cls="s-sm")
    f.box(20, 104, 400, 196, role="cpu")
    f.text(36, 126, "ring 0：kernel", "s-sm")
    f.labeled(40, 140, 170, 140, "shell.c", sub="行編輯、指令表", role="asm")
    for i, t in enumerate(["fat_dir / fat_read", "pit_ticks", "process_run", "keyboard_getchar"]):
        f.labeled(240, 140 + i * 36, 160, 28, t, role="c", title_cls="s-sm")
        f.line(212, 210, 236, 154 + i * 36)
    f.text(480, 26, "Step 21：shell 是一個普通的程式", "s-head")
    f.labeled(480, 40, 190, 64, "SHELL.ELF", sub="ring 3、pid 16", role="dev")
    f.labeled(690, 40, 190, 64, "hello、echoline", sub="ring 3", role="dev")
    f.box(480, 154, 400, 146, role="cpu")
    f.text(496, 176, "ring 0：kernel", "s-sm")
    f.labeled(500, 190, 170, 90, "init（pid 0）", sub="spawn、等、再啟動", role="asm")
    f.labeled(690, 190, 170, 90, "system call", sub="readdir、sysinfo、ps……", role="c")
    f.line(630, 106, 630, 186)
    f.line(840, 106, 840, 186)
    f.text(641, 136, "int 0x80", "s-sm")
    f.text(760, 136, "int 0x80", "s-sm")
    return figure(f, "分家之後，shell 和 hello 一樣只能走 int 0x80 這一扇門。換一個 shell 不用重編 kernel。")


# ---------------------------------------------------------------- 指令對 system call
def f_map():
    f = Fig("f-map", 380, "shell 的每一個指令用到哪些 system call：echo 與 clear 用 write（clear 寫一個換頁字元），"
            "行編輯用 read(0)，ls 用 readdir，cat 用 open、read、close，run 用 spawn 與 wait，"
            "uptime、mem、sleep 用 sysinfo，sleep 另外用 yield，ps 用 ps，reboot 用 reboot，exit 是 main 回傳之後 crt0 的 exit")
    rows = [("鍵盤、行編輯", "read(0)、write(1)", "Step 20"),
            ("echo、clear", "write(1)；clear 寫 '\\f'", "Step 15"),
            ("ls", "readdir", "新"),
            ("cat", "open、read、close", "Step 19"),
            ("run", "spawn、wait", "Step 20"),
            ("uptime、mem", "sysinfo", "新"),
            ("sleep", "sysinfo、yield", "新"),
            ("ps", "ps", "新"),
            ("reboot", "reboot", "新"),
            ("exit", "main 回傳 → exit", "Step 15")]
    f.text(20, 24, "指令", "s-head")
    f.text(240, 24, "system call", "s-head")
    f.text(700, 24, "來自", "s-head")
    for i, (cmd, sc, src) in enumerate(rows):
        y = 34 + i * 32
        f.labeled(20, y, 190, 26, cmd, role="dev", title_cls="s-sm")
        f.line(214, y + 13, 236, y + 13)
        role = "bios" if src == "新" else "c"
        f.labeled(240, y, 420, 26, sc, role=role, title_cls="s-sm")
        f.text(700, y + 18, src, "s-sm")
    return figure(f, "這一章只加四個 system call（橘色）：其餘的門前面幾章都已經開好了。")


# ---------------------------------------------------------------- init 的迴圈
def f_init():
    f = Fig("f-init", 400, "init_run 的流程：spawn SHELL.ELF；找不到或不是 ELF 就停在收孤兒的迴圈；記憶體不夠就等一秒再試；"
            "成功就印 started，shell 還活著就收孤兒、hlt；shell 變成 zombie 之後 process_wait 收結束碼、印出來；"
            "如果 shell 活不到一秒，先等一秒，再回到開頭")
    f.labeled(330, 20, 240, 40, "process_spawn(SHELL.ELF)", role="asm", title_cls="s-sm")
    f.labeled(20, 96, 220, 52, "找不到、不是 ELF", sub="印出原因，永遠收孤兒、hlt", role="bios")
    f.labeled(660, 96, 220, 52, "記憶體、行程表不夠", sub="收孤兒、等 1 秒", role="bios")
    f.labeled(340, 96, 220, 40, "init: started (pid N)", role="c", title_cls="s-sm")
    f.line(400, 62, 160, 94)
    f.line(450, 62, 450, 94)
    f.line(510, 62, 740, 94)
    f.path("M880,122 L892,122 L892,40 L574,40")
    f.labeled(340, 170, 220, 52, "shell 還活著？", sub="是：收孤兒、hlt", role="c")
    f.line(450, 138, 450, 166)
    f.path("M560,196 C610,196 610,170 564,182")
    f.labeled(340, 250, 220, 52, "process_wait", sub="收結束碼、還頁", role="asm")
    f.line(450, 224, 450, 246)
    f.labeled(340, 330, 220, 44, "活不到 1 秒？等 1 秒", role="c", title_cls="s-sm")
    f.line(450, 304, 450, 326)
    f.path("M340,352 L300,352 L300,40 L326,40")
    f.text(20, 240, "不能 return：", "s-sm")
    f.text(20, 260, "pid 0 是排程器的最後退路", "s-sm")
    f.text(610, 270, "exit 或 ring 3 出錯被殺", "s-sm")
    f.text(610, 290, "都會走到這裡", "s-sm")
    return figure(f, "init 只有三種結局：等 shell、等一秒再試、停在收孤兒的迴圈。它自己永遠不會結束。")


# ---------------------------------------------------------------- exit 與重啟
def f_restart():
    f = Fig("f-restart", 320, "exit 的時序：shell 的 main 回傳 0，crt0 呼叫 exit(0)，task_exit 把它變成 zombie；"
            "init 的迴圈發現它不是活的，process_wait 收結束碼 0、回收 PCB 與頁，印出 exited，"
            "接著 spawn 一個新的 SHELL.ELF（pid 19），新的 shell 印出提示字元、繼續讀鍵盤")
    lanes = [("SHELL.ELF（pid 16）", 150), ("kernel", 450), ("init（pid 0）", 750)]
    for t, x in lanes:
        f.labeled(x - 110, 20, 220, 34, t, role="dev" if "SHELL" in t else ("asm" if "init" in t else "cpu"),
                  title_cls="s-sm")
        f.path(f"M{x:g},56 L{x:g},306", arrow=False, dashed=True)
    msgs = [(150, 450, 86, "exit：main 回傳 0 → exit(0)"),
            (450, 750, 130, "task_exit：變成 zombie、換別人跑"),
            (750, 450, 174, "task_alive(16) = 0 → process_wait"),
            (450, 750, 218, "結束碼 0；PCB、頁還了"),
            (750, 450, 262, "spawn SHELL.ELF → pid 19")]
    for x1, x2, y, t in msgs:
        f.line(x1, y, x2 + (6 if x2 < x1 else -6), y)
        f.text(min(x1, x2) + 12, y - 6, t, "s-sm")
    f.labeled(40, 276, 220, 30, "新的 shell：vibeOS>", role="dev", title_cls="s-sm")
    f.line(450, 290, 264, 290)
    return figure(f, "shell 結束不是系統結束：init 收完它，馬上換一個新的上來讀鍵盤。")


# ---------------------------------------------------------------- 結構的長相
def f_abi():
    f = Fig("f-abi", 330, "兩個結構的位元組排列：kernel 的 struct fat_file 是 name 13 bytes、補 3 bytes、size 4 bytes、cluster 2 bytes、"
            "再補 2 bytes，共 24 bytes；給使用者的 struct dirent 是 size 4 bytes、name 16 bytes，共 20 bytes。"
            "把 fat_file 原樣抄進 dirent：shell 把 NOTE 這四個字元當成 size，名字從第 5 個字元開始，"
            "多出來的 4 bytes 寫到 dirent 後面")
    unit = 34

    def row(y, title, cells):
        f.text(20, y - 8, title, "s-head")
        x = 20
        for w, t, role in cells:
            f.labeled(x, y, w * unit, 36, t, role=role, title_cls="s-sm")
            x += w * unit
    row(40, "kernel 的 struct fat_file（24 bytes，內部用）",
        [(13, "name[13]：NOTES.TXT\\0…", "c"), (3, "補", None), (4, "size", "asm"), (2, "cl.", "c"), (2, "補", None)])
    row(130, "給使用者的 struct dirent（20 bytes，ABI）",
        [(4, "size", "asm"), (16, "name[16]：NOTES.TXT\\0…", "c")])
    f.text(20, 210, "把最上面那一塊原樣抄進中間那一塊：", "s-sm")
    f.labeled(20, 222, 4 * unit, 36, "N O T E", role="bios", title_cls="s-sm")
    f.labeled(20 + 4 * unit, 222, 16 * unit, 36, "S.TXT\\0 … size … cluster", role="bios", title_cls="s-sm")
    f.labeled(20 + 20 * unit, 222, 4 * unit, 36, "越界 4 bytes", role="bios", title_cls="s-sm", dashed=True)
    f.text(20, 290, "shell 讀到 size = 0x45544F4E = 1163153230，名字是 S.TXT（實驗）", "s-sm")
    return figure(f, "ABI 是另外寫的合約。kernel 內部的 struct 換欄位、換順序，使用者程式都不該跟著壞。")


# ---------------------------------------------------------------- 清成 0
def f_zero():
    f = Fig("f-zero", 290, "kernel 堆疊上的 struct dirent：sys_readdir 剛進來時，這 20 bytes 是上一個函式留下的舊資料。"
            "只填 size 與名字的話，名字結尾的 0 後面那些 bytes 還是舊資料，copy_to_user 會連它們一起抄給使用者。"
            "先整個清成 0 再填，抄出去的只有該給的東西")
    unit = 38

    def strip(y, title, cells):
        f.text(20, y - 8, title, "s-head")
        x = 20
        for w, t, role in cells:
            f.labeled(x, y, w * unit, 36, t, role=role, title_cls="s-sm")
            x += w * unit
    strip(36, "不清：", [(4, "size 1600", "asm"), (10, "NOTES.TXT（沒有結尾的 \\0）", "c"), (6, "舊資料：kernel 的位址？", "bios")])
    strip(120, "先清成 0：", [(4, "size 1600", "asm"), (10, "NOTES.TXT\\0", "c"), (6, "0 0 0 0 0 0", "dev")])
    f.text(20, 200, "名字結尾的 \\0 也是清出來的：沒清，名字後面直接接著亂碼，還連舊資料一起給了使用者。", "s-sm")
    f.text(20, 224, "kernel 堆疊上的舊資料可能是指標、別的行程的資料：這叫資訊洩漏。", "s-sm")
    f.text(20, 248, "sys_readdir、sys_sysinfo、sys_ps 都先 zero() 再填。", "s-sm")
    return figure(f, "抄給使用者的每一個 byte 都要是 kernel 有意給的：結構先清成 0。")


# ---------------------------------------------------------------- 一行一行
def f_line():
    f = Fig("f-line", 330, "使用者打 run echoline、Enter、hi、Enter。shell 的 read(0) 拿到 Enter 就返回，"
            "後面的 h、i 留在 kernel 的鍵盤緩衝區；shell 執行 run，spawn ECHOLINE，ECHOLINE 的 read(0) 拿到 h、i、Enter。"
            "如果 read 一次把緩衝區裡現有的都拿走，hi 會被 shell 讀進自己的 keys 陣列，ECHOLINE 永遠等不到")
    f.text(20, 24, "kernel 的鍵盤緩衝區", "s-head")
    keys = list("run echoline") + ["⏎", "h", "i", "⏎"]
    for i, k in enumerate(keys):
        role = "dev" if i <= 12 else "asm"
        f.labeled(20 + i * 50, 36, 46, 36, k if k != " " else "␣", role=role, title_cls="s-sm")
    f.path("M20,84 L20,96 L666,96 L666,84", arrow=False)
    f.text(250, 116, "shell 的 read(0)：拿到 ⏎ 就返回", "s-sm")
    f.path("M670,84 L670,96 L816,96 L816,84", arrow=False)
    f.text(640, 116, "留給下一個讀者", "s-sm")
    f.labeled(20, 150, 360, 52, "SHELL.ELF", sub="getc 一個一個拿：run echoline ⏎ → spawn", role="dev")
    f.labeled(500, 150, 360, 52, "ECHOLINE.ELF", sub="read(0) 拿到 h i ⏎", role="asm")
    f.line(384, 176, 496, 176)
    f.text(404, 168, "spawn", "s-sm")
    f.text(20, 240, "如果 read 把現有的全部拿走：h、i、⏎ 跑進 shell 的 keys 陣列，ECHOLINE 等不到。", "s-sm")
    f.text(20, 264, "終端機的「一行一行」（canonical）模式也是這樣：read 最多讀到一行的結尾。", "s-sm")
    f.text(20, 288, "副作用：Enter 的放開碼一定留在緩衝區，sleep 丟幾個 scancode 又固定下來。", "s-sm")
    return figure(f, "鍵盤只有一個，讀的人卻會換：read 在行尾停下來，剩下的才分得對。")


# ---------------------------------------------------------------- 唯讀的行緩衝區
def f_rodata():
    f = Fig("f-rodata", 300, "實驗：把 shell 的行緩衝區放進 .rodata。loader 把 text 段（含 .rodata）收成唯讀，"
            "shell 打第一個字就寫進唯讀頁，ring 3 的 #PF，kernel 結束它、結束碼 -1；init 收它、啟動新的 shell，"
            "新的 shell 收到下一個按鍵又出錯。沒有按鍵的時候它好好地等著，所以三個按鍵只重啟三次")
    f.labeled(20, 30, 260, 52, "text 段（唯讀）", sub=".text、.rodata、line[65]", role="bios")
    f.labeled(20, 100, 260, 52, "data 段（可寫）", sub=".data、.bss、keys[16]", role="dev")
    f.labeled(360, 30, 240, 52, "line[0] = 'l'", sub="寫唯讀頁：ring 3 的 #PF", role="bios")
    f.line(284, 56, 356, 56)
    f.labeled(660, 30, 220, 52, "kernel 結束 pid 16", sub="結束碼 -1", role="cpu")
    f.line(604, 56, 656, 56)
    seq = [("started 16", "c"), ("按 l：-1", "bios"), ("started 17", "c"), ("按 s：-1", "bios"), ("started 18", "c"), ("等按鍵…", "asm")]
    for i, (t, role) in enumerate(seq):
        f.labeled(20 + i * 146, 190, 134, 36, t, role=role, title_cls="s-sm")
        if i:
            f.line(20 + i * 146 - 12, 208, 20 + i * 146 - 2, 208)
    f.text(20, 176, "init 的時間軸", "s-head")
    f.text(20, 260, "換成一啟動就壞的 shell 才會停不下來：15 秒重啟 14 次（每次等一秒）、258 次（不等）。", "s-sm")
    return figure(f, "init 一定會重啟 shell；壞掉的 shell 也會一直被重啟。所以重啟之間要有間隔。")


FIGS = {"f-split": f_split, "f-map": f_map, "f-init": f_init, "f-restart": f_restart, "f-abi": f_abi,
        "f-zero": f_zero, "f-line": f_line, "f-rodata": f_rodata}

if __name__ == "__main__":
    if len(sys.argv) > 1:
        for k in sys.argv[1:]:
            print(FIGS[k]())
    else:
        inject(BODY, {k: fn() for k, fn in FIGS.items()})
