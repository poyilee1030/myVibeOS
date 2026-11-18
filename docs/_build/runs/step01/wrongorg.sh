# timeout: 120
# ---
sed -i 's/\. = 0x7C00;/. = 0x0000;/' boot/boot.ld
make
nm -n build/boot.elf | grep msg
timeout 3 qemu-system-x86_64 -drive format=raw,file=build/boot.bin -nographic > build/boot.log 2>&1
cat build/boot.log
git checkout boot/boot.ld
