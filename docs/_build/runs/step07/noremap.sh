# timeout: 60
# ---
sed -i 's/^    pic_remap();  /    \/\/ pic_remap();  /' kernel/irq.c
grep -n 'pic_remap();' kernel/irq.c
make > /dev/null
timeout 4 qemu-system-x86_64 -drive format=raw,file=build/os.img -nographic > build/boot.log 2>&1
grep -a -E 'sti:|EXC|Unrecoverable' build/boot.log
git checkout kernel/irq.c
