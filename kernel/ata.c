/* =============================================================================
 * ata.c — ATA PIO 驅動（Step 22）
 * =============================================================================
 *  主通道的暫存器（I/O port）：
 *    0x1F0  資料（16 位元）              0x1F4  LBA 8–15
 *    0x1F1  錯誤（讀）                   0x1F5  LBA 16–23
 *    0x1F2  磁區數                       0x1F6  磁碟選擇：1110 0000 | LBA 24–27（bit 4 = 0：master）
 *    0x1F3  LBA 0–7                      0x1F7  狀態（讀）／命令（寫）
 *    0x3F6  控制（寫：bit 1 nIEN = 不要發 IRQ14）／另一個狀態（讀：讀它不會清掉中斷）
 *  狀態暫存器：BSY（bit 7）硬碟在忙，其他位元都不可信；DRQ（bit 3）資料暫存器準備好搬一個磁區；
 *  ERR（bit 0）、DF（bit 5）出錯。
 *
 *  每一次存取的順序（常見錯誤都出在這裡）：
 *    ① 等 BSY = 0（硬碟忙的時候寫暫存器會被忽略）
 *    ② 寫磁碟選擇（帶 LBA 的高 4 位），等 400 ns（讀 4 次另一個狀態暫存器）讓選擇生效
 *    ③ 寫磁區數、LBA 的低 24 位、命令
 *    ④ 每個磁區：等 BSY = 0 而且 DRQ = 1（或 ERR），搬 256 個 word
 *    ⑤ 寫入的話，最後送 CACHE FLUSH，等 BSY = 0：硬碟自己的快取寫進碟片才算寫完
 * ========================================================================== */

#include "ata.h"
#include "io.h"
#include "vga.h"
#include "print.h"

#define ATA_DATA      0x1F0
#define ATA_ERROR     0x1F1
#define ATA_COUNT     0x1F2
#define ATA_LBA0      0x1F3
#define ATA_LBA1      0x1F4
#define ATA_LBA2      0x1F5
#define ATA_DRIVE     0x1F6
#define ATA_STATUS    0x1F7
#define ATA_COMMAND   0x1F7
#define ATA_CONTROL   0x3F6
#define ATA_ALTSTATUS 0x3F6

#define ST_BSY  0x80
#define ST_DF   0x20
#define ST_DRQ  0x08
#define ST_ERR  0x01

#define CMD_READ     0x20       /* READ SECTORS（LBA28、PIO）*/
#define CMD_WRITE    0x30       /* WRITE SECTORS */
#define CMD_FLUSH    0xE7       /* CACHE FLUSH */
#define CMD_IDENTIFY 0xEC

#define SPIN_LIMIT   30000000u  /* 輪詢的上限（約 30 秒）：壞掉的硬碟不能讓 kernel 永遠卡住，但「慢」不是「壞」——
                                  * ATA 規格允許 CACHE FLUSH 超過 30 秒；原本是約 1 秒，主機的硬碟一忙就把寫檔當成失敗。
                                  * 注意 system call 裡的磁碟存取是關著中斷做的：等的這段時間計時器也停 */

static uint32_t total_sectors;
static int present;

/* 400 ns：讀 4 次另一個狀態暫存器（每次 I/O 讀約 100 ns）。選了磁碟之後，狀態要過這麼久才是新磁碟的 */
static void delay400(void) {
    for (int i = 0; i < 4; i++) {
        inb(ATA_ALTSTATUS);
    }
}

/* 等 BSY 清掉。回傳最後讀到的狀態；等太久回 0xFF */
static uint8_t wait_not_busy(void) {
    for (uint32_t i = 0; i < SPIN_LIMIT; i++) {
        uint8_t st = inb(ATA_STATUS);
        if (!(st & ST_BSY)) {
            return st;
        }
    }
    return 0xFF;
}

/* 等一個磁區的資料準備好：BSY = 0 之後看 DRQ；ERR 或 DF 就是失敗 */
static int wait_drq(void) {
    uint8_t st = wait_not_busy();
    if (st == 0xFF || (st & (ST_ERR | ST_DF)) || !(st & ST_DRQ)) {
        return -1;
    }
    return 0;
}

/* ①②③：選磁碟、填磁區數與 LBA、送命令 */
static int issue(uint8_t cmd, uint32_t lba, uint8_t count) {
    if (wait_not_busy() == 0xFF) {
        return -1;
    }
    outb(ATA_DRIVE, (uint8_t)(0xE0 | ((lba >> 24) & 0x0F)));   /* LBA 模式、master、LBA 的 24–27 位 */
    delay400();
    outb(ATA_COUNT, count);                                    /* 0 表示 256 個；這裡最多送 255 */
    outb(ATA_LBA0, (uint8_t)lba);
    outb(ATA_LBA1, (uint8_t)(lba >> 8));
    outb(ATA_LBA2, (uint8_t)(lba >> 16));
    outb(ATA_COMMAND, cmd);
    delay400();                                                /* 硬碟要一點時間才把 BSY 舉起來：太早讀狀態會讀到舊的 */
    return 0;
}

static int in_range(uint32_t lba, uint32_t count) {
    return present && lba < total_sectors && count <= total_sectors - lba;   /* lba + count 可能溢位：這樣寫不會 */
}

/* Step 36：一個命令要送好幾個暫存器、再搬資料，中間不能換人。以前只有拿著 fat_lock 的人會用硬碟；現在搬頁也會，
 * 而且可能在任何人要記憶體的時候。所以關中斷做：反正是輪詢，本來就沒有在等中斷 */
static int read_sectors(uint32_t lba, uint32_t count, void *buf) {
    uint8_t *p = buf;
    while (count) {
        uint8_t n = count > 255 ? 255 : (uint8_t)count;
        if (issue(CMD_READ, lba, n) != 0) {
            return -1;
        }
        for (uint8_t i = 0; i < n; i++) {
            if (wait_drq() != 0) {                 /* ④ 每個磁區都要等：硬碟一個一個準備 */
                return -1;
            }
            insw(ATA_DATA, p, ATA_SECTOR_SIZE / 2);
            delay400();                            /* 搬完一個磁區，狀態要過一下才是下一個磁區的 */
            p += ATA_SECTOR_SIZE;
        }
        lba += n;
        count -= n;
    }
    return 0;
}

static int write_sectors(uint32_t lba, uint32_t count, const void *buf) {
    const uint8_t *p = buf;
    while (count) {
        uint8_t n = count > 255 ? 255 : (uint8_t)count;
        if (issue(CMD_WRITE, lba, n) != 0) {
            return -1;
        }
        for (uint8_t i = 0; i < n; i++) {
            if (wait_drq() != 0) {                 /* 硬碟要的時候才給：DRQ = 1 表示它在等下一個磁區 */
                return -1;
            }
            outsw(ATA_DATA, p, ATA_SECTOR_SIZE / 2);
            delay400();
            p += ATA_SECTOR_SIZE;
        }
        lba += n;
        count -= n;
    }
    /* 最後一個磁區送出去之後，硬碟還在處理（BSY）：這時送的命令會被忽略。先等它、看它有沒有出錯 */
    uint8_t st = wait_not_busy();
    return st == 0xFF || (st & (ST_ERR | ST_DF)) ? -1 : 0;
}

static int flush(void) {
    /* ⑤ 硬碟收下資料就回報完成，資料可能還在它自己的快取裡；斷電就沒了。flush 之後才算寫進去 */
    outb(ATA_COMMAND, CMD_FLUSH);
    delay400();
    uint8_t st = wait_not_busy();
    return (st == 0xFF || (st & (ST_ERR | ST_DF))) ? -1 : 0;
}

int ata_read(uint32_t lba, uint32_t count, void *buf) {
    uint32_t irq = irq_save();
    int r = in_range(lba, count) ? read_sectors(lba, count, buf) : -1;
    irq_restore(irq);
    return r;
}

int ata_write_fast(uint32_t lba, uint32_t count, const void *buf) {
    uint32_t irq = irq_save();
    int r = in_range(lba, count) ? write_sectors(lba, count, buf) : -1;
    irq_restore(irq);
    return r;
}

int ata_write(uint32_t lba, uint32_t count, const void *buf) {
    uint32_t irq = irq_save();
    int r = in_range(lba, count) && write_sectors(lba, count, buf) == 0 ? flush() : -1;
    irq_restore(irq);
    return r;
}

int ata_flush(void) {
    uint32_t irq = irq_save();
    int r = present ? flush() : -1;
    irq_restore(irq);
    return r;
}

uint32_t ata_sectors(void) {
    return total_sectors;
}

/* IDENTIFY 回來的字串每個 word 的兩個 byte 是反的（高位元組在前），還用空白補滿 */
static void print_ata_string(const uint16_t *w, uint32_t words) {
    char s[41];
    uint32_t n = 0;
    for (uint32_t i = 0; i < words && n + 1 < sizeof s; i++) {
        s[n++] = (char)(w[i] >> 8);
        s[n++] = (char)(w[i] & 0xFF);
    }
    while (n && s[n - 1] == ' ') {
        n--;
    }
    s[n] = 0;
    vga_write(s);
}

int ata_init(void) {
    outb(ATA_CONTROL, 0x02);                       /* nIEN：不要 IRQ14，我們用輪詢 */
    if (inb(ATA_STATUS) == 0xFF) {                 /* 浮接的匯流排讀到 0xFF：沒有控制器或沒有硬碟 */
        vga_write("ata: no disk on the primary channel\n");
        return -1;
    }
    if (issue(CMD_IDENTIFY, 0, 0) != 0 || inb(ATA_STATUS) == 0) {   /* 狀態 0：這個位置沒有硬碟 */
        vga_write("ata: no primary master\n");
        return -1;
    }
    if (wait_not_busy() == 0xFF) {                 /* BSY 還在的時候其他暫存器都不可信 */
        vga_write("ata: primary master does not answer\n");
        return -1;
    }
    if (inb(ATA_LBA1) || inb(ATA_LBA2)) {          /* 不是 0：ATAPI（光碟機）或 SATA，不是 ATA 硬碟 */
        vga_write("ata: primary master is not an ATA disk\n");
        return -1;
    }
    if (wait_drq() != 0) {
        vga_write("ata: IDENTIFY failed\n");
        return -1;
    }
    uint16_t id[256];
    insw(ATA_DATA, id, 256);
    total_sectors = (uint32_t)id[60] | ((uint32_t)id[61] << 16);   /* LBA28 能定址的磁區數 */
    if (!(id[49] & (1 << 9)) || total_sectors == 0) {
        vga_write("ata: disk does not support LBA\n");
        return -1;
    }
    present = 1;
    vga_write("ata: primary master \"");
    print_ata_string(id + 27, 20);                 /* 型號：word 27–46，40 個字元 */
    vga_write("\", ");
    print_dec(total_sectors);
    vga_write(" sectors (");
    print_dec(total_sectors / 2);
    vga_write(" KB), LBA28, polling\n");
    return 0;
}
