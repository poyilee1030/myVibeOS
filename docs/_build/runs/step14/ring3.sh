# setup: make
# timeout: 60
# ---
i686-elf-objdump -d build/ring3.elf | sed -n '/<main>:/,$p'
stat -c '%s bytes  %n' build/ring3.bin
