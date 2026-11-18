# setup: make
# ---
nm -n build/stage2.elf | grep -E 'gdt|protected_mode_entry'
xxd -s 0x78 -l 30 build/stage2.bin
