# timeout: 20
# ---
echo 'volatile unsigned sum; void f(void) { sum++; }' > /tmp/incr.c
i686-elf-gcc -O2 -c -o /tmp/incr.o /tmp/incr.c
i686-elf-objdump -d --no-show-raw-insn /tmp/incr.o | tail -n 4
