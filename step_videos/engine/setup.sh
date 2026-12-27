#!/usr/bin/env bash
# setup.sh：在影片工作目錄建 venv、檢查工具與字型。用法：bash engine/setup.sh（在工作目錄執行）
set -u
W="$(cd "$(dirname "$0")/.." && pwd)"; bad=0
if [ "${OS:-}" = Windows_NT ]; then  # Git Bash：Python 3.13（faster-whisper 的相依套件要有這一版的 wheel）
    PY="$W/venv/Scripts/python.exe"
    [ -x "$PY" ] || py -3.13 -m venv "$W/venv" || { echo "建不出 venv：要有 Python 3.13（py -3.13）"; exit 2; }
else
    PY="$W/venv/bin/python"
    [ -x "$PY" ] || python3 -m venv --system-site-packages "$W/venv" || exit 2
fi
"$PY" -m pip install -q edge-tts faster-whisper pypinyin playwright numpy || exit 2
for c in ffmpeg ffprobe node; do command -v "$c" >/dev/null || { echo "缺 $c"; bad=1; }; done
if [ "${OS:-}" = Windows_NT ]; then
    L="$(cygpath "$LOCALAPPDATA")"
    ls "/c/Program Files"*/Google/Chrome/Application/chrome.exe "$L/Google/Chrome/Application/chrome.exe" "$L"/ms-playwright/chromium-* 2>/dev/null | grep -q . || { echo "沒有 Chrome：執行 $PY -m playwright install chromium"; bad=1; }
    for f in NotoSansTC-VF.ttf CascadiaMono.ttf; do [ -e "/c/Windows/Fonts/$f" ] || { echo "缺字型 $f"; bad=1; }; done
    [ $bad = 0 ] && echo "準備好了：export PYTHONUTF8=1; PY=$PY"
else
    command -v google-chrome >/dev/null || ls ~/.cache/ms-playwright/chromium-* >/dev/null 2>&1 || { echo "沒有 Chrome：執行 $PY -m playwright install chromium"; bad=1; }
    fc-list :lang=zh-tw family | grep -q "Noto Sans CJK TC" || { echo "缺字型 Noto Sans CJK TC（fonts-noto-cjk）"; bad=1; }
    fc-list : family | tr ',' '\n' | grep -qx "Noto Sans Mono" || { echo "缺字型 Noto Sans Mono"; bad=1; }
    [ $bad = 0 ] && echo "準備好了：PY=$PY"
fi
exit $bad
