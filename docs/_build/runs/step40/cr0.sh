# setup: make
# timeout: 120
# ---
sed -i 's|^    movl    AT(ap_cr0), %eax .*|    movl    %cr0, %eax\n    orl     $0x80000000, %eax|' kernel/ap_boot.S     # 不照抄，只打開分頁
git diff --stat kernel/ap_boot.S
make > /dev/null 2>&1
scripts/qemu-check.sh -c 2 -n none -t 60 -k tests/until-init.keys -l build/x.log tests/slow-disk.expect > /dev/null
tr -d '\r' < build/x.log | grep -a "^cpu\|: smp"
git checkout kernel/
