# timeout: 120
# ---
cat > /tmp/a20probe.S <<'PROBE'
/* a20_probe：寫 FFFF:0510（= 0x100500），看 0000:0500 有沒有跟著變 */
.code16                         /* 插在檔案後半的 .code32 之後，要自己切回 16-bit */
a20_probe:
    pushw   %ds
    pushw   %es
    xorw    %ax, %ax
    movw    %ax, %ds            /* DS = 0x0000 */
    notw    %ax
    movw    %ax, %es            /* ES = 0xFFFF */
    movb    0x0500, %bl         /* 先存 0x000500 原本的值 */
    movb    $0x00, 0x0500       /* 0x000500 = 0x00 */
    movb    $0xFF, %es:0x0510   /* 0x100500 = 0xFF */
    movb    0x0500, %al         /* 讀回 0x000500 */
    movb    %bl, 0x0500
    popw    %es
    popw    %ds
    movw    $msg_a20_on, %si
    cmpb    $0xFF, %al
    jne     1f
    movw    $msg_a20_off, %si
1:  call    rm_print
    ret
msg_a20_on:  .asciz "A20 probe: 0x100500 and 0x000500 are different -> A20 on\r\n"
msg_a20_off: .asciz "A20 probe: writing 0x100500 changed 0x000500 -> wrapped, A20 off\r\n"
PROBE
sed -i '/^    call    enable_a20/a\    call    a20_probe' boot/stage2.S
sed -i '/^msg_rm:/e cat /tmp/a20probe.S' boot/stage2.S
make > /dev/null
timeout 3 qemu-system-x86_64 -drive format=raw,file=build/os.img -nographic > build/boot.log 2>&1
grep -a -E 'A20 probe|PM\]' build/boot.log
