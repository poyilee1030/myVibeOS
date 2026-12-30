# setup: make
# timeout: 120
# ---
python3 - <<'PY'
p = 'kernel/fat.c'
s = open(p).read()
old = '        for (uint32_t i = 0; i < SECTOR_SIZE; i++) sec_buf[i] = 0;\n'
assert s.count(old) == 1
open(p, 'w').write(s.replace(old, '        read_sector(lba);\n'))           # 不清：留著上一個檔案的內容
PY
git diff --stat kernel/fat.c
make > /dev/null 2>&1
printf 'waitfor vibeOS> \nsendkey d\nsendkey i\nsendkey r\nsendkey s\nsendkey ret\nwaitfor dirs: mkdir on\nquit\n' > build/x.keys
scripts/qemu-check.sh -n none -t 60 -k build/x.keys -l build/x.log tests/slow-disk.expect > /dev/null
tr -d '\r' < build/x.log | grep -a '^dirs: mkdir three'
git checkout kernel/
