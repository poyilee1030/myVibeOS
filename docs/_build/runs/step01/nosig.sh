# setup: make
# timeout: 120
# ---
printf '\x00\x00' | dd of=build/boot.bin bs=1 seek=510 conv=notrunc 2>/dev/null
xxd -s 0x1f0 build/boot.bin
timeout 5 qemu-system-x86_64 -drive format=raw,file=build/boot.bin -nographic > build/boot.log 2>&1
cat build/boot.log
