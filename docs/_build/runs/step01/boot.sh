# timeout: 120
# ---
make
timeout 3 qemu-system-x86_64 -drive format=raw,file=build/boot.bin -nographic > build/boot.log 2>&1
cat build/boot.log
