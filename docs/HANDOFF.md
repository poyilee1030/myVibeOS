# 交接文件（寫作用，不進教材）

**現在在做什麼**：階段十二到十五（Step 44–59，選修：TCP、執行緒、圖形畫面、在系統裡寫程式）2027-01-01 排進 ROADMAP；階段十二（Step 44–48，TCP）同一天開工，2027-01-02 全部完成；階段十三（Step 49–51，執行緒）2027-01-02 開工，同一天全部完成；階段十四（Step 52–56，圖形畫面）2027-01-02 開工，同一天全部完成；階段十五（Step 57–59，在系統裡寫程式）2027-01-03 開工，同一天全部完成，ROADMAP 排定的到這裡為止；階段八到十一（Step 29–43，選修：網路、虛擬記憶體進階、檔案系統進階、多核心）2026-12-30 排進 ROADMAP；階段八（Step 29–33，網路）2026-12-30 開工，同一天全部完成，階段九（Step 34–36，虛擬記憶體進階）2026-12-30 開工，同一天全部完成（`KERNEL_SECTORS` 已調到 256，硬碟多了 2 MB 的 swap 區）；階段十（Step 37–39，檔案系統進階）2026-12-30 開工，Step 37–39 都完成；階段十一（Step 40–43，多核心）2026-12-31 開工，同一天全部完成（`KERNEL_SECTORS` 調到 320）；階段七（Step 24–28，選修）從 2026-12-22 開始，2026-12-22 全部完成；階段六（Step 18–23，選修：shell 進 ring 3、ATA 硬碟、可寫的 FAT12）2026-12-20 全部完成；階段五（Step 13–17）已完成；前 15 章已寫完；2026-12-20 起 Step 1–7 照 Step 8 之後的密度補圖（產生器 tools/svg_stepNN.py，共用 tools/svgkit.py，圖寫進原稿的 <!--gen:id--> 標記之間）。
**下一步**：每個新 step 照 incremental-html-textbook 加一章（見下方「新章 checklist」）。

## 使用者的決定（2026-11-18）

- 讀者：使用者本人，熟 C、x86 組語只聽過；學 OS 底層＋準備面試 → 每章 3–5 個 `.ask` 面試框。
- 一個 step 一章，`stepNN.html`；預備章 `pa.html`；舊版搬到 `docs-old/`。
- 舊的 `scripts/check-docs.py` 與 `scripts/test_check_docs.py` 退役（換成 docs/_build/ 的工具與 `test_check.py`），CLAUDE.md「文件」一節與 ROADMAP 的流程、DoD、產出路徑已改（2026-11-18）。
- GAS 不換 NASM（使用者授權由我判斷；理由寫在預備 A A.8）。repo 由 AI agent 寫成，選擇沒有記錄理由 → 章裡照實寫「repo 沒有記錄理由」＋事後對照表。
- repo 的問題（過期註解、ROADMAP 不符）不改 repo，寫進章的「讀 code 不盡信文件」框（`.note.warn`）。
- **節奏：寫到一半停下來問一次**（使用者原話「寫到一半時停下來問一次就好」）。共 9 章（pa、step00–07）→ 寫完 pa、step00–03（5 章）後停一次。
- 2026-11-18 停頓點回覆：面試框的一般知識保留；繼續寫 Step 4–7。舊文件路徑註解 → 2026-11-18 同意改成新路徑（已改）。後半段面試框的一般知識保留；FACTS.md、HANDOFF.md、_build/ 保留。

## 進度

| 章 | 狀態 | 備註 |
|---|---|---|
| 基礎建設 | 完成 | template / build / run / check / check_book / tools/shot.py |
| 預備 A | 完成（未經使用者確認） | 中文 4749 字；3 張 SVG 截圖看過 |
| Step 0 | 完成 | 中文 3485 字；1 張 SVG 看過；從零重建工具鏈驗證過指令 |
| Step 1 | 完成 | 中文約 3930 字；11 張 SVG（2026-12-20 補 9 張，產生器 tools/svg_step01.py，rsvg-convert 看過）；實驗推翻兩個原本的預期（見 FACTS） |
| Step 2 | 完成 | 中文約 3010 字；9 張 SVG（2026-12-20 補 8 張，產生器 tools/svg_step02.py，rsvg-convert 看過） |
| Step 3 | 完成 | 中文約 3340 字；10 張 SVG＋VGA 截圖（2026-12-20 補 8 張，產生器 tools/svg_step03.py）。**寫到一半的停頓點：在這裡問了使用者** |
| Step 4 | 完成 | 中文約 3150 字；9 張 SVG（2026-12-20 補 7 張，產生器 tools/svg_step04.py） |
| Step 5 | 完成 | 中文約 3080 字；9 張 SVG＋VGA 截圖（2026-12-20 補 7 張，產生器 tools/svg_step05.py） |
| Step 6 | 完成 | 中文約 3590 字；9 張 SVG（2026-12-20 補 7 張，產生器 tools/svg_step06.py） |
| Step 7 | 完成 | 中文約 3480 字；10 張 SVG（2026-12-20 補 8 張，產生器 tools/svg_step07.py）；回填 Step 3 一句（承諾修正） |
| 收尾 | 完成 | CLAUDE.md、ROADMAP、退役 check-docs.py、test_check.py、全書驗收、PR |
| Step 8 | 完成 | 中文約 4790 字；9 張 SVG＋VGA 截圖（rsvg-convert 看過，沒在瀏覽器看）；輸出已用真工具鏈重跑（2026-12-20） |
| Step 9 | 完成 | 中文約 4270 字；8 張 SVG（rsvg-convert 看過）；產生器 tools/svg_step09.py；輸出已用真工具鏈重跑（2026-12-20） |
| Step 10 | 完成 | 中文約 5900 字；10 張 SVG＋VGA 截圖（rsvg-convert 看過）；產生器 tools/svg_step10.py；輸出已用真工具鏈重跑（2026-12-20） |
| Step 11 | 完成 | 中文約 5050 字；7 張 SVG＋VGA 截圖（rsvg-convert 看過）；產生器 tools/svg_step11.py；輸出已用真工具鏈重跑（2026-12-20） |
| Step 12 | 完成 | 中文約 3950 字；7 張 SVG＋VGA 截圖（rsvg-convert 看過）；ROADMAP 階段一到四全部完成；輸出已用真工具鏈重跑（2026-12-20） |
| Step 13 | 完成 | 中文約 4430 字；9 張 SVG（產生器 tools/svg_step13.py，rsvg-convert 看過）；替身工具鏈寫成（TOOLS_SHIM），還沒用真工具鏈重跑 |
| Step 14 | 完成 | 中文約 3530 字；9 張 SVG（產生器 tools/svg_step14.py，rsvg-convert 看過）；TOOLS_SHIM |
| Step 15 | 完成 | 中文約 3640 字；8 張 SVG（產生器 tools/svg_step15.py，rsvg-convert 看過，深色底）；TOOLS_SHIM |
| Step 16 | 完成 | 中文約 3520 字；9 張 SVG（產生器 tools/svg_step16.py，rsvg-convert 看過，深色底）；TOOLS_SHIM |
| Step 17 | 完成 | 中文約 3340 字；9 張 SVG（產生器 tools/svg_step17.py，rsvg-convert 看過，深色底）；TOOLS_SHIM；階段五完成 |
| Step 18 | 完成 | 中文約 4860 字；10 張 SVG（產生器 tools/svg_step18.py，cairosvg 轉 PNG 看過）；TOOLS_SHIM |
| Step 19 | 完成 | 中文約 3950 字；9 張 SVG（產生器 tools/svg_step19.py，cairosvg 轉 PNG 看過）；TOOLS_SHIM |
| Step 20 | 完成 | 中文約 4070 字；8 張 SVG（產生器 tools/svg_step20.py，cairosvg 轉 PNG 看過）；TOOLS_SHIM |
| Step 21 | 完成 | 中文約 3770 字；8 張 SVG（產生器 tools/svg_step21.py，cairosvg 轉 PNG 看過）；TOOLS_SHIM |
| Step 22 | 完成 | 中文約 3050 字；8 張 SVG（產生器 tools/svg_step22.py，cairosvg 轉 PNG 看過）；TOOLS_SHIM |
| Step 23 | 完成 | 中文約 3280 字；8 張 SVG（產生器 tools/svg_step23.py，cairosvg 轉 PNG 看過）；TOOLS_SHIM |
| Step 24 | 完成 | 中文約 3540 字；11 張 SVG（產生器 tools/svg_step24.py，librsvg 轉 PNG 看過，沒在瀏覽器看）；TOOLS_SHIM |
| Step 25 | 完成 | 中文約 3190 字；13 張 SVG（產生器 tools/svg_step25.py，librsvg 轉 PNG 看過，沒在瀏覽器看）；TOOLS_SHIM |
| Step 26 | 完成 | 中文約 3020 字；11 張 SVG（產生器 tools/svg_step26.py，librsvg 轉 PNG 看過，沒在瀏覽器看）；TOOLS_SHIM |
| Step 27 | 完成 | 中文約 3000 字；10 張 SVG（產生器 tools/svg_step27.py，librsvg 轉 PNG 看過，沒在瀏覽器看）；TOOLS_SHIM |
| Step 28 | 完成 | 中文約 3000 字；10 張 SVG（產生器 tools/svg_step28.py，librsvg 轉 PNG 看過，沒在瀏覽器看）；TOOLS_SHIM；階段七完成 |
| Step 29 | 完成 | 中文約 3110 字；13 張 SVG（產生器 tools/svg_step29.py，librsvg 轉 PNG 看過，沒在瀏覽器看）；TOOLS_SHIM |
| Step 30 | 完成 | 中文約 3430 字；14 張 SVG（產生器 tools/svg_step30.py，librsvg 轉 PNG 看過，沒在瀏覽器看）；TOOLS_SHIM |
| Step 31 | 完成 | 中文約 3900 字；15 張 SVG（產生器 tools/svg_step31.py，librsvg 轉 PNG 看過，沒在瀏覽器看）；TOOLS_SHIM |
| Step 32 | 完成 | 中文約 3060 字；15 張 SVG（產生器 tools/svg_step32.py，librsvg 轉 PNG 看過，沒在瀏覽器看）；TOOLS_SHIM |
| Step 33 | 完成 | 中文約 3115 字；12 張 SVG（產生器 tools/svg_step33.py，librsvg 轉 PNG 看過，沒在瀏覽器看）；TOOLS_SHIM；階段八完成 |
| Step 34 | 完成 | 中文約 3280 字；13 張 SVG（產生器 tools/svg_step34.py，librsvg 轉 PNG 看過，沒在瀏覽器看）；TOOLS_SHIM |
| Step 35 | 完成 | 中文約 3110 字；11 張 SVG（產生器 tools/svg_step35.py，librsvg 轉 PNG 看過，沒在瀏覽器看）；TOOLS_SHIM |
| Step 36 | 完成 | 中文約 3770 字；11 張 SVG（產生器 tools/svg_step36.py，librsvg 轉 PNG 看過，沒在瀏覽器看）；TOOLS_SHIM；階段九完成 |
| Step 37 | 完成 | 中文約 3000 字；10 張 SVG（產生器 tools/svg_step37.py，librsvg 轉 PNG 看過，沒在瀏覽器看）；TOOLS_SHIM |
| Step 38 | 完成 | 中文約 3500 字；10 張 SVG（產生器 tools/svg_step38.py，librsvg 轉 PNG 看過，沒在瀏覽器看）；TOOLS_SHIM |
| Step 39 | 完成 | 中文約 3400 字；10 張 SVG（產生器 tools/svg_step39.py，librsvg 轉 PNG 看過，沒在瀏覽器看）；TOOLS_SHIM |
| Step 40 | 完成 | 中文約 3270 字；8 張 SVG（產生器 tools/svg_step40.py，librsvg 轉 PNG 看過，沒在瀏覽器看）；TOOLS_SHIM |
| Step 41 | 完成 | 中文約 3060 字；8 張 SVG（產生器 tools/svg_step41.py，librsvg 轉 PNG 看過，沒在瀏覽器看）；TOOLS_SHIM |
| Step 42 | 完成 | 中文約 3680 字；9 張 SVG（產生器 tools/svg_step42.py，librsvg 轉 PNG 看過，沒在瀏覽器看）；TOOLS_SHIM |
| Step 43 | 完成 | 中文約 4300 字；9 張 SVG（產生器 tools/svg_step43.py，librsvg 轉 PNG 看過，沒在瀏覽器看）；TOOLS_SHIM |
| Step 44 | 完成 | 中文約 3700 字；10 張 SVG（產生器 tools/svg_step44.py，librsvg 轉 PNG 看過，沒在瀏覽器看）；TOOLS_SHIM |
| Step 45 | 完成 | 中文約 3600 字；8 張 SVG（產生器 tools/svg_step45.py，librsvg 轉 PNG 看過，沒在瀏覽器看）；TOOLS_SHIM |
| Step 46 | 完成 | 中文約 3400 字；8 張 SVG（產生器 tools/svg_step46.py，librsvg 轉 PNG 看過，沒在瀏覽器看）；TOOLS_SHIM |
| Step 47 | 完成 | 中文約 3000 字；4 張 SVG（產生器 tools/svg_step47.py，librsvg 轉 PNG 看過，沒在瀏覽器看）；TOOLS_SHIM |
| Step 48 | 完成 | 中文約 3400 字；4 張 SVG（產生器 tools/svg_step48.py，librsvg 轉 PNG 看過，沒在瀏覽器看）；TOOLS_SHIM |
| Step 49 | 完成 | 中文約 3700 字；4 張 SVG（產生器 tools/svg_step49.py，librsvg 轉 PNG 看過，沒在瀏覽器看）；TOOLS_SHIM |
| Step 50 | 完成 | 中文約 3300 字；3 張 SVG（產生器 tools/svg_step50.py，librsvg 轉 PNG 看過，沒在瀏覽器看）；TOOLS_SHIM |
| Step 51 | 完成 | 中文約 3000 字；3 張 SVG（產生器 tools/svg_step51.py，librsvg 轉 PNG 看過，沒在瀏覽器看）；TOOLS_SHIM |
| Step 52 | 完成 | 中文約 3000 字；3 張 SVG（產生器 tools/svg_step52.py，librsvg 轉 PNG 看過，沒在瀏覽器看）、1 張 screendump；TOOLS_SHIM |
| Step 53 | 完成 | 中文約 3100 字；3 張 SVG（產生器 tools/svg_step53.py，librsvg 轉 PNG 看過，沒在瀏覽器看）、1 張 screendump；TOOLS_SHIM |
| Step 54 | 完成 | 中文約 3000 字；3 張 SVG（產生器 tools/svg_step54.py，librsvg 轉 PNG 看過，沒在瀏覽器看）、1 張 screendump；TOOLS_SHIM |
| Step 55 | 完成 | 中文約 3000 字；3 張 SVG（產生器 tools/svg_step55.py，librsvg 轉 PNG 看過，沒在瀏覽器看）、1 張 screendump；TOOLS_SHIM |
| Step 56 | 完成 | 中文約 3000 字；3 張 SVG（產生器 tools/svg_step56.py，librsvg 轉 PNG 看過，沒在瀏覽器看）、1 張 screendump；TOOLS_SHIM |
| Step 57 | 完成 | 中文約 4300 字；4 張 SVG（產生器 tools/svg_step57.py，librsvg 轉 PNG 看過，沒在瀏覽器看）、1 張 screendump；TOOLS_SHIM |
| Step 58 | 完成 | 中文約 4450 字；4 張 SVG（產生器 tools/svg_step58.py，librsvg 轉 PNG 看過，沒在瀏覽器看）；TOOLS_SHIM |
| Step 59 | 完成 | 中文約 3400 字；4 張 SVG（產生器 tools/svg_step59.py，librsvg 轉 PNG 看過，沒在瀏覽器看）；TOOLS_SHIM。規劃到這裡為止，沒有下一章 |

## 新章 checklist（Step 8 起）

1. `docs/_build/book.py` 的 CHAPTERS 加一筆（rev 先填 PR 分支的 commit，合併後改成合併 commit 並重跑 run.py）。
2. `docs/_build/runs/stepNN/*.sh` 寫實跑指令，`run.py stepNN`；原稿 `docs/_build/src/stepNN.body.html`。
3. `book.py` 的 `PLANNED` 刪掉這一章那一筆（最後一章的「後章」與目錄頁的「還沒寫」都從這張表產生）。
   在沒有 Step 0 cross-compiler 的環境寫的章，`CHAPTERS` 那一筆加 `tools=TOOLS_SHIM`（頁尾的工具鏈說明）。
4. `check.py`、`check_book.py docs`、`test_check.py` 全過；`tools/shot.py --figs` 看圖。

## 工具用法

```bash
python3 docs/_build/run.py step01            # 實跑這一章 runs/step01/*.sh，存 .txt/.raw/.json
python3 docs/_build/run.py step01/boot       # 只跑一支
python3 docs/_build/build.py                 # 產生 docs/*.html
python3 docs/_build/check.py step01          # 逐章查驗（節錄 vs git show、輸出 vs 存檔、結構、字數、claims.py 的錯誤說法）
python3 docs/_build/check_book.py docs       # 全書：死鏈、導覽鏈、SVG 契約（還沒寫的章會報死鏈）
python3 docs/_build/tools/shot.py docs/pa.html <scratch>/shots 30000   # 截圖切片，看 SVG
```

- `claims.py`：查證後推翻的說法。改掉一句錯的，就把舊句子加進去（先加、看 check.py 變紅，再改稿到綠）。
- run.py 每次在 `$TMPDIR/myvibeos-book/` 開新 worktree、跑完移除；`# rev: WT` 的在 repo 根目錄跑（只給 docs/examples/）。
- QEMU 一律 `timeout N qemu-system-x86_64 ... -nographic > 檔案 2>&1; cat 檔案` 的形式（ROADMAP 的「Headless 驗證」），stdin 是 /dev/null。
- 跑 QEMU 的實驗**不會留下背景程序**（timeout 結束）。若改用 `-daemonize` 或 monitor socket，記得 kill。

## 前面各章對後面各章的承諾

| 出處 | 承諾 | 兌現 |
|---|---|---|
| 預備 A A.1 | Step 3 切到 32-bit 後 stage2.S 改 `.code32` | |
| 預備 A A.4 ④ | Step 3 處理 A20 | |
| 預備 A A.4 說明框 | Step 3 講 selector / GDT | |
| 預備 A A.3 | Step 3 講把 [PM] 寫進 VGA 的那段迴圈 | |
| 預備 A A.5 ④ | Step 1 講 0xAA55 簽名 | |
| 預備 A A.5 旗標表 | Step 2：int 0x13 失敗 CF=1；Step 4：清 .bss 前 cld；Step 6：stub 呼叫 C 前 cld | |
| 預備 A A.6 | Step 4 講 `.section .text.boot`；Step 6 講 .macro/.irp 產生 stub | |
| 預備 A A.7 | Step 4 cdecl 參數在堆疊；Step 6 中斷時 CPU 推 EFLAGS/CS/EIP | |
| 預備 A A.8 表 | Step 5 的 io.h inline asm；Step 7 isr_stubs.S `#include "pic.h"` | |
| Step 0 0.2 說明框 | Step 4 Makefile 換成 i686-elf-* | |
| Step 0 0.2 | Step 5 的 types.h 開頭註解寫了不用 stdint.h 的理由 | |
| Step 0 libgcc warn 框 | （之後的 step 用到 64-bit 除法時要補 -lgcc；本書範圍內不會兌現，收進總結章） | |
| Step 1 1.1 | Step 3 切 PM 時 serial 少字的現象再出現一次 | |
| Step 1 reset 輸出 ① | Step 3 用到「QEMU 一開機 A20=1」 | |
| Step 1 reset 輸出 ③ | Step 3 把 CR0.PE 設成 1 | |
| Step 1 why 表 | Step 2 用 DL 讀磁碟 | Step 2 ✓ |
| Step 1 1.1 | Step 3 切 PM 時 serial 少字 | Step 3 ✓ |
| Step 2 image | Step 4 Makefile 改成 STAGE2_SECTORS 補零並報錯 | |
| Step 2 run | Step 4 起 Stage 2 與 C kernel 連成一塊，KERNEL_SECTORS 名副其實 | |
| Step 3 why | ROADMAP Step 9 的 E820 要在切 PM 前呼叫（本書範圍外，Step 9 時兌現） | |
| Step 3 farjump | Step 6 建 IDT 之前 sti 一樣 triple fault | Step 6 why ✓（改為引用） |
| Step 6 handler | **Step 7 驗證：stub 用 ret 代替 iret → IF 停在 0，之後收不到中斷** | |
| Step 6 make | Step 7 isr_stubs.S #include "pic.h" | |
| Step 3 pmentry | Step 5 完整介紹 VGA、正式初始化 16550 UART | |
| Step 3 next | Step 4：設堆疊、清 .bss、cdecl call kernel_main、Makefile 改 i686-elf-gcc | |
| 預備 A 小結 | Step 0 用 readelf 比較 cross gcc 與系統 gcc 的產物 | |

## 「本書沒有驗證的事」（收進總結章）

（尚無）

## 踩過的坑

- QEMU monitor（-monitor stdio）的輸出有一大串行編輯控制碼；位址行是 16 位數（`0000000000000020:`），grep 用 `': 0x'`。
- ESC c（重置）是兩字元的 ESC 序列，正規化的 regex 要涵蓋 `ESC [@-~]`；改了規則用 `run.py --renorm`。

- GAS `-al` 清單會截斷過長的行，截在 UTF-8 中間 → 範例第一行註解的中文被切成亂碼。輸出塊用 `lines=` 避開那一行。
- `objdump -d` 反組譯 .code16 程式要 `-m i8086`。
- Chrome headless 截長頁要給夠高的 `--window-size`（pa 約 18000px），shot.py 會提醒。`--figs` 只截圖。
- run.py 的 `# after:` 讓一支指令接在另一支之後（同一個 worktree）。
- QEMU VGA 截圖：`python3 docs/_build/tools/vgashot.py <rev> <秒> docs/_build/figs/x.png [映像] [按鍵檔]`，章裡用 `@@DATA:figs/x.png@@`。
  按鍵檔格式同 tests/boot.keys（Step 8 起）。
- 座標多的圖用 `docs/_build/tools/svg_step08.py` 這類產生器印出來，再貼進原稿；改版面改產生器重跑。
- 驗收：`scripts/qemu-check.sh -t 秒 -k tests/boot.keys tests/boot.expect`（Step 8 起每章的「先跑一次」都用它）。
- 看圖：rsvg-convert 不認 CSS 變數，要先把 template 的 `:root` 變數代進去再轉 PNG（Step 13 起這樣看）。
- 替身工具鏈沒有 i686-elf-nm／objdump：本機在替身目錄另放兩個轉呼叫系統 nm、objdump 的小腳本（不進 repo）。
