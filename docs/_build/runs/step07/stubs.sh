# setup: make
# ---
i686-elf-gcc -E kernel/isr_stubs.S | grep -m1 'pushl \$(32'
i686-elf-objdump -d build/isr_stubs.o | grep -A3 '<irq0>:'
i686-elf-objdump -d build/pic.o | grep -m3 'out .*\$0x'
