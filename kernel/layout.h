/* =============================================================================
 * layout.h — 磁碟與低記憶體的佈局（Step 16；Step 22 起檔案系統留在硬碟上）
 * =============================================================================
 *  這幾個數字以前散在 boot.S、Makefile、pmm.c 三個地方，改一個忘了另一個就開不了機。
 *  現在只寫在這裡：boot.S 用 C preprocessor include 它，C 檔照常 include，
 *  Makefile 用 sed 從這個檔讀出 KERNEL_SECTORS、FS_SECTORS 與 SWAP_SECTORS。
 *  只能放 #define（組語檔也會 include）。
 *
 *  磁碟（每個磁區 512 bytes，LBA 從 0 起）：
 *    LBA 0                              Stage 1（boot.bin）
 *    LBA 1 .. KERNEL_SECTORS            Stage 2 + kernel（stage2.bin，補零到剛好這麼多）
 *    FS_LBA 起 FS_SECTORS 個磁區        FAT12 檔案系統（scripts/mkfat.py 從 fs/ 做出來；kernel 用 ATA 讀寫）
 *    SWAP_LBA 起 SWAP_SECTORS 個磁區    搬出來的頁（Step 36）；開機時裡面是什麼都沒關係
 *    SCRATCH_LBA（最後一個磁區）         Step 22 的寫入測試用，make 做出來是全 0
 *
 *  記憶體（第一個 1 MB，PMM 一律不配出去）：
 *    0x01000 起一頁                     被叫醒的 CPU 從這裡開始跑（Step 40；kernel/ap_boot.S 複製到這裡）
 *    0x07E00 起                         kernel（最多 KERNEL_SECTORS × 512 bytes，再加 .bss）
 *    kernel 之後                        PMM 的 bitmap（必須在 LOWMEM_LIMIT 之前）
 *    0x60000 .. 0x80000                 Step 16–21 的 RAM disk；Step 22 起不用了
 *    0x80000 .. 0x90000                 kernel_main 的堆疊（從 0x90000 往下長）
 * ========================================================================== */
#ifndef LAYOUT_H
#define LAYOUT_H

#define KERNEL_SECTORS   448          /* 224 KB：0x7E00 – 0x3FDFF（Step 51 之前是 320，只剩 4 KB）*/
#define KERNEL_LOAD_SEG  0x07E0       /* real mode 的段：0x07E0 × 16 = 0x7E00 */

#define FS_SECTORS       1024         /* 512 KB 的 FAT12（Step 52 之前是 264 KB，放不下視窗的程式），開頭 16 個磁區是日誌（Step 39；scripts/mkfat.py 的 LOG_SECTORS）*/
#define FS_LBA           (1 + KERNEL_SECTORS)          /* 449 */
#define SWAP_SECTORS     4096         /* 2 MB = 512 頁 */
#define SWAP_LBA         (FS_LBA + FS_SECTORS)         /* 1473 */
#define SCRATCH_LBA      (SWAP_LBA + SWAP_SECTORS)     /* 5569：os.img 的最後一個磁區 */

#define AP_BOOT_ADDR     0x1000       /* 對齊 4 KB、1 MB 以下：STARTUP 只帶得了頁號。E820 的地圖在 0x500–0x808，不會碰到 */
#define LOWMEM_LIMIT     0x80000      /* PMM 的 bitmap 不准超過這裡：之後是 kernel_main 的堆疊 */

#endif /* LAYOUT_H */
