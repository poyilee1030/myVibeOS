# setup: make
# timeout: 60
# ---
(sleep 3; printf 'Hello\r') | timeout 6 qemu-system-x86_64 -drive format=raw,file=build/os.img -nographic > build/boot.log 2> build/qemu.err
tail -n 2 build/boot.log; echo
