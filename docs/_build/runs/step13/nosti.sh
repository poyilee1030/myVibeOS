# setup: make
# timeout: 90
# ---
sed -i 's|^    __asm__ volatile ("sti");$|    /* 實驗：新 task 不開中斷 */|' kernel/task.c
grep -q '實驗' kernel/task.c || { echo 'sed 沒有改到 task.c'; exit 1; }
make > /dev/null 2>&1
printf 'sleep 4\ninfo registers\n' > build/x.keys
echo 'PASS: tasks' > build/x.expect
scripts/qemu-check.sh -t 6 -k build/x.keys -l build/x.log build/x.expect | head -n 1
grep -a '^\[test\]' build/x.log | tail -n 2
grep -a -o 'EIP=[0-9a-f]* EFL=[0-9a-f]*' build/x.monitor.log
i686-elf-nm build/stage2.elf | grep -w -e task_c -e task_d
git checkout kernel/task.c
