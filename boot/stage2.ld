/* =============================================================================
 * stage2.ld — Stage 2 的 Linker Script
 * =============================================================================
 *
 * Stage 1 把 stage2 載入到實體位址 0x7E00 後跳進去執行，
 * 所以這裡要把 stage2 的所有 section 連結到 0x7E00，
 * 程式內的標籤（msg_hello、msg_sector2 等）位址才會算對。
 *
 * 為什麼是 0x7E00？
 *   0x7C00 ~ 0x7DFF  Stage 1 bootloader（512 bytes）
 *   0x7E00 ~ ...     ← Stage 2 緊接其後（不覆蓋 IVT/BDA/bootloader）
 *
 * 把所有輸入 section 都收進 .text，是因為 objcopy -O binary 會把整個 .text
 * 攤平成純二進位；stage2.S 也只用到一個 section。
 * =============================================================================
 */

SECTIONS {
    . = 0x7E00;
    .text : {
        *(.text)
        *(.rodata)
        *(.data)
        *(.bss)
    }
}
