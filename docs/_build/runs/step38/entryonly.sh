# setup: make
# timeout: 120
# ---
sed -i 's/yes = f->f.dir == ff->dir \&\& f->f.entry/yes = f->f.entry/' kernel/file.c     # 只比「第幾項」，不管是哪個目錄
git diff --stat kernel/file.c
make > /dev/null 2>&1
printf 'waitfor vibeOS> \nsendkey d\nsendkey i\nsendkey r\nsendkey s\nsendkey ret\nwaitfor dirs: rmdir: not\nquit\n' > build/x.keys
scripts/qemu-check.sh -n none -t 60 -k build/x.keys -l build/x.log tests/slow-disk.expect > /dev/null
tr -d '\r' < build/x.log | grep -a '^dirs: two files'
git checkout kernel/
