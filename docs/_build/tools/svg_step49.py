#!/usr/bin/env python3
"""寫作用：產生 Step 49 章裡的機制圖，寫進 docs/_build/src/step49.body.html 的 <!--gen:id--> 標記之間。

用法：python3 docs/_build/tools/svg_step49.py            # 全部重寫進原稿
      python3 docs/_build/tools/svg_step49.py f-share    # 只印一張

這一章的顏色：紫（c）= kernel 裡的，藍綠（asm）= 第一條執行緒，綠（dev）= 第二條執行緒，橘（bios）= 出錯、空的一頁；沒有顏色 = 大家共用的。
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from svgkit import Fig, figure, inject  # noqa: E402

BODY = Path(__file__).resolve().parents[1] / "src" / "step49.body.html"


def f_share():
    f = Fig("f-share", 320, "左邊兩個行程各有一份位址空間與 fd 表，資料經過 kernel 的 pipe；右邊一個行程裡兩條執行緒，共用同一份位址空間與 fd 表，各有自己的暫存器與堆疊")
    f.text(20, 26, "兩個行程", "s-head")
    for i, (n, role) in enumerate((("行程 A", "asm"), ("行程 B", "dev"))):
        x = 20 + i * 200
        f.box(x, 40, 180, 170)
        f.ctext(x + 90, 60, n, "s-key")
        f.labeled(x + 15, 72, 150, 36, "暫存器、堆疊", role=role)
        f.labeled(x + 15, 116, 150, 36, "全域變數、heap")
        f.labeled(x + 15, 160, 150, 36, "fd 表、目前目錄")
    f.labeled(120, 232, 180, 36, "kernel 的 pipe", role="c")
    f.line(110, 212, 150, 230)
    f.line(270, 230, 310, 212)
    f.text(480, 26, "一個行程，兩條執行緒", "s-head")
    f.box(480, 40, 400, 170)
    f.labeled(500, 72, 170, 36, "第一條：暫存器、堆疊", role="asm")
    f.labeled(690, 72, 170, 36, "第二條：暫存器、堆疊", role="dev")
    f.labeled(500, 116, 360, 36, "全域變數、heap")
    f.labeled(500, 160, 360, 36, "fd 表、目前目錄")
    f.ctext(680, 60, "同一份 page directory，CR3 一樣", "s-sm")
    f.text(20, 296, "左邊要傳一個數字：寫進 pipe、抄進 kernel、再抄出來。右邊直接寫進變數，另一條就看得到。", "s-sm")
    return figure(f, "沒有顏色的框是共用的。執行緒沒有「傳資料」這件事，只有「約好誰先誰後」。")


def f_stack():
    f = Fig("f-stack", 330, "mmap 區：每一條執行緒的堆疊各 16 KB，中間空一頁。一段裡由高到低是 struct thread、參數、返回位址 0、往下長的堆疊")
    f.text(20, 26, "位址由低到高，往右", "s-head")
    x = 20
    for w, t, sub, role in ((70, "空", "4 KB", "bios"), (290, "第二條的堆疊", "16 KB", "asm"), (70, "空", "4 KB", "bios"), (290, "第三條的堆疊", "16 KB", "dev"), (70, "空", "4 KB", "bios")):
        f.labeled(x, 42, w, 44, t, sub=sub, role=role, dashed=t == "空")
        x += w + 8
    f.line(98, 90, 20, 138, arrow=False, dashed=True)
    f.line(388, 90, 870, 138, arrow=False, dashed=True)
    f.text(110, 128, "把一段放大", "s-head")
    f.labeled(20, 142, 470, 50, "堆疊往這邊長（往左，位址變小）", role="asm")
    f.line(420, 212, 300, 212)
    f.labeled(498, 142, 110, 50, "0", sub="返回位址", role="c")
    f.labeled(616, 142, 110, 50, "t", sub="first 的參數", role="c")
    f.labeled(734, 142, 136, 50, "struct thread", sub="fn、arg、號碼")
    f.ctext(553, 212, "esp 從這裡開始", "s-sm")
    f.text(20, 250, "紫色的兩格由 kernel 放：看起來就像有人用一個參數呼叫了 first。返回位址是 0，因為 first 不會返回。", "s-sm")
    f.text(20, 272, "struct thread 就放在這一段的最上面，不用另外一張表，所以兩條同時開新的也不會搶。", "s-sm")
    f.text(20, 294, "堆疊用超過 16 KB，碰到左邊空的那一頁，當場 page fault。", "s-sm")
    return figure(f, "橘色的頁不在任何一段 VMA 裡，碰到的人整個行程結束，旁邊的堆疊不會被寫壞。")


def f_leave():
    f = Fig("f-leave", 360, "第二條呼叫 exit：記下 ending、叫醒睡著的。第一條從 read 醒來拿到 EINTR，走到門口結束；第三條在 ring 3 空轉，下一個 tick 進 kernel，走到門口結束。最後一條關檔案、叫醒父行程")
    f.text(20, 26, "時間往右", "s-head")
    for n, y in (("第一條", 66), ("第二條", 146), ("第三條", 226)):
        f.text(20, y + 5, n, "s-key")
    f.labeled(100, 46, 230, 40, "睡在 read", role="asm")
    f.labeled(100, 126, 110, 40, "exit(5)", role="dev")
    f.labeled(218, 126, 170, 40, "記下 ending 和 5", role="c")
    f.labeled(396, 126, 110, 40, "自己先走", role="c")
    f.labeled(100, 206, 420, 40, "在 ring 3 空轉", role="asm")
    f.line(300, 124, 340, 88)
    f.labeled(342, 46, 190, 40, "醒來，read 回 -EINTR", role="c")
    f.labeled(540, 46, 130, 40, "門口：走", role="c")
    f.labeled(528, 206, 142, 40, "tick 進 kernel", role="c")
    f.labeled(678, 206, 192, 40, "門口：走。我是最後一條", role="c")
    f.line(774, 248, 774, 284)
    f.labeled(620, 286, 250, 40, "關檔案、叫醒父行程", role="bios")
    f.text(20, 300, "「門口」就是回 ring 3 之前的 signal_deliver。", "s-sm")
    f.text(20, 322, "走到那裡的時候，手上沒有鎖、沒有做到一半的事。", "s-sm")
    return figure(f, "沒有人去拔掉別人。每一條都是自己走出去的，和收到 SIGKILL 一樣。")


def f_ref():
    f = Fig("f-ref", 300, "睡著的 read 自己也算一個使用的人：refs 是 2。另一條 close 之後剩 1，東西還在；read 做完放手才變 0，真的關掉")
    f.text(20, 26, "開檔物件有幾個人在用", "s-head")
    cols = (("read 開始", "fd 表、read 自己", "2", None), ("另一條 close", "read 自己", "1", None), ("資料來了，read 醒來", "read 自己", "1", None), ("read 做完", "沒有人", "0", "c"))
    for i, (a, b, n, role) in enumerate(cols):
        x = 20 + i * 218
        f.labeled(x, 42, 196, 46, a, sub=b, role="asm" if i != 1 else "dev")
        f.labeled(x + 63, 104, 70, 40, n, role=role)
        if i < 3:
            f.line(x + 198, 65, x + 216, 65)
    f.ctext(772, 168, "現在才真的關", "s-sm")
    f.text(20, 206, "沒有拿參考的話", "s-head")
    f.labeled(20, 220, 196, 40, "read 開始：1")
    f.line(218, 240, 236, 240)
    f.labeled(238, 220, 196, 40, "close：0，馬上還掉", role="bios")
    f.line(436, 240, 454, 240)
    f.labeled(456, 220, 196, 40, "別人拿去用", role="bios")
    f.line(654, 240, 672, 240)
    f.labeled(674, 220, 196, 40, "read 醒來，碰到它", role="bios")
    return figure(f, "關掉的是號碼，不是東西。最後一個用的人走了，東西才還。")


ALL = {"f-share": f_share, "f-stack": f_stack, "f-leave": f_leave, "f-ref": f_ref}

if __name__ == "__main__":
    if len(sys.argv) > 1:
        print(ALL[sys.argv[1]]())
    else:
        inject(BODY, {k: v() for k, v in ALL.items()})
