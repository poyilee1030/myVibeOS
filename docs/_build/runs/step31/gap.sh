# setup: make
# timeout: 150
# ---
python3 - <<'PY'
k = 'kernel/kernel.c'
s = open(k).read()
old = 'static int arp_selftest(void) {'
s = s.replace(old, '''static void lab_task(void) {                                 // 量一個真的會睡著的 task 問一次要多久
    uint8_t mac[6];
    uint32_t t0 = pit_ticks();
    int r = arp_resolve(NET_GATEWAY, mac);
    vga_write("[lab] arp_resolve returned "); print_code(r); vga_write(" after "); print_dec((pit_ticks() - t0) * 10); vga_write(" ms\\n");
}

''' + old, 1)
old = '    int ok = show_resolve(NET_GATEWAY'
assert old in s
s = s.replace(old, '''    int32_t c;
    struct task *lab = task_spawn("lab", lab_task, 1);
    task_wait(lab->pid, &c);
''' + old, 1)
open(k, 'w').write(s)
PY
make > /dev/null 2>&1
echo '[test] PASS: arp' > build/x.expect
scripts/qemu-check.sh -t 60 -k tests/pmm-high.keys -l build/x.log build/x.expect > /dev/null
tr -d '\r' < build/x.log | grep '^.lab'
echo '--- a gap between asking and sleeping ---'
python3 - <<'PY'
p = 'kernel/arp.c'
s = open(p).read()
old = '        r = sleep_on_until(&answered'
assert old in s
open(p, 'w').write(s.replace(old, '        __asm__ volatile ("sti; nop; nop; cli");             // 實驗：問完到睡著之間，開一下中斷\n' + old))
PY
make > /dev/null 2>&1
scripts/qemu-check.sh -t 60 -k tests/pmm-high.keys -p build/x.pcap -l build/x.log build/x.expect > /dev/null
tr -d '\r' < build/x.log | grep '^.lab'
git checkout kernel/
