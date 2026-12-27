#!/bin/bash
# Step 18 的實驗（真的 i686-elf-gcc）：直接寫常數進 CR0、收回 W 之後不 invlpg、兩道防線都拿掉。用法：bash run.sh > run.out
export PATH="$HOME/opt/cross/bin:$PATH"
R=$(git rev-parse --show-toplevel); T=$(mktemp -d); mkdir $T/o; git -C "$R" archive e10ec0e | tar x -C $T/o
b(){ cp -r $T/o $T/$1; cd $T/$1; }
q(){ make 2>&1 | grep rror; timeout $1 qemu-system-x86_64 -drive format=raw,file=build/os.img -display none -serial file:s.log $2 >/dev/null 2>&1; tr -d '\r' < s.log > s.txt; }
# 收回 W 之後，kernel 再直接寫一次同一頁
again(){ python3 - <<'P'
p='kernel/kernel.c'; s=open(p).read()
m="    int r_ro   = copy_to_user(UA_RO, &val, 4);"
s=s.replace(m,"""    uint32_t first = wp_err; wp_err = NO_FAULT;                   /* 實驗：收回 W 之後，再直接寫一次 */
    isr_set_handler(14, wp_probe);
    *(volatile uint32_t *)UA_RO = 0x22222222u;
    isr_set_handler(14, wp_old);
    vga_write(wp_err == NO_FAULT ? "[tlb] write after removing W: no #PF, value " : "[tlb] write after removing W: #PF, then value ");
    print_hex32(*(volatile uint32_t *)UA_RO); vga_putchar(10);
    wp_err = first; pte = pd_lookup(pd, UA_RO); pd_map(pd, UA_RO, pte, pte & 0xFFF & ~PG_WRITE);
"""+m,1); open(p,'w').write(s)
P
}
( b cr0; sed -i 's/^    cr0 |= CR0_WP;$/    cr0 = CR0_WP;/' kernel/paging.c; make >/dev/null 2>&1; (sleep 6; echo info registers; echo quit) | timeout 10 qemu-system-x86_64 -drive format=raw,file=build/os.img -display none -serial file:s.log -monitor stdio 2>/dev/null | grep -aoE '^CR0=[0-9a-f]+' > r; sed -n '/paging is on/,$p' s.log | tr -d '\r\0' | cut -c1-90 | head -8; echo "6 秒後：$(cat r)" ) > $T/1 2>&1 &
( b inv;  again; q 12; grep -a '^\[tlb\]\|: uaccess$' s.txt ) > $T/2 2>&1 &
( b noinv; again; python3 - <<'P'
p='kernel/paging.c'; s=open(p).read(); a=s.index("int pd_map("); i='        __asm__ volatile ("invlpg (%0)" : : "r"(virt) : "memory");\n'; k=s.index(i,a); s=s[:k]+'        (void)0;\n'+s[k+len(i):]; open(p,'w').write(s)
P
q 12; grep -a '^\[tlb\]\|: uaccess$' s.txt ) > $T/3 2>&1 &
( b both; sed -i 's|^    cr0 \|= CR0_WP;$||' kernel/paging.c; sed -i 's|user_range_ok(udst, len, 1)|user_range_ok(udst, len, 0)|' kernel/uaccess.c; q 12; grep -a 'copy_to_user(0x40000000\|: uaccess$' s.txt ) > $T/4 2>&1 &
wait
echo '== cr0 = CR0_WP（不是 |=）'; cat $T/1; echo '== 拿掉 W，有 invlpg（原本的程式）'; cat $T/2; echo '== 拿掉 W，沒有 invlpg'; cat $T/3; echo '== 不開 WP，也不查 W'; cat $T/4
rm -rf $T
