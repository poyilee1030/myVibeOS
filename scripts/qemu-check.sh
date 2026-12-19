#!/usr/bin/env bash
# =============================================================================
# qemu-check.sh — 無頭開機 build/os.img，（可選）用 QEMU monitor 打字，比對序列埠輸出
# =============================================================================
#
# 用法：scripts/qemu-check.sh [-t 秒] [-k 指令檔] [-l 紀錄檔] <期望檔>
#
#   期望檔（tests/*.expect）：每行一段「必須出現在序列埠輸出裡」的文字，
#     依序比對（第 2 行要出現在第 1 行之後）；空行與 # 開頭的行略過。
#     比對是逐字子字串（grep -F 的意思），不是 regex。
#   指令檔（tests/*.keys，可省）：開機後依序送進 QEMU monitor 的指令，一行一個。
#     最常用的是 `sendkey shift-h` 這種模擬按鍵；`sleep 秒數` 這一行由本腳本自己執行
#     （讓 kernel 有時間開完機、處理完按鍵）。空行與 # 開頭的行略過。
#   -t 秒：整個 QEMU 最多跑多久（預設 10）。時間到 QEMU 會被結束，然後照樣比對輸出。
#   -l 檔：序列埠輸出存到哪裡（預設 build/serial.log）。
#
# 為什麼這樣接：
#   -display none            不開視窗（CI 沒有螢幕）
#   -serial file:LOG         kernel 鏡像到 COM1 的每個字都寫進檔案（VGA 在無頭模式看不到）
#   -monitor stdio           QEMU monitor 接在標準輸入：本腳本把指令「慢慢地」餵進去
#                            （ROADMAP「Headless 驗證」：不要 pipe 到 head，輸出寫檔再讀）
#
# 結束碼：0 = 期望全部出現；1 = 有一行沒出現（印出缺哪一行與完整輸出）；2 = 參數或環境錯誤。
# 腳本自我終結：QEMU 放在自己的 process group（setsid），結束前一定收掉整組並確認沒有殘留。
# =============================================================================
set -uo pipefail

TIMEOUT=10
KEYS=""
LOG="build/serial.log"
while getopts "t:k:l:" opt; do
  case "$opt" in
    t) TIMEOUT="$OPTARG" ;;
    k) KEYS="$OPTARG" ;;
    l) LOG="$OPTARG" ;;
    *) echo "用法：$0 [-t 秒] [-k 指令檔] [-l 紀錄檔] <期望檔>" >&2; exit 2 ;;
  esac
done
shift $((OPTIND - 1))
EXPECT="${1:-}"
IMG="build/os.img"

[ -n "$EXPECT" ] && [ -f "$EXPECT" ] || { echo "ERROR: 找不到期望檔 '$EXPECT'" >&2; exit 2; }
[ -f "$IMG" ] || { echo "ERROR: 找不到 $IMG，先跑 make" >&2; exit 2; }
[ -z "$KEYS" ] || [ -f "$KEYS" ] || { echo "ERROR: 找不到指令檔 '$KEYS'" >&2; exit 2; }
command -v qemu-system-x86_64 >/dev/null || { echo "ERROR: 找不到 qemu-system-x86_64" >&2; exit 2; }

mkdir -p "$(dirname "$LOG")"
: > "$LOG"

# feed：產生送進 monitor 的指令流。先等 1 秒讓 QEMU 起來，之後照指令檔走；
# 指令檔跑完（或沒有指令檔）就一直等，直到 timeout 把 QEMU 結束。
feed() {
  sleep 1
  if [ -n "$KEYS" ]; then
    while IFS= read -r line || [ -n "$line" ]; do
      case "$line" in
        ''|'#'*) continue ;;
        sleep\ *) sleep "${line#sleep }" ;;
        *) printf '%s\n' "$line"; sleep 0.1 ;;   # 每個按鍵之間停 0.1 秒，像人在打字
      esac
    done < "$KEYS"
  fi
  sleep "$TIMEOUT"
}

# setsid：QEMU 與 feed 同在一個新的 process group，結束時整組一起收掉
feed | setsid timeout "$TIMEOUT" qemu-system-x86_64 -drive format=raw,file="$IMG" \
    -display none -serial file:"$LOG" -monitor stdio > "${LOG%.log}.monitor.log" 2>&1 &
QPID=$!
wait "$QPID" 2>/dev/null
pkill -f "file:$LOG" 2>/dev/null || true       # 保險：照序列埠檔名找 QEMU，萬一還在就收掉
sleep 0.2
if pgrep -f "file:$LOG" >/dev/null; then
  echo "ERROR: QEMU 沒有結束乾淨" >&2; exit 2
fi

# 依序比對：每一行期望文字都要在上一行找到的位置之後出現
python3 - "$EXPECT" "$LOG" <<'PY'
import sys
expect = [l.rstrip("\n") for l in open(sys.argv[1], encoding="utf-8")]
expect = [l for l in expect if l.strip() and not l.startswith("#")]
log = open(sys.argv[2], encoding="utf-8", errors="replace").read().replace("\r\n", "\n")
pos = 0
for i, line in enumerate(expect, 1):
    k = log.find(line, pos)
    if k < 0:
        print(f"FAIL: 期望第 {i} 行沒有出現（或順序不對）：{line!r}")
        print("----- 序列埠輸出 -----")
        print(log, end="" if log.endswith("\n") else "\n")
        print("----------------------")
        sys.exit(1)
    pos = k + len(line)
print(f"PASS: {len(expect)} 行期望全部依序出現（{sys.argv[1]}）")
PY
