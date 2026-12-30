# setup: make
# timeout: 120
# ---
sed -i 's/int n, left = lseek(fd, 0, SEEK_END);/int n, left = -1;/' user/cat.c   # 讀到 0 為止，像以前一樣
git diff --stat user/cat.c
make > /dev/null 2>&1
cat > build/x.keys <<'K'
waitfor vibeOS> 
sendkey e
sendkey c
sendkey h
sendkey o
sendkey spc
sendkey a
sendkey shift-dot
sendkey a
sendkey ret
waitfor vibeOS> 
sendkey c
sendkey a
sendkey t
sendkey spc
sendkey a
sendkey shift-dot
sendkey shift-dot
sendkey a
sendkey ret
waitfor vibeOS> 
sendkey w
sendkey c
sendkey spc
sendkey a
sendkey ret
waitfor vibeOS> 
quit
K
scripts/qemu-check.sh -n none -t 90 -k build/x.keys -l build/x.log tests/slow-disk.expect
tr -d '\r' < build/x.log | sed -n '/^vibeOS> echo/,$p'
git checkout user/
