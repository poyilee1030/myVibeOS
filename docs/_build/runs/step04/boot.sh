# timeout: 120
# ---
make
timeout 3 qemu-system-x86_64 -drive format=raw,file=build/os.img -nographic > build/boot.log 2>&1
tail -n 3 build/boot.log
