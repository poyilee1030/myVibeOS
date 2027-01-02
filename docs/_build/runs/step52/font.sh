# setup: make
# timeout: 200
# ---
printf '%s\n' 'waitfor vibeOS> ' 'enter gfx font' 'waitfor vibeOS> ' quit > build/x.keys
echo 'vibeOS> ' > build/x.expect
scripts/qemu-check.sh -t 90 -n none -k build/x.keys -l build/x.log build/x.expect > /dev/null
tr -d '\r' < build/x.log | grep '^font' | sed -n 34p
tr -d '\r' < build/x.log | grep '^font' | sed -n 34p | python3 -c '
for b in bytes.fromhex(input().split()[1]):
    print(f"{b:08b}".replace("0", ".").replace("1", "#"))'
