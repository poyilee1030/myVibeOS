# setup: make
# timeout: 60
# ---
i686-elf-objdump -d build/hello.elf | sed -n '/<_start>:/,/^$/p'
i686-elf-objdump -d build/hello.elf | sed -n '/<main>:/,$p' | grep -m1 -B6 'int    \$0x80'
stat -c '%s bytes  %n' build/hello.bin
