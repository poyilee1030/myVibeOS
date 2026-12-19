/* =============================================================================
 * stage2.ld — Linker Script：把 Stage 2 trampoline + C kernel 連結成一塊
 * =============================================================================
 *
 * Stage 1 用 int 0x13 把這整塊讀到實體位址 0x7E00 再 ljmp 跳進去，
 * 所以這裡把起始位址設在 0x7E00，所有標籤/函式位址才會算對。
 *
 *   0x7C00 ~ 0x7DFF  Stage 1 bootloader（512 bytes）
 *   0x7E00 ~ ...     ← Stage 2 trampoline + C kernel（本檔連結的內容）
 *
 * 【兩個關鍵設計】
 *  1. .text.boot 必須排在最前面：stage2.S 把進入點 _stage2 放在這個 section，
 *     而 Stage 1 是 ljmp 到「0x7E00 這個位址」，所以 0x7E00 的第一個 byte 一定要是
 *     _stage2。把 .text.boot 列在 .text 之前就能保證這件事。
 *  2. 匯出 __bss_start / __bss_end：C 假設 .bss（未初始化全域變數）一開始是 0，
 *     但裸機沒人幫忙清。stage2.S 會用這兩個邊界符號把 .bss 範圍清零。
 * =============================================================================
 */

ENTRY(_stage2)

SECTIONS {
    . = 0x7E00;

    .text : {
        *(.text.boot)       /* stage2 進入點，必須在最前面 → 落在 0x7E00 */
        *(.text)            /* 其餘程式碼，含 C kernel */
    }

    .rodata : { *(.rodata) *(.rodata.*) }   /* 唯讀資料，如 C 的字串常數 */
    .data   : { *(.data) }                   /* 有初值的全域變數 */

    .bss : {
        __bss_start = .;
        *(.bss)
        *(COMMON)
        __bss_end = .;
    }

    __kernel_end = .;       /* kernel（程式、資料、.bss）到這裡為止；Step 9 的 PMM 把 bitmap 放在這之後 */

    /* 丟掉編譯器附帶、開機用不到的 section，讓 objcopy 出來的純二進位乾淨 */
    /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame) }
}
