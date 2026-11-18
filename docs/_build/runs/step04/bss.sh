# timeout: 120
# ---
cat >> kernel/kernel.c <<'PROBE'

char big[65536];                /* 64 KB 的 .bss，遠超過 Stage 1 載入的 8 個磁區 */
void bss_probe(void) {          /* big[60000] 是 0 印 Z，不是 0 印 G */
    outb(COM1, big[60000] == 0 ? 'Z' : 'G');
    outb(COM1, '\r');
    outb(COM1, '\n');
}
PROBE
sed -i 's/^    call    kernel_main$/    call    kernel_main\n    call    bss_probe/' boot/stage2.S
sed -i '/rep     stosb/d' boot/stage2.S
make 2>&1 | grep warning
nm -n build/stage2.elf | grep -E 'big|__bss'
head -c 65536 /dev/zero | tr '\0' '\377' > build/ff.bin
timeout 3 qemu-system-x86_64 -drive format=raw,file=build/os.img -nographic \
    -device loader,file=build/ff.bin,addr=0x10000 > build/boot.log 2>&1
tail -n 2 build/boot.log | head -n 1
printf 'xp /4xb 0x16a20\nquit\n' | qemu-system-x86_64 -S -drive format=raw,file=build/os.img \
    -display none -monitor stdio -device loader,file=build/ff.bin,addr=0x10000 2>&1 | grep -a ': 0x'
(sleep 2; printf 'xp /4xb 0x16a20\nquit\n') | qemu-system-x86_64 -drive format=raw,file=build/os.img \
    -display none -monitor stdio -device loader,file=build/ff.bin,addr=0x10000 2>&1 | grep -a ': 0x'
git checkout boot/stage2.S kernel/kernel.c
