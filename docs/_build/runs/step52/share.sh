# setup: make
# timeout: 200
# ---
sed -i 's/if (!(st\[j\] & PG_DEVICE) && pmm_share/if (pmm_share/' kernel/paging.c
git diff --stat kernel/ | tail -1
make > /dev/null 2>&1
printf '%s\n' 'waitfor vibeOS> ' 'enter gfx test' 'waitfor gfx: ' 'waitfor vibeOS> ' quit > build/x.keys
echo 'vibeOS> ' > build/x.expect
scripts/qemu-check.sh -t 60 -n none -k build/x.keys -l build/x.log build/x.expect > /dev/null
tr -d '\r' < build/x.log | sed -n '/^vibeOS> gfx/,$p' | sed '$d'
git checkout -q kernel/
