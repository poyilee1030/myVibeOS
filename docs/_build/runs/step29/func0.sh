# setup: make
# timeout: 120
# ---
python3 - <<'PY'
p = 'kernel/pci.c'
s = open(p).read()
old = 'if (probe(dev, 0) && '
assert old in s
s = s.replace(old, 'if (probe(dev, 0) && 0 && ')            # 實驗：只看功能 0
open(p, 'w').write(s)
PY
make > /dev/null 2>&1
printf 'waitfor vibeOS> \ninfo pci\nsleep 1\nquit\n' > build/x.keys
echo '[test] PASS: pci' > build/x.expect
scripts/qemu-check.sh -t 60 -k build/x.keys -l build/x.log build/x.expect | head -n 1
python3 scripts/pci-check.py build/x.log
git checkout kernel/
