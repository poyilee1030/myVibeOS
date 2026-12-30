# setup: make
# timeout: 120
# ---
sed -i 's/ && task_in_dir(d.cluster) ? -EBUSY/ \&\& 0 ? -EBUSY/' kernel/file.c     # 不看有沒有人在裡面
git diff --stat kernel/file.c
make > /dev/null 2>&1
printf 'waitfor vibeOS> \nsendkey d\nsendkey i\nsendkey r\nsendkey s\nsendkey ret\nwaitfor dirs: cleaned\nquit\n' > build/x.keys
scripts/qemu-check.sh -n none -t 60 -k build/x.keys -l build/x.log tests/slow-disk.expect > /dev/null
tr -d '\r' < build/x.log | grep -a '^dirs: rmdir where'
python3 scripts/fsck.py build/disk.img
git checkout kernel/
