# setup: make
# timeout: 450
# ---
python3 - <<'PY'
p = 'kernel/lock.c'
s = open(p).read()
old = 'while (xchg(&l->taken, 1)) {'
assert s.count(old) == 1
open(p, 'w').write(s.replace(old, '(void)xchg; while (l->taken || (l->taken = 1, 0)) {'))     # 先讀，是 0 才寫 1
PY
git diff --stat kernel/lock.c
make > /dev/null 2>&1
for i in $(seq 20); do                                       # 一次不一定撞得到：開機到撞上為止
  scripts/qemu-check.sh -c 2 -n none -t 20 -k tests/until-init.keys -l build/x.log tests/slow-disk.expect > /dev/null
  tr -d '\r' < build/x.log | grep -a "PANIC\|FAIL: locks" && echo "boot $i" && break
done
git checkout kernel/
