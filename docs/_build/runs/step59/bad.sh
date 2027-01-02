# setup: make
# timeout: 200
# ---
make build/cc.img > /dev/null 2>&1
printf '%s\n' 'waitfor vibeOS> ' 'enter cat x/const.c' 'waitfor vibeOS> ' 'enter cc x/const.c x.elf' 'waitfor vibeOS> ' 'enter run x' 'waitfor vibeOS> ' 'enter cc x/deep.c x.elf' 'waitfor vibeOS> ' 'enter run x' 'waitfor vibeOS> ' 'enter echo still here' 'waitfor vibeOS> ' quit > build/x.keys
echo 'vibeOS> ' > build/x.expect
scripts/qemu-check.sh -t 90 -n none -i build/cc.img -k build/x.keys -l build/x.log build/x.expect > /dev/null
tr -d '\r' < build/x.log | sed 's/\x1b\[m//g' | sed -n '/^vibeOS> cat/,$p' | sed '$d'
