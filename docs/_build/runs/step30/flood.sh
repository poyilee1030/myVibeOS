# setup: make
# timeout: 120
# ---
python3 - <<'PY'
p = 'kernel/kernel.c'
s = open(p).read()
old = '    uint32_t pid = t->pid;\n    run_others(2);\n    int blocked = t->state == TASK_BLOCKED;\n    vga_write("[test] e1000: receiver'
assert old in s
s = s.replace('static int e1000_selftest(uint32_t frames_before) {', '''static uint32_t lab_n;
static void lab_count(const uint8_t *f, uint32_t len) { (void)f; (void)len; lab_n++; }

static int e1000_selftest(uint32_t frames_before) {''')
old = '    struct task *t = task_spawn("receiver", receiver, 1);'
s = s.replace(old, '''    e1000_send(arp_ask, sizeof arp_ask);                        /* 實驗：送 60 個，兩秒都不收 */
    run_others(150);
    for (int i = 1; i < 60; i++) e1000_send(arp_ask, sizeof arp_ask);
    run_others(50);
    struct e1000_stats lab;
    e1000_get_stats(&lab);
    vga_write("[lab] 60 sent, nobody receives for 2 s; the card dropped "); print_dec(lab.rx_missed); vga_putchar('\\n');
    uint32_t n = e1000_poll(lab_count);
    vga_write("[lab] one e1000_poll handles "); print_dec(n); vga_putchar('\\n');
    e1000_get_stats(&lab);
    vga_write("[lab] after the poll: received "); print_dec(lab_n); vga_write(", dropped by the card "); print_dec(lab.rx_missed); vga_putchar('\\n');
''' + old)
open(p, 'w').write(s)
PY
make > /dev/null 2>&1
echo '[test] PASS: e1000' > build/x.expect
scripts/qemu-check.sh -t 60 -k tests/pmm-high.keys -l build/x.log build/x.expect | sed -n 1p
tr -d '\r' < build/x.log | grep '^.lab'
echo '--- give the slots back one at a time ---'
python3 - <<'PY'
p = 'kernel/e1000.c'
s = open(p).read()
old = '        } while (e1000_rx_ready());'
assert old in s
open(p, 'w').write(s.replace(old, '        } while (0);'))      # 實驗：每處理一格就推一次 tail
PY
make > /dev/null 2>&1
scripts/qemu-check.sh -t 60 -k tests/pmm-high.keys -l build/y.log build/x.expect | sed -n 1p
tr -d '\r' < build/y.log | grep '^.lab'
git checkout kernel/
