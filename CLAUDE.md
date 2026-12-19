# CLAUDE.md — 在這個 repo 工作的規則

## 鐵則:先寫測試,再寫實作(TDD)

**動手寫任何程式碼之前,先寫一個「現在一定會失敗」的驗證。**

順序不能顛倒:

1. **先寫驗證** —— 描述「這一步做完之後,什麼東西應該成立」。
2. **確認它是紅的** —— 跑一次,必須失敗。**沒證明會失敗的測試等於沒有測試**
   (它可能永遠是綠的,而你不會知道)。
3. **再寫實作** —— 寫到剛好讓它變綠為止。
4. **確認它是綠的** —— 再跑一次。

第 2 步最常被跳過,但它是整條規則唯一的保險:一個從未紅過的檢查,
證明不了任何事。修 bug 時同理 —— **先把 bug 用測試重現出來(紅),再修**。

## 這個 repo 的「測試」長什麼樣

裸機 kernel 沒有現成的 test runner。目前的驗證形式以
**[ROADMAP.md](ROADMAP.md) 的「PR 完成定義(Definition of Done)」為準**,
其中兩項就是這一步的紅綠燈:

- `make` 能成功 build,無 error
- QEMU 開機並印出**預期輸出**

所以「先寫測試」在這裡的具體意思是:**動手前先寫下這一步預期的那行輸出**,
確認現在跑不出來,實作完再確認跑得出來。QEMU 的正確跑法(timeout + 重導到檔案,
不要 pipe 到 `head`)見 ROADMAP.md 的「Headless 驗證的正確姿勢」。

具體檔案:**`tests/boot.expect`**(這一步開機後序列埠上必須依序出現的文字)與
**`tests/boot.keys`**(要模擬按鍵時,送進 QEMU monitor 的指令),由
`scripts/qemu-check.sh` 比對;CI(`.github/workflows/boot.yml`)每個 PR 都跑。
每個 step 先改這兩個檔、跑一次確認紅,再寫實作到綠。

建置期的斷言也算數(例如 Makefile 檢查 `boot.bin` 必須剛好 512 bytes、
stage2 不得超過 `STAGE2_SECTORS` 個磁區)——那些是會在 build 時就擋下來的紅燈。

## 文件

教材 `docs/*.html` 由 `docs/_build/` 產生,**不手改**;要改就改原稿 `docs/_build/src/*.body.html` 再重建。
每章釘在該 step 的 commit:節錄用 `git show <commit>:路徑` 取行,輸出在那個 commit 的乾淨 worktree 實跑。

- `python3 docs/_build/run.py <章>`:實跑 `docs/_build/runs/<章>/*.sh`,輸出存檔(章裡的輸出塊只從存檔取)
- `python3 docs/_build/build.py`:產生頁面
- `python3 docs/_build/check.py`:逐章查驗(節錄逐行比對 commit、輸出比對存檔、指令比對指令檔、章首與收尾結構、字數)
- `python3 docs/_build/check_book.py docs`:全書驗收(死鏈、前後章導覽、SVG 契約)

改文件之前同樣適用上面的鐵則:**先讓檢查抓到問題(紅),修完再確認 PASS(綠)**。
新增檢查規則時,務必用一個已知的真陽性做負向測試 —— 把舊問題注回去確認會紅、
還原確認會綠。
檢查器本身的回歸測試在 `python3 docs/_build/test_check.py`:改規則前先在那裡加一個
現在會失敗的案例(紅),改完確認全過(綠)。

新的 step 照 `incremental-html-textbook` 寫一章 `docs/stepNN.html`(原稿＋實跑指令檔),
在 `docs/_build/book.py` 的章節清單加一筆;寫作進度、承諾表與工具用法在 `docs/HANDOFF.md`,
查證過的數字在 `docs/FACTS.md`。舊版教材留在 `docs-old/`,不再維護。

## 其他

PR 流程、每個 step 的範圍與順序,一律以 [ROADMAP.md](ROADMAP.md) 為準
(**每個 step = 一個 PR**,不直接 commit 到 `main`)。
