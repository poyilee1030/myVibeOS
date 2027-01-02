#!/usr/bin/env bash
# =============================================================================
# qemu-check.sh — 無頭開機 build/os.img 的複本（build/disk.img），（可選）用 QEMU monitor 打字，比對序列埠輸出
# =============================================================================
#
# 用法：scripts/qemu-check.sh [-t 秒] [-k 指令檔] [-l 紀錄檔] [-r] [-d 選項] [-n 網卡] [-p 封包檔] [-m MB] [-c CPU] [-M 機型] [-f 主機port:客機port] [-g 顯示卡] [-i 映像] <期望檔>
#
#   期望檔（tests/*.expect）：每行一段「必須出現在序列埠輸出裡」的文字，
#     依序比對（第 2 行要出現在第 1 行之後）；空行與 # 開頭的行是註解，略過
#     （所以期望的文字本身不能以 # 開頭）。
#     比對是逐字子字串（grep -F 的意思），不是 regex。
#   指令檔（tests/*.keys，可省）：開機後依序送進 QEMU monitor 的指令，一行一個。
#     最常用的是 `sendkey shift-h` 這種模擬按鍵；`sleep 秒數` 這一行由本腳本自己執行
#     （讓 kernel 有時間開完機、處理完按鍵）。空行與 # 開頭的行略過。
#     `waitfor 文字` 也由本腳本執行：等到序列埠輸出出現那段文字（從上一個 waitfor 找到的地方往後找）。
#     `type 文字` 也是：一個字元送一個 sendkey（美式鍵盤上打得出來的都可以，要 shift 的自己會按）；打完按 Enter 另外寫。
#     `enter 文字`：打完再按 Enter（Step 47：網址很長，一個字寫一行太難看）。
#     比 sleep 準：機器快就不用白等，機器慢也不會太早打字。最後一行寫 `quit` 就提早結束 QEMU。
#   兩份檔案裡的 {shell} 是 init 啟動的 shell 的 pid，{shell+7} 是再往後第 7 個（Step 42）：從這一次的序列埠輸出讀，
#     因為開機測試用掉幾個 pid，和有幾顆 CPU、跑得快不快有關。
#   -t 秒：整個 QEMU 最多跑多久（預設 10）。時間到 QEMU 會被結束，然後照樣比對輸出。
#   -l 檔：序列埠輸出存到哪裡（預設 build/serial.log）。
#   -r：不重新複製，接著開上一次的 build/disk.img（Step 23：測重開機之後寫進去的檔案還在）。
#   -d 選項：加在 QEMU 的 -drive 後面，例如 throttling.iops-write=2（一秒只准寫 2 次，模擬很慢的硬碟）。
#   -n 網卡：user（預設）= 一張 e1000 接 QEMU 內建的 user 網路；none = 沒有網卡（Step 29）；
#     wire = 網卡和 user 網路中間插一條會掉封包的線，要在 scripts/bad-wire.py 底下跑（Step 46）；
#     crowded = 網卡插在 00:1e，前面有 32 個別的功能，00:1f 也有東西（階段八補審：掃描的表不能太小）。
#   -m MB：記憶體多大（預設 QEMU 自己的 128 MB；Step 35）。
#   -c CPU：QEMU 的 -smp，例如 2（預設 1 顆；Step 40）。-M 機型：例如 pc,acpi=off（沒有 ACPI 的表）。
#   -i 映像：不是從 build/os.img 複製，是從這一份（Step 58：硬碟上多放了編譯器的測試）。
#   -g 顯示卡：QEMU 的 -vga，例如 none = 沒有顯示卡（Step 52）。
#   -f 10088:80：主機連 127.0.0.1:10088 就是連客機的 port 80（QEMU 的 hostfwd；Step 44）。
#   -p 檔：把網路線上的每個封包存成 pcap（Step 30：QEMU 的 filter-dump），給 scripts/pcap-check.py 或 Wireshark 看。
#
# 為什麼這樣接：
#   -display none            不開視窗（CI 沒有螢幕）
#   -serial file:LOG         kernel 鏡像到 COM1 的每個字都寫進檔案（VGA 在無頭模式看不到）
#   -netdev user -device e1000   網卡明講，不靠機型的預設值（和 Makefile 的 NET 一樣）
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
REUSE=0
DRIVE=""
NIC="user"
PCAP=""
MEM=()
SMP=()
FWD=""
VGA=()
SRC="build/os.img"
while getopts "t:k:l:rd:n:p:m:c:M:f:g:i:" opt; do
  case "$opt" in
    t) TIMEOUT="$OPTARG" ;;
    k) KEYS="$OPTARG" ;;
    l) LOG="$OPTARG" ;;
    r) REUSE=1 ;;
    d) DRIVE=",$OPTARG" ;;
    n) NIC="$OPTARG" ;;
    p) PCAP="$OPTARG" ;;
    m) MEM=(-m "$OPTARG") ;;
    c) SMP+=(-smp "$OPTARG") ;;
    M) SMP+=(-M "$OPTARG") ;;
    g) VGA=(-vga "$OPTARG") ;;
    i) SRC="$OPTARG" ;;
    f) FWD=",hostfwd=tcp:127.0.0.1:${OPTARG%%:*}-:${OPTARG##*:}" ;;
    *) echo "用法：$0 [-t 秒] [-k 指令檔] [-l 紀錄檔] [-r] [-d 選項] [-n user|none|wire|crowded] [-p 封包檔] [-m MB] [-c CPU] [-M 機型] [-f 主機port:客機port] [-g 顯示卡] [-i 映像] <期望檔>" >&2; exit 2 ;;
  esac
done
case "$NIC" in
  user) NET=(-netdev "user,id=net0$FWD" -device e1000,netdev=net0) ;;
  none) NET=(-nic none) ;;
  wire)                                # 封包從 socket 出去變成 UDP，bad-wire.py 轉給另一個 socket，再經過 hub 到 user 網路
    read -r near guest far net <<< "${BAD_WIRE:?要在 scripts/bad-wire.py 底下跑}"
    NET=(-netdev "socket,id=net0,udp=127.0.0.1:$near,localaddr=127.0.0.1:$guest" -device e1000,netdev=net0
         -netdev "socket,id=far0,udp=127.0.0.1:$far,localaddr=127.0.0.1:$net" -netdev "user,id=user0$FWD"
         -netdev hubport,id=hub0,hubid=0,netdev=far0 -netdev hubport,id=hub1,hubid=0,netdev=user0) ;;
  crowded)
    NET=(-netdev user,id=net0 -device e1000,netdev=net0,addr=0x1e -device pci-testdev,addr=0x1f)
    for slot in 4 5 6 7; do
      for func in 0 1 2 3 4 5 6 7; do NET+=(-device "pci-testdev,addr=$slot.$func,multifunction=on"); done
    done ;;
  *) echo "ERROR: -n 只能是 user、none、wire 或 crowded" >&2; exit 2 ;;
esac
if [ -n "$PCAP" ]; then
  [ "$NIC" != none ] || { echo "ERROR: 沒有網卡（-n none）就沒有封包可以存（-p）" >&2; exit 2; }
  NET+=(-object "filter-dump,id=dump0,netdev=net0,file=$PCAP")
fi
shift $((OPTIND - 1))
EXPECT="${1:-}"
# Step 23：kernel 會寫硬碟。每次測試都從 make 做出來的 os.img 複製一份 disk.img 來開，
# 上一次寫進去的檔案不會影響這一次；-r 則接著開同一份 disk.img（測重開機之後檔案還在）
IMG="build/disk.img"

[ -n "$EXPECT" ] && [ -f "$EXPECT" ] || { echo "ERROR: 找不到期望檔 '$EXPECT'" >&2; exit 2; }
[ -f "$SRC" ] || { echo "ERROR: 找不到 $SRC，先跑 make" >&2; exit 2; }
if [ "$REUSE" = 1 ]; then
  [ -f "$IMG" ] || { echo "ERROR: -r 要接著開 $IMG，可是它不存在" >&2; exit 2; }
else
  cp "$SRC" "$IMG"
fi
[ -z "$KEYS" ] || [ -f "$KEYS" ] || { echo "ERROR: 找不到指令檔 '$KEYS'" >&2; exit 2; }
command -v qemu-system-x86_64 >/dev/null || { echo "ERROR: 找不到 qemu-system-x86_64" >&2; exit 2; }

mkdir -p "$(dirname "$LOG")"
: > "$LOG"

# feed：產生送進 monitor 的指令流。先等 1 秒讓 QEMU 起來，之後照指令檔走；
# 指令檔跑完（或沒有指令檔）就一直等，直到 timeout 把 QEMU 結束。
# waitfor：序列埠紀錄從第 FROM 個 byte 起出現 $1 才返回；QEMU 結束了就不等了（$FIFO.done）
FROM=0
waitfor() {
  local at
  while [ ! -e "$FIFO.done" ]; do
    at="$(tail -c +$((FROM + 1)) "$LOG" | LC_ALL=C grep -a -b -o -F -m1 -- "$1" | head -n 1 | cut -d: -f1)"
    if [ -n "$at" ]; then
      FROM=$((FROM + at + $(printf '%s' "$1" | wc -c)))
      return
    fi
    sleep 0.1
  done
}

# 一個字元一個 sendkey。QEMU 的鍵盤有緩衝，shell 也讀得夠快：停 0.05 秒就好
typing() {
  local i c
  for ((i = 0; i < ${#1}; i++)); do
    c="${1:i:1}"
    case "$c" in
      ' ') c=spc ;; .) c=dot ;; /) c=slash ;; :) c=shift-semicolon ;; '>') c=shift-dot ;; '|') c=shift-backslash ;; -) c=minus ;; '?') c=shift-slash ;;
      [A-Z]) c="shift-${c,,}" ;; ';') c=semicolon ;; ,) c=comma ;; '<') c=shift-comma ;; =) c=equal ;; +) c=shift-equal ;; _) c=shift-minus ;;
      "'") c=apostrophe ;; '"') c=shift-apostrophe ;; '[') c=bracket_left ;; ']') c=bracket_right ;; '{') c=shift-bracket_left ;; '}') c=shift-bracket_right ;;
      '\') c=backslash ;; '`') c=grave_accent ;; '~') c=shift-grave_accent ;; '!') c=shift-1 ;; '@') c=shift-2 ;; '#') c=shift-3 ;; '$') c=shift-4 ;;
      '%') c=shift-5 ;; '^') c=shift-6 ;; '&') c=shift-7 ;; '*') c=shift-8 ;; '(') c=shift-9 ;; ')') c=shift-0 ;;
    esac
    printf 'sendkey %s\n' "$c"
    sleep 0.05
  done
}

# {shell+N} → pid。還沒開到 shell 就會是空的，所以要用在 waitfor 之後
fill() {
  local shell rest="$1" n
  shell="$(LC_ALL=C grep -a -o -m1 'init: started SHELL.ELF (pid [0-9]*' "$LOG" | grep -o '[0-9]*$')"
  while [[ "$rest" =~ \{shell(\+([0-9]+))?\} ]]; do
    n="${BASH_REMATCH[2]:-0}"
    rest="${rest/"${BASH_REMATCH[0]}"/$((shell + n))}"
  done
  printf '%s' "$rest"
}

feed() {
  sleep 1
  if [ -n "$KEYS" ]; then
    while IFS= read -r line || [ -n "$line" ]; do
      [ ! -e "$FIFO.done" ] || return 0       # QEMU 已經結束了：剩下的字不用打，也不用再等
      case "$line" in
        ''|'#'*) continue ;;
        sleep\ *) sleep "${line#sleep }" ;;
        waitfor\ *) waitfor "${line#waitfor }" ;;
        type\ *) typing "$(fill "${line#type }")" ;;
        enter\ *) typing "$(fill "${line#enter }")"; printf 'sendkey ret\n'; sleep 0.1 ;;
        *) printf '%s\n' "$line"; sleep 0.1 ;;   # 每個按鍵之間停 0.1 秒，像人在打字
      esac
    done < "$KEYS"
  fi
  sleep "$TIMEOUT"
}

# feed 透過具名管線（FIFO）接到 QEMU 的標準輸入。分開啟動才拿得到兩邊各自的 PID：
# QEMU 結束後，還在 sleep 的 feed 也要收掉，不留下背景程序。
FIFO="$(mktemp -u)"
mkfifo "$FIFO"
QPID="" FPID=""

# cleanup：不管怎麼結束（正常、Ctrl-C、CI 取消送 SIGTERM）都收掉自己開的程序與 FIFO。
#   QEMU 用 setsid 開在自己的 process group（PGID = 它的 PID），
#   kill -- -PGID 收掉整組（timeout 與它底下的 QEMU），不會誤殺別人開的 QEMU。
cleanup() {
  [ -n "$QPID" ] && kill -- -"$QPID" 2>/dev/null
  if [ -n "$FPID" ]; then
    pkill -P "$FPID" 2>/dev/null       # feed 裡正在跑的 sleep
    kill "$FPID" 2>/dev/null
  fi
  rm -f "$FIFO" "$FIFO.done"
}
trap cleanup EXIT
trap 'exit 130' INT TERM

feed > "$FIFO" 2>/dev/null &     # 2>/dev/null：收掉它的 sleep 時，bash 會印 "Terminated"
FPID=$!
setsid timeout "$TIMEOUT" qemu-system-x86_64 -drive format=raw,file="$IMG$DRIVE" "${NET[@]}" "${MEM[@]}" "${SMP[@]}" "${VGA[@]}" \
    -display none -serial file:"$LOG" -monitor stdio < "$FIFO" > "${LOG%.log}.monitor.log" 2>&1 &
QPID=$!
wait "$QPID" 2>/dev/null
QSTATUS=$?
: > "$FIFO.done"                  # feed 可能還在 waitfor：告訴它不用等了
# 收掉 feed：只結束它「正在跑的 sleep」，讓它自己走完（再寫管線會因 SIGPIPE 結束）
for _ in $(seq 50); do
  kill -0 "$FPID" 2>/dev/null || break
  pkill -P "$FPID" 2>/dev/null || true
  sleep 0.1
done
wait "$FPID" 2>/dev/null
sleep 0.2
if pgrep -g "$QPID" >/dev/null || kill -0 "$FPID" 2>/dev/null; then
  echo "ERROR: QEMU 或餵指令的程序沒有結束乾淨" >&2; exit 2
fi
QPID="" FPID=""

# QEMU 的結束碼：124 = 時間到被 timeout 結束（正常）；0 = monitor 下了 quit（正常）；
# 其他（例如 QEMU 參數錯、映像打不開、自己當掉）都算失敗——就算期望的字已經印出來了。
if [ "$QSTATUS" -ne 124 ] && [ "$QSTATUS" -ne 0 ]; then
  echo "FAIL: QEMU 異常結束（結束碼 $QSTATUS）。monitor 輸出："
  cat "${LOG%.log}.monitor.log"
  exit 1
fi

# 依序比對：每一行期望文字都要在上一行找到的位置之後出現
python3 - "$EXPECT" "$LOG" <<'PY'
import re
import sys
expect = [l.rstrip("\r\n") for l in open(sys.argv[1], encoding="utf-8")]
expect = [l for l in expect if l.strip() and not l.startswith("#")]
log = open(sys.argv[2], encoding="utf-8", errors="replace").read().replace("\r\n", "\n")
shell = re.search(r"init: started SHELL\.ELF \(pid (\d+)", log)
if shell:
    expect = [re.sub(r"\{shell(?:\+(\d+))?\}", lambda m: str(int(shell[1]) + int(m[1] or 0)), l) for l in expect]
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
