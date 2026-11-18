# setup: make
# ---
i686-elf-objdump -d build/stage2.elf | grep -E 'int3|div +%ecx'
