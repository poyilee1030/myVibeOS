# setup: make
# timeout: 200
# ---
cat > build/x.keys <<'K'
waitfor vibeOS> 
enter edit sum.c
waitfor new file
enter int a[] = { 3, 1, 4, 1, 5 };
enter int main() {
enter     int sum = 0
enter     for (int i = 0; i < 5; i++) sum += a[i];
enter     puts("sum ");
enter     putd(sum);
enter     putc('\n');
enter }
sendkey ctrl-s
waitfor saved, bytes: 
sendkey ctrl-q
waitfor vibeOS> 
enter cc lib.c sum.c sum.elf
waitfor vibeOS> 
enter edit sum.c 3
waitfor line 3 of
sendkey end
type ;
sendkey ctrl-s
waitfor saved, bytes: 
sendkey ctrl-q
waitfor vibeOS> 
enter cc lib.c sum.c sum.elf
waitfor vibeOS> 
enter sum
waitfor vibeOS> 
quit
K
echo 'vibeOS> ' > build/x.expect
scripts/qemu-check.sh -t 90 -n none -k build/x.keys -l build/x.log build/x.expect > /dev/null
tr -d '\r' < build/x.log | grep -a '^sum\|vibeOS> [a-z]' | sed 's/.*vibeOS> /vibeOS> /'
