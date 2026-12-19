# timeout: 60
# ---
sed -i 's|^    uint32_t after = virt_to_phys(0xC0000000u);$|&  vga_write("[tlb] read 0xc0000000 after unmap: "); print_hex32(*(volatile uint32_t *)0xC0000000u); vga_putchar(10);|' kernel/kernel.c
make > /dev/null 2>&1
timeout 4 qemu-system-x86_64 -drive format=raw,file=build/os.img -display none -serial file:build/serial.log > /dev/null 2>&1
grep -a -A1 '^\[tlb\]' build/serial.log
sed -i '/不清 TLB 的話/{n;s|^    __asm__ volatile ("invlpg (%0)" : : "r"(virt) : "memory");$|    // 實驗：不 invlpg|}' kernel/paging.c
make > /dev/null 2>&1
timeout 4 qemu-system-x86_64 -drive format=raw,file=build/os.img -display none -serial file:build/serial.log > /dev/null 2>&1
grep -a '^\[tlb\]' build/serial.log
git checkout kernel/kernel.c kernel/paging.c
