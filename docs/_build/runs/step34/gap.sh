# setup: make
# timeout: 60
# ---
python3 - <<'PY'
import re
p = 'kernel/elf.h'
s = open(p).read()
s = s.replace('USER_STACK_LOW  0x403F0000u', 'USER_STACK_LOW  0x403FF000u')     # 實驗：堆疊只有一頁
s = s.replace('USER_HEAP_LIMIT 0x403E0000u', 'USER_HEAP_LIMIT 0x403FE000u')     #       下面只空一頁（Step 33 的樣子）
open(p, 'w').write(s)
p = 'user/vm.c'
s = open(p).read()
s = s.replace('int d = deep(40);', 'int d = 40;')                               # 一頁的堆疊跑不完這一段，跳過
open(p, 'w').write(s)
PY
make > /dev/null 2>&1
printf 'waitfor init: started\nquit\n' > build/x.keys
scripts/qemu-check.sh -t 50 -k build/x.keys -l build/x.log tests/slow-disk.expect
tr -d '\r' < build/x.log | sed -n '/^vm: a 9000/,/^vm: recursion/p'
git checkout kernel/ user/
