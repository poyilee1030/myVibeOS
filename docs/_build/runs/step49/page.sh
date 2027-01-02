# setup: make
# timeout: 200
# ---
python3 - <<'PY'
p = 'kernel/vm.c'
s = open(p).read()
for old, new in (('int r = still_missing(vm, virt, &was) ? load_page(&was, virt) : 0;', 'int r = load_page(&was, virt);'),
                 ('if (r == 0 && still_missing(vm, virt, &was)) r', 'if (r == 0) r')):      # 實驗：醒來不再看一次
    assert s.count(old) == 1
    s = s.replace(old, new)
open(p, 'w').write(s)
PY
make > /dev/null 2>&1
printf 'quit\n' > build/x.keys
echo 'init: started SHELL.ELF' > build/x.expect
printf '%s\n' 'waitfor init: started' quit > build/x.keys
scripts/qemu-check.sh -t 60 -k build/x.keys -l build/x.log build/x.expect > /dev/null
tr -d '\r' < build/x.log | grep -a '^threads: \|THREADS.ELF (pid'
git checkout -q kernel/
