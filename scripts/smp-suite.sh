#!/usr/bin/env bash
# smp-suite.sh — 原本在一顆 CPU 上的測試，用好幾顆 CPU 再跑一次（Step 42）：從 shell 用管線、Ctrl+C、kill、檔案、目錄、網路、swap
#
# 用法：scripts/smp-suite.sh 幾顆 [測試名…]      （signal files dirs ping dns swap；不給就全部）
#   打的字與期望都和一顆的時候同一份。只有 pid 不同：開機時多跑了幾個多核心的測試，所以 signal 的 pid 要往後移。
set -euo pipefail
N="$1"; shift

run() {                                   # run 名字 <qemu-check.sh 的參數…>
  local name="$1"; shift
  echo "== $name，$N 顆 CPU"
  scripts/qemu-check.sh -c "$N" -l "build/serial-smp$N-$name.log" "$@" > "build/smp-suite.out" || { cat build/smp-suite.out; exit 1; }
  tail -1 build/smp-suite.out
}

files() { run files -t 120 -k tests/files.keys tests/files.expect; python3 scripts/fsck.py build/disk.img; }
dirs()  { run dirs -t 150 -n none -k tests/dirs.keys tests/dirs.expect; python3 scripts/fsck.py build/disk.img; }
swap()  { run swap -t 150 -n none -m 8 -k tests/swap.keys tests/swap.expect; }
ping()  {
  run ping -t 150 -p build/smp-ping.pcap -k tests/ping.keys tests/ping.expect
  python3 scripts/pcap-check.py build/smp-ping.pcap ping
  python3 scripts/mem-check.py "build/serial-smp$N-ping.log"
}
dns() {
  python3 scripts/dns-stub.py "$0" "$N" dns-inside
  python3 scripts/pcap-check.py build/smp-dns.pcap dns
  python3 scripts/mem-check.py "build/serial-smp$N-dns.log"
}
dns-inside() { run dns -t 180 -p build/smp-dns.pcap -k tests/dns.keys tests/dns.expect; }

# 期望檔裡 shell 是 pid 102、它留下的 loop 是 109。先開一次機看 shell 是幾號，再把兩份檔案裡的號碼換掉。
# ps 裡 shell 在哪一顆每次不同；loop 有自己的 CPU，所以是 running，不是 ready
signal() {
  echo "init: started SHELL.ELF" > build/smp-first.expect
  run first -t 90 -k tests/until-init.keys build/smp-first.expect
  local first; first="$(grep -aoP 'started SHELL.ELF \(pid \K[0-9]+' "build/serial-smp$N-first.log")"
  python3 - "$first" <<'PY'
import re, sys
shell = int(sys.argv[1]); loop = shell + 109 - 102
expect = open("tests/signal.expect", encoding="utf-8").read().replace("102", str(shell)).replace("109", str(loop))
expect = expect.replace("running    0  SHELL.ELF", "running").replace("ready      -  LOOP.ELF", "running")
keys = open("tests/signal.keys", encoding="utf-8").read().replace("sendkey 1\nsendkey 0\nsendkey 9\n", "".join(f"sendkey {c}\n" for c in str(loop)))
open("build/smp-signal.expect", "w", encoding="utf-8").write(expect)
open("build/smp-signal.keys", "w", encoding="utf-8").write(keys)
PY
  run signal -t 120 -k build/smp-signal.keys build/smp-signal.expect
}

for t in ${@:-signal files dirs ping dns swap}; do "$t"; done
