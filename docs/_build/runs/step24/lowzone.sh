# setup: make
# timeout: 60
# ---
python3 - <<'PY'
p = 'kernel/pmm.c'
s = open(p).read()
old = "    uint32_t frame = alloc_from(&next_user);\n"
assert old in s
s = s.replace(old, "    return pmm_alloc_frame();   /* 實驗：使用者的頁也從最低的頁框配 */\n    uint32_t frame = 0;\n")
open(p, 'w').write(s)
PY
make > /dev/null 2>&1
echo '[test] PASS: user heap' > build/x.expect
scripts/qemu-check.sh -t 14 -l build/x.log build/x.expect | head -n 1
tr -d '\r' < build/x.log | grep -a -E '^\[test\] user frame|^heap: s(brk\(3|pawn)|HEAP.ELF \(pid' | head -n 4
git checkout kernel/pmm.c
