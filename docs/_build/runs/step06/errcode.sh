# timeout: 60
# ---
sed -i 's/^ISR_NOERR  0 /ISR_ERR    0 /' kernel/isr_stubs.S
grep -n '^ISR_ERR    0' kernel/isr_stubs.S
make > /dev/null
timeout 3 qemu-system-x86_64 -drive format=raw,file=build/os.img -nographic > build/boot.log 2>&1
grep -a -A4 'test 2' build/boot.log
git checkout kernel/isr_stubs.S
