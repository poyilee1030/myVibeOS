# timeout: 60
# ---
sed -i '98s/cli /sti /' boot/boot.S
sed -n '97,99p' boot/boot.S
make > /dev/null
timeout 3 qemu-system-x86_64 -drive format=raw,file=build/boot.bin -nographic > build/boot.log 2>&1
grep -a Hello build/boot.log
git checkout boot/boot.S
