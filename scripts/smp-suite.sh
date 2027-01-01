#!/usr/bin/env bash
# smp-suite.sh — 原本在一顆 CPU 上的測試，用好幾顆 CPU 再跑一次（Step 42）：從 shell 用管線、Ctrl+C、kill、檔案、目錄、網路、swap
#
# 用法：scripts/smp-suite.sh 幾顆 [測試名…]      （signal files dirs ping dns tcp tcp-data tcp-loss get httpd httpd-loss swap；不給就全部）
#   打的字與期望都和一顆的時候同一份；只有 signal 的期望要放寬幾行（見下面）。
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
swap()  { run swap -t 300 -n none -m 8 -k tests/swap.keys tests/swap.expect; }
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
tcp() {
  python3 scripts/tcp-stub.py "$0" "$N" tcp-inside
  python3 scripts/pcap-check.py build/smp-tcp.pcap tcp
  python3 scripts/mem-check.py "build/serial-smp$N-tcp.log"
}
tcp-data() {
  python3 scripts/tcp-stub.py "$0" "$N" tcp-data-inside
  python3 scripts/pcap-check.py build/smp-tcp-data.pcap tcp-data
  python3 scripts/mem-check.py "build/serial-smp$N-tcp-data.log"
}
get() {
  python3 scripts/dns-stub.py python3 scripts/http-stub.py "$0" "$N" get-inside
  python3 scripts/pcap-check.py build/smp-get.pcap get
  python3 scripts/http-check.py build/disk.img
  python3 scripts/mem-check.py "build/serial-smp$N-get.log"
}
get-inside() { run get -t 180 -p build/smp-get.pcap -k tests/get.keys tests/get.expect; }
httpd() {
  python3 scripts/web-check.py scripts/qemu-check.sh -c "$N" -t 200 -f 18080:80 -p build/smp-httpd.pcap -k tests/httpd.keys -l "build/serial-smp$N-httpd.log" tests/httpd.expect
  python3 scripts/pcap-check.py build/smp-httpd.pcap httpd
  python3 scripts/mem-check.py "build/serial-smp$N-httpd.log"
}
httpd-loss() {
  python3 scripts/web-check.py --bad python3 scripts/bad-wire.py scripts/qemu-check.sh -c "$N" -t 150 -n wire -f 18080:80 -k tests/httpd-loss.keys -l "build/serial-smp$N-httpd-loss.log" tests/httpd-loss.expect
  python3 scripts/mem-check.py "build/serial-smp$N-httpd-loss.log"
}
tcp-loss() {
  python3 scripts/tcp-stub.py python3 scripts/bad-wire.py "$0" "$N" tcp-loss-inside
  python3 scripts/pcap-check.py build/smp-tcp-loss.pcap tcp-loss
  python3 scripts/mem-check.py "build/serial-smp$N-tcp-loss.log"
}
tcp-loss-inside() { run tcp-loss -t 200 -n wire -p build/smp-tcp-loss.pcap -k tests/tcp-loss.keys tests/tcp-loss.expect; }
tcp-data-inside() { run tcp-data -t 180 -p build/smp-tcp-data.pcap -k tests/tcp-data.keys tests/tcp-data.expect; }
tcp-inside() { run tcp -t 240 -f 10088:80 -p build/smp-tcp.pcap -k tests/tcp.keys tests/tcp.expect; }
dns-inside() { run dns -t 180 -p build/smp-dns.pcap -k tests/dns.keys tests/dns.expect; }

# 三種行要放寬：ps 裡 shell 在哪一顆每次不同；留下的 loop 有自己的 CPU，是 running 不是 ready；
# 「ps | wc」的行數不一定：兩顆的時候，ps 可能在 shell 建立 wc 之前就跑完了
signal() {
  sed -E 's/running    0  SHELL.ELF/running/; s/ready      -  LOOP.ELF/running/; /^[0-9]+ [0-9]+ $/d' tests/signal.expect > build/smp-signal.expect
  run signal -t 120 -k tests/signal.keys build/smp-signal.expect
}

for t in ${@:-signal files dirs ping dns tcp tcp-data tcp-loss get httpd httpd-loss swap}; do "$t"; done
