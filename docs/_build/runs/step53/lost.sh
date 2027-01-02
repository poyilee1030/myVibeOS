# setup: make
# timeout: 200
# ---
sed -i -e 's/^    if (have && now - last_tick > GAP) have = 0;/    \/* 實驗：不重新對齊 *\//' -e 's/if (have == 0 \&\& (!(b \& 0x08) || (b \& 0xC0) == 0xC0))/if (0)/' kernel/mouse.c
git diff --stat kernel/ | tail -1
make > /dev/null 2>&1
echo 'init: started' > build/x.expect
scripts/qemu-check.sh -t 60 -n none -k tests/until-init.keys -l build/x.log build/x.expect > /dev/null
tr -d '\r' < build/x.log | grep '^\[test\] mouse: three' | tr ';' '\n'
git checkout -q kernel/
