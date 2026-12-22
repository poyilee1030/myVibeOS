# setup: make
# timeout: 60
# ---
python3 - <<'PY'
p = 'kernel/pmm.c'
s = open(p).read()
old = "    uint32_t frame = alloc_from(&next_word);\n    irq_restore(flags);\n"
assert old in s
s = s.replace(old, "    irq_restore(flags);              /* 實驗：開著中斷找空格 */\n    uint32_t frame = alloc_from(&next_word);\n")
open(p, 'w').write(s)
p = 'kernel/process.c'
s = open(p).read()
assert "    mutex_lock(&fat_lock);\n" in s
s = s.replace("    mutex_lock(&fat_lock);\n", "").replace("    mutex_unlock(&fat_lock);\n", "")
open(p, 'w').write(s)
PY
make > /dev/null 2>&1
echo '[test] PASS: races' > build/x.expect
scripts/qemu-check.sh -t 14 -l build/x.log build/x.expect | head -n 1
tr -d '\r' < build/x.log | grep -a -E '^\[test\] (pmm: another|fat: load|FAIL: races)' | head -n 12
git checkout kernel/pmm.c kernel/process.c
