# setup: make
# timeout: 60
# ---
python3 - <<'PY'
p = 'kernel/fat.c'
s = open(p).read()
old = """static int fat_flush(void) {
    for (uint32_t k = 0; k < fat_count; k++) {"""
assert old in s
s = s.replace(old, """static int fat_flush(void) {
    for (uint32_t k = 0; k < 1; k++) {   /* 實驗：只寫第一份 FAT */""")
open(p, 'w').write(s)
PY
make > /dev/null 2>&1
echo '[test] PASS: fat write' > build/x.expect
scripts/qemu-check.sh -t 20 -l build/x.log build/x.expect | head -n 1
grep -a -E '^\[test\] (fat write|fat unlink|FAIL: fat write)' build/x.log | tr -d '\r'
git checkout kernel/fat.c
