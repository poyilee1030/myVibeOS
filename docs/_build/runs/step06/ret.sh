# timeout: 60
# ---
sed -i 's/^    iret                        \/\*/    ret                         \/*/' kernel/isr_stubs.S
grep -n '^    ret  ' kernel/isr_stubs.S
make > /dev/null
timeout 5 qemu-system-x86_64 -drive format=raw,file=build/os.img -nographic -no-reboot > build/boot.log 2>&1
echo "QEMU 結束碼：$?"
grep -a -E 'test|EXC|Unrecoverable' build/boot.log
git checkout kernel/isr_stubs.S
