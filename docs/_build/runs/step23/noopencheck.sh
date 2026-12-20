# setup: make
# timeout: 60
# ---
python3 - <<'PY'
p = 'kernel/file.c'
s = open(p).read()
s = s.replace("""int file_unlink(const char *name) {
    if (is_open(name)) {
        return -EBUSY;
    }""", "int file_unlink(const char *name) {   /* 實驗：開著也照刪 */")
s = s.replace("        fat_refresh(&f->f);            /* Step 23", "        /* 實驗：不更新 */            /* Step 23")
s = s.replace("""        if (fat_refresh(&f->f) != 0) {
            return done ? (int)done : -EIO;
        }
        int put""", "        int put")
s = s.replace("        if (is_open(name)) {\n            err = -EBUSY;", "        if (0) {\n            err = -EBUSY;")
open(p, 'w').write(s)
PY
grep -q '實驗' kernel/file.c || { echo '沒有改到 file.c'; exit 1; }
make > /dev/null 2>&1
echo '[test] PASS: wfile' > build/x.expect
scripts/qemu-check.sh -t 25 -l build/x.log build/x.expect | head -n 1
grep -a -E '^wfile|WFILE.ELF \(pid|FAIL: wfile' build/x.log | tr -d '\r'
git checkout kernel/file.c
