# setup: make
# timeout: 200
# ---
sed -i '/err &= ~PF_PRESENT;/d' kernel/paging.c                             # 只看 err_code，不看現在的 PTE
git diff --stat kernel/paging.c
make > /dev/null 2>&1
scripts/qemu-check.sh -c 2 -n none -m 8 -t 60 -k tests/until-init.keys -l build/x.log tests/smp-hotplug.expect > /dev/null
tr -d '\r' < build/x.log | grep -a -B1 "between a write fault"
git checkout kernel/
