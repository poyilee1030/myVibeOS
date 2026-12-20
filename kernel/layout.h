/* =============================================================================
 * layout.h — 磁碟與低記憶體的佈局（Step 16）
 * =============================================================================
 *  這幾個數字以前散在 boot.S、Makefile、pmm.c 三個地方，改一個忘了另一個就開不了機。
 *  現在只寫在這裡：boot.S 用 C preprocessor include 它，C 檔照常 include，
 *  Makefile 用 sed 從這個檔讀出 KERNEL_SECTORS 與 RAMDISK_SECTORS。
 *  只能放 #define（組語檔也會 include）。
 *
 *  磁碟（每個磁區 512 bytes，LBA 從 0 起）：
 *    LBA 0                              Stage 1（boot.bin）
 *    LBA 1 .. KERNEL_SECTORS            Stage 2 + kernel（stage2.bin，補零到剛好這麼多）
 *    之後 RAMDISK_SECTORS 個磁區        FAT12 檔案系統映像（scripts/mkfat.py 從 fs/ 做出來）
 *
 *  記憶體（第一個 1 MB，PMM 一律不配出去）：
 *    0x07E00 起                         kernel（最多 KERNEL_SECTORS × 512 bytes，再加 .bss）
 *    kernel 之後                        PMM 的 bitmap（必須在 RAMDISK_ADDR 之前）
 *    RAMDISK_ADDR ..                    RAM disk：Stage 1 把檔案系統映像整個讀到這裡
 *    0x80000 .. 0x90000                 kernel_main 的堆疊（從 0x90000 往下長）
 * ========================================================================== */
#ifndef LAYOUT_H
#define LAYOUT_H

#define KERNEL_SECTORS   128          /* 64 KB：0x7E00 – 0x17DFF */
#define KERNEL_LOAD_SEG  0x07E0       /* real mode 的段：0x07E0 × 16 = 0x7E00 */

#define RAMDISK_ADDR     0x60000      /* 128 KB：0x60000 – 0x7FFFF */
#define RAMDISK_SEG      0x6000
#define RAMDISK_SECTORS  256

#endif /* LAYOUT_H */
