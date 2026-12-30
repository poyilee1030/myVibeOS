# setup: make
# timeout: 500
# ---
python3 - <<'PY'
p = 'kernel/journal.c'
s = open(p).read()
old = '''    if (disk_write_fast(log_start, n + 1, &batch) != 0 || disk_flush() != 0) {'''
assert s.count(old) == 1
open(p, 'w').write(s.replace(old, '''    for (uint32_t i = 0; i < n; i++) {            /* 不寫日誌，直接改真正的位置，每一個都 flush */
        disk_write_fast(batch.mark.lba[i], 1, batch.data[i]);
        disk_flush();
    }
    batch.mark.n = 0;
    return 0;
''' + old))
PY
git diff --stat kernel/journal.c
make > /dev/null 2>&1
python3 scripts/crash-test.py --no-journal | sed -n '1,9p;$p'
git checkout kernel/
