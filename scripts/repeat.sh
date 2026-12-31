#!/usr/bin/env bash
# repeat.sh — 同一個開機測試跑很多次（Step 41）：兩顆 CPU 的競爭不是每次都會發生，過一次不代表沒有
#
# 用法：scripts/repeat.sh 幾次 同時幾個 <qemu-check.sh 的參數…>
#   每一次在自己的暫存目錄裡跑（qemu-check.sh 的檔案都在 build/ 底下）；有一次沒過就印出那一次、結束碼 1。
set -uo pipefail
N="$1" J="$2"; shift 2
ROOT="$PWD"; WORK="$(mktemp -d)"
stop() {                                  # 每一次都收乾淨：qemu-check.sh 收到 TERM 會自己結束它的 QEMU
  for p in $(jobs -p); do pkill -TERM -P "$p" 2>/dev/null; done
  wait
  rm -rf -- "${WORK:?}"
}
trap stop EXIT
trap 'exit 130' INT TERM

one() {
  mkdir -p "$WORK/$1/build"; cp build/os.img "$WORK/$1/build/"; ln -s "$ROOT/scripts" "$ROOT/tests" "$WORK/$1/"
  cd "$WORK/$1" && shift && scripts/qemu-check.sh "$@" > out.txt 2>&1 && touch ok
}

for i in $(seq "$N"); do
  while [ "$(jobs -rp | wc -l)" -ge "$J" ]; do sleep 0.2; done
  one "$i" "$@" &
done
wait
BAD=0
for i in $(seq "$N"); do
  [ -e "$WORK/$i/ok" ] && continue
  BAD=$((BAD + 1))
  [ "$BAD" -eq 1 ] && { echo "FAIL: 第 $i 次："; tail -40 "$WORK/$i/out.txt"; }
done
[ "$BAD" -eq 0 ] || { echo "FAIL: $N 次裡有 $BAD 次沒過"; exit 1; }
echo "PASS: 跑了 $N 次，每次都過"
