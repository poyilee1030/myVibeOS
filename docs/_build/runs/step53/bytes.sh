# setup: make
# timeout: 200
# ---
sed -i 's|^    uint32_t now = pit_ticks();|&\n    if (have == 0) vga_write("[mouse]");   /* 實驗：印出每一個 byte */\n    vga_putchar(32); vga_putchar("0123456789ABCDEF"[b >> 4]); vga_putchar("0123456789ABCDEF"[b \& 15]);\n    if (have == 2) vga_putchar(10);|' kernel/mouse.c
git diff --stat kernel/ | tail -1
make > /dev/null 2>&1
printf '%s\n' 'waitfor vibeOS> ' 'mouse_move 5 0' 'sleep 0.3' 'mouse_move 0 5' 'sleep 0.3' 'mouse_move -2 -1' 'sleep 0.3' 'mouse_button 1' 'sleep 0.3' 'mouse_button 0' 'sleep 0.3' 'mouse_move 300 0' 'sleep 0.5' quit > build/x.keys
echo 'vibeOS> ' > build/x.expect
scripts/qemu-check.sh -t 60 -n none -k build/x.keys -l build/x.log build/x.expect > /dev/null
tr -d '\r' < build/x.log | sed -n '/^vibeOS> /,$p' | sed 's/^vibeOS> //'
git checkout -q kernel/
