# setup: make
# ---
i686-elf-objdump -d build/stage2.elf | grep -B6 -A2 'call.*<kernel_main>'
