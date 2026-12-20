# setup: make
# timeout: 90
# ---
python3 - kernel/kernel.c <<'PY'
import sys
p = sys.argv[1]; s = open(p).read()
old = "    while (pit_ticks() - t0 < 20) {\n        /* 不讓出：只能靠 IRQ0 從 ring 3 把 CPU 搶回來 */\n    }\n"
assert old in s
s = s.replace(old, "    for (;;) {\n        task_yield();                       /* 實驗：kernel 一直讓出，CPU 幾乎都在 ring 3 */\n    }\n")
open(p, "w").write(s)
PY
make > /dev/null 2>&1
printf 'sleep 4\ninfo registers\n' > build/x.keys
echo 'gdt:' > build/x.expect
scripts/qemu-check.sh -t 6 -k build/x.keys -l build/x.log build/x.expect | head -n 1
grep -a -o -e 'EIP=[0-9a-f]*' -e 'CPL=[0-9]' -e '^CS =[0-9a-f]* [0-9a-f]* [0-9a-f]* [0-9a-f]*' -e '^SS =[0-9a-f]* [0-9a-f]* [0-9a-f]* [0-9a-f]*' -e '^TR =[0-9a-f]* [0-9a-f]* [0-9a-f]* [0-9a-f]*' build/x.monitor.log
git checkout kernel/kernel.c
