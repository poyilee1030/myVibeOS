# setup: make
# timeout: 90
# ---
python3 -c 'print("sleep 3"); [print("sendkey a") for _ in range(100)]; print("sendkey ret\nsleep 0.5"); [print("sendkey "+c) for c in "mem"]; print("sendkey ret\nsleep 1")' > build/long.keys
echo 'shell:' > build/long.expect
scripts/qemu-check.sh -t 25 -k build/long.keys -l build/long.log build/long.expect > /dev/null
python3 -c 'import re,sys; [print(re.sub(r"a{10,}", lambda m: "<%d 個 a>" % len(m.group()), l)) for l in open(sys.argv[1], errors="replace").read().split("\n") if re.match(r"(vibeOS> a|a+: |mem: )", l)]' build/long.log
sed -i 's|^            if (len < SHELL_LINE_MAX) {            /\* 滿了：不收也不印，畫面與緩衝區保持一致 \*/$|            if (1) {  /* 實驗：不檢查行長 */|' kernel/shell.c
grep -q '實驗' kernel/shell.c || { echo 'sed 沒有改到 shell.c'; exit 1; }
make > /dev/null 2>&1
scripts/qemu-check.sh -t 25 -k build/long.keys -l build/long.log build/long.expect > /dev/null
python3 -c 'import re,sys; [print(re.sub(r"a{10,}", lambda m: "<%d 個 a>" % len(m.group()), l)) for l in open(sys.argv[1], errors="replace").read().split("\n") if re.match(r"(vibeOS> a|a+: |mem: )", l)]' build/long.log
git checkout kernel/shell.c
