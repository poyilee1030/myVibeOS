# timeout: 60
# ---
sed -i 's/^static volatile uint32_t ticks;/static uint32_t ticks;/' kernel/pit.c
grep -n '^static uint32_t ticks;' kernel/pit.c
make > /dev/null
timeout 8 qemu-system-x86_64 -drive format=raw,file=build/os.img -nographic > build/boot.log 2>&1
grep -a -E 'tick=|PASS' build/boot.log
i686-elf-objdump -d build/stage2.elf | grep "call.*<pit_ticks>"
git checkout kernel/pit.c
