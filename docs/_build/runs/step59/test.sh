# setup: make
# timeout: 300
# ---
make cc-test 2>/dev/null | tail -1
make build/cc.img > /dev/null 2>&1
printf '%s\n' 'waitfor vibeOS> ' 'enter cctest' 'waitfor programs,' 'waitfor vibeOS> ' 'enter cc lib.c src/wc.c mywc.elf' 'waitfor vibeOS> ' 'enter mywc notes.txt' 'waitfor vibeOS> ' 'enter wc notes.txt' 'waitfor vibeOS> ' 'enter ls' 'waitfor vibeOS> ' quit > build/x.keys
echo 'vibeOS> ' > build/x.expect
scripts/qemu-check.sh -t 90 -n none -i build/cc.img -k build/x.keys -l build/x.log build/x.expect > /dev/null
tr -d '\r' < build/x.log | grep -a '^cctest: /SRC\|^cctest: /T/BIG\|programs,\|^vibeOS> .*notes.txt$\|^30 \|^  .*WC.ELF'
