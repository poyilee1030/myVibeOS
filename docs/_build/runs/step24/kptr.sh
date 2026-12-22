# setup: make
# timeout: 60
# ---
sed -i 's|w\[1 + i\] = text + a->off\[i\];|w[1 + i] = (uint32_t)\&a->text[a->off[i]];   /* 實驗：填 kernel 緩衝區的位址 */|' kernel/elf.c
make > /dev/null 2>&1
echo '[test] PASS: argv' > build/x.expect
scripts/qemu-check.sh -t 14 -l build/x.log build/x.expect | head -n 1
tr -d '\r' < build/x.log | grep -a -A 3 -m 1 '^elf: ARGS.ELF'
git checkout kernel/elf.c
