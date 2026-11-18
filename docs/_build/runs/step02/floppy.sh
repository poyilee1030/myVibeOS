# setup: make
# timeout: 60
# ---
timeout 3 qemu-system-x86_64 -drive if=floppy,format=raw,file=build/os.img -boot a -nographic > build/boot.log 2>&1
grep -a -E 'Booting|Stage' build/boot.log
