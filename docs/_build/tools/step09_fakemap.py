#!/usr/bin/env python3
"""寫作用（Step 9 自審）：把 kernel/kernel.c 的 pmm_init() 前面插一段「假的 E820 地圖」，
驗證 PMM 不會配出重疊的保留區、也不收保留區的還頁。不是讀者要跑的指令。

用法（在 repo 根目錄、Step 9 的 commit 上）：
  cp kernel/kernel.c /tmp/kernel.c.orig
  python3 docs/_build/tools/step09_fakemap.py
  make && timeout 4 qemu-system-x86_64 -drive format=raw,file=build/os.img -display none -serial file:build/serial.log
  grep -a '^\[rt\]\|^pmm: [0-9]' build/serial.log
  cp /tmp/kernel.c.orig kernel/kernel.c
"""
# 暫時的回歸實驗：在 pmm_init 之前把 0x500 的地圖換成「有洞、有重疊」的假地圖
import re,sys
from pathlib import Path
p=Path("kernel/kernel.c"); t=p.read_text()
inj='''    {   /* 假地圖：usable 1–15 MB、reserved 15–16 MB、usable 16–64 MB、以及一筆和 usable 重疊的 reserved 60–61 MB */
        volatile uint32_t *cnt = (volatile uint32_t *)0x500;
        volatile uint32_t *e = (volatile uint32_t *)0x508;
        uint32_t ents[5][4] = { {0, 0x9fc00, 1, 1}, {0x100000, 0xE00000, 1, 1}, {0xF00000, 0x100000, 2, 1},
                                {0x1000000, 0x3000000, 1, 1}, {0x3C00000, 0x100000, 2, 1} };
        for (int i = 0; i < 5; i++) { e[i*6+0]=ents[i][0]; e[i*6+1]=0; e[i*6+2]=ents[i][1]; e[i*6+3]=0; e[i*6+4]=ents[i][2]; e[i*6+5]=ents[i][3]; }
        *cnt = 5;
    }
    pmm_init();
    vga_write(pmm_free_frame(0x00F00000) == 0 ? "[rt] free of reserved hole ACCEPTED\\n" : "[rt] free of reserved hole rejected\\n");
    { uint32_t hit = 0; for (uint32_t i = 0; i < 20000; i++) { uint32_t a = pmm_alloc_frame(); if (a >= 0x3C00000 && a < 0x3D00000) hit = a; if (!a) break; }
      vga_write(hit ? "[rt] overlapped reserved frame HANDED OUT\\n" : "[rt] overlapped reserved never handed out\\n"); }
'''
t=re.sub(r"    pmm_init\(\);[^\n]*\n", lambda m: inj, t, count=1)
p.write_text(t)
