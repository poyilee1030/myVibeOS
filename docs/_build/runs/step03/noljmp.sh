# timeout: 120
# ---
sed -i '/ljmp    \$CODE_SEL, \$protected_mode_entry/d' boot/stage2.S
make > /dev/null
timeout 5 qemu-system-x86_64 -drive format=raw,file=build/os.img -nographic > build/boot.log 2>&1
grep -a -c 'Booting from Hard Disk' build/boot.log
timeout 5 qemu-system-x86_64 -drive format=raw,file=build/os.img -nographic -no-reboot -d int,cpu_reset > build/boot.log 2>&1
echo "QEMU 結束碼：$?"
grep -a -o -E ' v=0[0-9a-f] e=[0-9a-f]+|Triple fault' build/boot.log
git checkout boot/stage2.S
