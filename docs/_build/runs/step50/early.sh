# setup: make
# timeout: 200
# ---
python3 - <<'PY'
s = open('kernel/vm.c').read()
old = '    uint32_t *w = paging_window(frame);\n'
assert s.count(old) == 1
open('kernel/vm.c', 'w').write(s.replace(old, '    pd_map(vm->pd, virt, frame, prot_of(was));\n    race_window();\n    uint32_t *w = paging_window(frame);\n'))      # 實驗：先放上去，再填
s = open('kernel/vm.c').read()
old = 'int mine = still_missing(vm, virt, was);'
assert s.count(old) == 1
open('kernel/vm.c', 'w').write(s.replace(old, 'int mine = 1;'))      # 實驗：放上去之前不再看一次
PY
make > /dev/null 2>&1
printf '%s\n' 'waitfor init: started' quit > build/x.keys
echo '[test] PASS: threads' > build/x.expect
scripts/qemu-check.sh -t 120 -n none -c 2 -k build/x.keys -l build/x.log build/x.expect > /dev/null
tr -d '\r' < build/x.log | sed -n '/^\[test\] PASS: threads/,/^\[test\] RACES.ELF/p' | grep '^races: .*WRONG\|RACES.ELF'
git checkout -q kernel/
