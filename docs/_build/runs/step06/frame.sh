# setup: make
# ---
i686-elf-objdump -d build/stage2.elf | grep -A3 '<kernel_main>:'
i686-elf-objdump -d build/stage2.elf | awk '/<kernel_main>:/,/^$/' | grep -E 'leave|ret'
