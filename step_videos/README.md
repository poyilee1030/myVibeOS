# 教學影片的原始檔

`docs/` 每一章一支有旁白與字幕的影片。這裡只放原始檔，影片（`*.mp4`）和 `build/` 不入庫。

- 每章手寫三個檔：`narr.py`（旁白＝時間軸）、`body.js`（動畫）、`spec.js`（程式碼、表格、測驗等版型）。`prelude.js` 是共用的畫圖工具。
- 第一次：`bash engine/setup.sh`。之後在 `engine/` 裡：
  - `bash new.sh step05`：開一章（章的純文字在 `step05/build/doc.txt`）
  - `bash prep.sh step05`：合成旁白、來源逐行比對、版面檢查、語音複查、定格圖
  - `bash go.sh step05`：渲染並驗成品，輸出 `step05/step05_complete.mp4`
- 剛 clone 下來要重做已有的一章：跑完 `setup.sh` 直接 `bash go.sh step05`，`build/` 和 `figs.js` 會自己產生。
- 改 `engine/` 的腳本之前先跑 `bash engine/test_pipeline.sh`（幾秒），並先加一個會失敗的案例。
- 旁白用 edge-tts 合成，文字會送到微軟。
- `errata.md`：做影片時發現的教材錯誤，以及處理結果。
