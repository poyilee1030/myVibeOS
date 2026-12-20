# setup: make
# timeout: 90
# ---
sed -i 's|^    idt_set_gate_user(SYSCALL_VECTOR, (uint32_t)syscall_stub);$|    idt_set_gate(SYSCALL_VECTOR, (uint32_t)syscall_stub);   /* 實驗：DPL 0 */|' kernel/syscall.c
grep -q '實驗' kernel/syscall.c || { echo 'sed 沒有改到 syscall.c'; exit 1; }
make > /dev/null 2>&1
echo 'PASS: syscall' > build/x.expect
scripts/qemu-check.sh -t 8 -l build/x.log build/x.expect | head -n 1
grep -a -A3 '^syscall:' build/x.log
git checkout kernel/syscall.c
