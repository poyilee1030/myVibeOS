# setup: make
# timeout: 200
# ---
python3 - <<'PY'
s = open('kernel/vm.c').read()
old = 'if (vm_busy(vm)) task_stop(vm); '
assert s.count(old) == 1
open('kernel/vm.c', 'w').write(s.replace(old, ''))      # 實驗：munmap 不通知別顆
s = open('kernel/vm.c').read()
old = '    if (vm_busy(from)) task_stop(from);\n'
assert s.count(old) == 1
open('kernel/vm.c', 'w').write(s.replace(old, ''))      # 實驗：fork 不通知別顆
s = open('kernel/paging.c').read()
old = '        task_stop(vm);\n        stop = 1;'
assert s.count(old) == 1
open('kernel/paging.c', 'w').write(s.replace(old, '        stop = 1;'))      # 實驗：換頁框不通知別顆
PY
make > /dev/null 2>&1
printf '%s\n' 'waitfor init: started' quit > build/x.keys
echo '[test] PASS: threads' > build/x.expect
scripts/qemu-check.sh -t 120 -n none -c 2 -k build/x.keys -l build/x.log build/x.expect > /dev/null
tr -d '\r' < build/x.log | sed -n '/^\[test\] PASS: threads/,/^\[test\] RACES.ELF/p' | grep '^races: .*WRONG\|RACES.ELF'
git checkout -q kernel/
