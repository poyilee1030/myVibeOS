# timeout: 120
# start: 接續上一段，probe 已經加進 stage2.S
# after: step03/a20on
# ---
sed -i 's/^    call    a20_probe$/    inb     $0x92, %al\n    andb    $0xFC, %al\n    outb    %al, $0x92\n    call    a20_probe/' boot/stage2.S
make > /dev/null
timeout 3 qemu-system-x86_64 -drive format=raw,file=build/os.img -nographic > build/boot.log 2>&1
grep -a -E 'A20 probe|PM\]' build/boot.log
git checkout boot/stage2.S
