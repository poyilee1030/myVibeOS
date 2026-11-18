# setup: make
# ---
nm -n build/stage2.elf | grep -E ' (_stage2|protected_mode_entry|kernel_main|__bss_start|__bss_end)$'
i686-elf-objdump -h build/stage2.elf | grep -E '^ +[0-9]+ '
