# setup: make
# timeout: 200
# ---
printf '%s\n' 'waitfor vibeOS> ' 'enter echo int main() {return 6*7;} > a.c' 'waitfor vibeOS> ' 'enter cc a.c a.elf' 'waitfor vibeOS> ' 'enter run a' 'waitfor vibeOS> ' 'enter ls' 'waitfor vibeOS> ' quit > build/x.keys
echo 'vibeOS> ' > build/x.expect
scripts/qemu-check.sh -t 60 -n none -k build/x.keys -l build/x.log build/x.expect > /dev/null
tr -d '\r' < build/x.log | sed -n '/^vibeOS> echo/,$p' | grep -a '^vibeOS> .\|code\|^  A\.'
