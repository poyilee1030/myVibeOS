# setup: make
# timeout: 60
# ---
cat > /tmp/mp.py <<'PY'
import struct
b = open('build/low.bin', 'rb').read()                       # 實體位址 0xE0000 起 128 KB
i = b.find(b'_MP_')
t = struct.unpack_from('<I', b, i + 4)[0] - 0xE0000          # 指到 MP table
n, at, cpus = struct.unpack_from('<H', b, t + 34)[0], t + 44, []
for _ in range(n):
    if b[at] == 0: cpus.append(b[at + 1])                    # 種類 0：一顆 CPU，後面是 APIC ID
    at += 20 if b[at] == 0 else 8
print('MP table lists APIC IDs', cpus)
PY
for smp in 2 2,sockets=2; do
  echo "== -smp $smp"
  printf 'waitfor kbd:\ninfo cpus\npmemsave 0xe0000 0x20000 build/low.bin\nsleep 1\nquit\n' > build/x.keys
  scripts/qemu-check.sh -c $smp -n none -t 30 -k build/x.keys -l build/x.log tests/slow-disk.expect > /dev/null
  grep -a -c "CPU #" build/x.monitor.log
  python3 /tmp/mp.py
done
