/* =============================================================================
 * e1000.c — Intel 82540EM 網卡驅動：MMIO、描述符環、中斷（Step 30）
 * =============================================================================
 *
 * 【暫存器】BAR0 起的 128 KB。映射到 0xF0000000、關掉快取，之後就是一般的 32 位元讀寫；
 *  一定要 volatile：每一次讀寫都有作用，編譯器不能省、不能換順序。
 *
 * 【兩個環】收一個、送一個。環是記憶體裡的一個陣列，每格 16 bytes，寫著「緩衝區在哪個實體位址、多長、做完了沒」。
 *      head：網卡做到哪裡（網卡推）      tail：驅動給到哪裡（驅動推）
 *  head 到 tail 之間（不含 tail）是網卡的，其餘是驅動的。推 tail 就是「這些給你了」。
 *  head = tail 表示網卡手上一格都沒有，所以兩個環都永遠留一格：不然「全給了」和「都沒給」長得一樣。
 *
 * 【DMA】網卡不經過 CPU，自己讀寫這些記憶體。它不認得分頁，描述符裡、環的起點都要填實體位址。
 *  向 pmm_alloc_frame 要（4 MB 以內，虛擬 = 實體），不用 kmalloc：heap 的虛擬位址不是實體位址。
 *
 * 【中斷】PCI 的中斷是電位觸發的：網卡一直拉著線，直到驅動讀了 ICR。handler 只做兩件事：讀 ICR、叫醒等封包的人。
 *  封包由醒來的那個 task 處理，不在中斷裡做。
 * ========================================================================== */

#include "e1000.h"
#include "io.h"
#include "irq.h"
#include "paging.h"
#include "pci.h"
#include "pmm.h"
#include "print.h"
#include "vga.h"

#define REGS_VIRT 0xF0000000u          /* heap（0xE0000000 起 4 MB）之後都是空的 */

/* 暫存器的位移 */
#define CTRL   0x0000                  /* 控制 */
#define ICR    0x00C0                  /* 為什麼中斷；讀了就清掉，線也跟著放開 */
#define IMS    0x00D0                  /* 寫 1 打開那一種中斷 */
#define IMC    0x00D8                  /* 寫 1 關掉 */
#define RCTL   0x0100                  /* 接收控制 */
#define TCTL   0x0400                  /* 傳送控制 */
#define TIPG   0x0410                  /* 封包之間要空多久 */
#define RDBAL  0x2800                  /* 接收環：起點（低、高）、長度、head、tail */
#define RDBAH  0x2804
#define RDLEN  0x2808
#define RDH    0x2810
#define RDT    0x2818
#define TDBAL  0x3800                  /* 傳送環：一樣五個 */
#define TDBAH  0x3804
#define TDLEN  0x3808
#define TDH    0x3810
#define TDT    0x3818
#define MPC    0x4010                  /* 因為沒有空格丟掉幾個；讀了歸零 */
#define MTA    0x5200                  /* 多播表，128 個 */
#define RAL    0x5400                  /* 自己的 MAC：低 4 bytes */
#define RAH    0x5404                  /*              高 2 bytes */

#define CTRL_SLU   0x00000040u         /* 連線 */
#define CTRL_RST   0x04000000u         /* 重置；做完自己變回 0 */
#define RCTL_EN    0x00000002u
#define RCTL_BAM   0x00008000u         /* 收廣播 */
#define RCTL_SECRC 0x04000000u         /* 不要把結尾的 CRC 交進來。緩衝區大小的欄位是 0 = 2048 */
#define TCTL_EN    0x00000002u
#define TCTL_PSP   0x00000008u         /* 太短的自動補到 64 bytes */
#define TCTL_CT    (0x0Fu << 4)        /* 碰撞時重試幾次、碰撞窗口：手冊建議的值 */
#define TCTL_COLD  (0x40u << 12)
#define TIPG_COPPER 0x0060200Au        /* 手冊給銅線的建議值 */
#define INT_RXO    0x00000040u         /* 環滿了，丟掉了 */
#define INT_RXT0   0x00000080u         /* 收到封包 */

struct rx_desc {                       /* 網卡規定的格式，16 bytes */
    uint32_t addr, addr_high;
    uint16_t len, checksum;
    uint8_t  status, errors;
    uint16_t special;
} __attribute__((packed));

struct tx_desc {
    uint32_t addr, addr_high;
    uint16_t len;
    uint8_t  cso, cmd;
    uint8_t  status, css;
    uint16_t special;
} __attribute__((packed));

#define DESC_DD    0x01                /* 狀態：這一格網卡做完了 */
#define RX_EOP     0x02                /* 狀態：封包在這一格結束 */
#define TX_EOP     0x01                /* 命令：封包在這一格結束 */
#define TX_IFCS    0x02                /* 命令：替我加上 CRC */
#define TX_RS      0x08                /* 命令：送完了把 DD 設成 1 */

#define NRX 32u                        /* 環的長度要是 128 bytes 的倍數 = 8 格的倍數 */
#define NTX 8u
#define BUFS_PER_FRAME (PAGE_SIZE / E1000_BUF_SIZE)
#define NBUF_FRAMES ((NRX + NTX) / BUFS_PER_FRAME)

static volatile struct rx_desc *rx;    /* 兩個環放在同一個頁框裡 */
static volatile struct tx_desc *tx;
static uint32_t rx_next, tx_next;      /* 下一格要看的、下一格要用的 */
static uint8_t  mac[6];
static int      present;
static struct e1000_stats stats;

struct wait_queue e1000_rxq;

static uint32_t reg_read(uint32_t off) {
    return *(volatile uint32_t *)(REGS_VIRT + off);
}

static void reg_write(uint32_t off, uint32_t v) {
    *(volatile uint32_t *)(REGS_VIRT + off) = v;
}

/* 前面對記憶體的寫入要先做完，才能推 tail：網卡一看到 tail 就會去讀那一格。
 *  x86 的 CPU 不會把一般的寫入排到後面這一筆之後；要擋的是編譯器。 */
static void before_tail(void) {
    __asm__ volatile ("" : : : "memory");
}

static void e1000_irq(struct regs *r) {
    (void)r;
    uint32_t why = reg_read(ICR);      /* 讀了才會放開中斷線 */
    stats.irqs++;
    if (why & (INT_RXT0 | INT_RXO)) {
        wake_all(&e1000_rxq);
    }
}

/* 環一個頁框、緩衝區每個頁框兩格。要不到就把要到的還回去 */
static int alloc_rings(void) {
    uint32_t frames[1 + NBUF_FRAMES];
    for (uint32_t i = 0; i < 1 + NBUF_FRAMES; i++) {
        frames[i] = pmm_alloc_frame();
        if (frames[i] == 0 || frames[i] >= IDENTITY_LIMIT) {
            for (uint32_t j = 0; j <= i; j++) {
                if (frames[j]) pmm_free_frame(frames[j]);
            }
            return -1;
        }
    }
    for (uint32_t i = 0; i < PAGE_SIZE; i++) {
        ((uint8_t *)frames[0])[i] = 0;
    }
    rx = (volatile struct rx_desc *)frames[0];
    tx = (volatile struct tx_desc *)(frames[0] + NRX * sizeof(struct rx_desc));
    for (uint32_t i = 0; i < NRX + NTX; i++) {
        uint32_t buf = frames[1 + i / BUFS_PER_FRAME] + (i % BUFS_PER_FRAME) * E1000_BUF_SIZE;
        if (i < NRX) {
            rx[i].addr = buf;
        } else {
            tx[i - NRX].addr = buf;
            tx[i - NRX].status = DESC_DD;      /* 還沒用過 = 可以用 */
        }
    }
    return 0;
}

int e1000_init(void) {
    const struct pci_dev *d = pci_find(E1000_VENDOR, E1000_DEVICE);
    if (!d) {
        vga_write("e1000: no card, no network\n");
        return -1;
    }
    uint32_t cmd = pci_read(d->dev, d->func, PCI_COMMAND) & 0xFFFF & ~(uint32_t)PCI_CMD_MASTER;
    pci_write(d->dev, d->func, PCI_COMMAND, cmd);   /* 第一件事：不准它碰記憶體。從網路開機的話，之前的人可能還開著接收 */
    if (d->irq == 0 || d->irq > 15 || irq_get_handler(d->irq)) {   /* BIOS 沒有分配，或那條線有人用了：蓋掉的話，壞的是別人 */
        vga_write("e1000: its interrupt line cannot be used\n");
        return -1;
    }
    uint32_t bar = pci_read(d->dev, d->func, PCI_BAR0) & ~0xFu, size = pci_bar_size(d, PCI_BAR0);
    if (bar == 0 || size == 0) {       /* 照樣映射的話，寫暫存器寫到的是實體位址 0 開始的記憶體 */
        vga_write("e1000: BIOS gave its registers no address\n");
        return -1;
    }
    for (uint32_t off = 0; off < size; off += PAGE_SIZE) {
        if (map_page(REGS_VIRT + off, bar + off, PG_WRITE | PG_NOCACHE) != 0) {
            vga_write("e1000: no frame for the page table\n");
            return -1;
        }
    }
    cmd |= PCI_CMD_MEMORY;
    pci_write(d->dev, d->func, PCI_COMMAND, cmd);

    reg_write(IMC, 0xFFFFFFFFu);
    reg_write(CTRL, reg_read(CTRL) | CTRL_RST);
    uint32_t tries = 0;
    do {
        inb(0x80);                     /* 約 1 微秒；重置完才能碰其他暫存器 */
    } while ((reg_read(CTRL) & CTRL_RST) && ++tries < 100000);
    if (tries == 100000) {             /* 壞掉的卡，或根本讀不到（全部是 1）*/
        vga_write("e1000: the card does not come out of reset\n");
        return -1;
    }
    pci_write(d->dev, d->func, PCI_COMMAND, cmd | PCI_CMD_MASTER);   /* 重置完了，才准它自己讀寫記憶體 */
    reg_write(IMC, 0xFFFFFFFFu);       /* 重置可能又打開了 */
    reg_read(ICR);
    reg_write(CTRL, reg_read(CTRL) | CTRL_SLU);

    uint32_t lo = reg_read(RAL), hi = reg_read(RAH);   /* 網卡重置時自己從 EEPROM 讀進來的 */
    for (int i = 0; i < 4; i++) {
        mac[i] = (uint8_t)(lo >> (8 * i));
    }
    mac[4] = (uint8_t)hi;
    mac[5] = (uint8_t)(hi >> 8);
    for (uint32_t i = 0; i < 128; i++) {
        reg_write(MTA + 4 * i, 0);
    }

    if (alloc_rings() != 0) {
        vga_write("e1000: no frames for the rings\n");
        return -1;
    }
    reg_write(RDBAL, (uint32_t)rx);    /* 實體位址：在一對一映射裡，兩者一樣 */
    reg_write(RDBAH, 0);
    reg_write(RDLEN, NRX * sizeof(struct rx_desc));
    reg_write(RDH, 0);
    reg_write(RDT, NRX - 1);           /* 0 到 30 給網卡，留一格 */
    reg_write(TDBAL, (uint32_t)tx);
    reg_write(TDBAH, 0);
    reg_write(TDLEN, NTX * sizeof(struct tx_desc));
    reg_write(TDH, 0);
    reg_write(TDT, 0);                 /* 還沒有東西要送 */

    present = 1;
    irq_set_handler(d->irq, e1000_irq);   /* 先有人接，才打開中斷 */
    reg_write(IMS, INT_RXT0 | INT_RXO);
    reg_write(TIPG, TIPG_COPPER);
    reg_write(TCTL, TCTL_EN | TCTL_PSP | TCTL_CT | TCTL_COLD);
    reg_write(RCTL, RCTL_EN | RCTL_BAM | RCTL_SECRC);

    vga_write("e1000: registers at ");
    print_hex32(REGS_VIRT);
    vga_write(", MAC ");
    for (int i = 0; i < 6; i++) {
        if (i) vga_putchar(':');
        print_hex8(mac[i]);
    }
    vga_write(", IRQ ");
    print_dec(d->irq);
    vga_write(", ");
    print_dec(NRX);
    vga_write(" receive and ");
    print_dec(NTX);
    vga_write(" transmit buffers\n");
    return 0;
}

int e1000_present(void) {
    return present;
}

const uint8_t *e1000_mac(void) {
    return mac;
}

/* 誰都可以送（system call、kernel thread），所以整段關著中斷：抄進一格、填好、推 tail */
int e1000_send(const void *frame, uint32_t len) {
    if (!present || len == 0 || len > ETH_MAX) {
        return -1;
    }
    uint32_t flags = irq_save();
    volatile struct tx_desc *d = &tx[tx_next];
    if (!(tx[(tx_next + 1) % NTX].status & DESC_DD)) {   /* 下一格還沒送完：現在這一格是要留著的那一格，不能用 */
        stats.tx_busy++;
        irq_restore(flags);
        return -1;
    }
    uint8_t *buf = (uint8_t *)d->addr;
    for (uint32_t i = 0; i < len; i++) {
        buf[i] = ((const uint8_t *)frame)[i];
    }
    d->len = (uint16_t)len;
    d->status = 0;
    d->cmd = TX_EOP | TX_IFCS | TX_RS;
    tx_next = (tx_next + 1) % NTX;
    before_tail();
    reg_write(TDT, tx_next);
    stats.sent++;
    irq_restore(flags);
    return 0;
}

int e1000_rx_ready(void) {
    return present && (rx[rx_next].status & DESC_DD);
}

/* 一批一批還：環裡有的全部處理完，才推一次 tail。一格一格還也對，但每還一格網卡就只有一格可以用，
 *  後面排著的封包一起擠過來，擠不下的就丟了 */
uint32_t e1000_poll(void (*fn)(const uint8_t *frame, uint32_t len)) {
    uint32_t n = 0;
    while (e1000_rx_ready()) {
        uint32_t last;
        do {
            volatile struct rx_desc *d = &rx[rx_next];
            if ((d->status & RX_EOP) && d->errors == 0) {
                stats.received++;
                fn((const uint8_t *)d->addr, d->len);
            } else {
                stats.rx_bad++;
            }
            d->status = 0;             /* 清掉 DD，不然繞一圈回來會把舊的當成新的 */
            last = rx_next;
            rx_next = (rx_next + 1) % NRX;
            n++;
        } while (e1000_rx_ready());
        before_tail();
        reg_write(RDT, last);          /* 還到這一格為止：tail 指到它，它自己是留著的那一格 */
    }
    return n;
}

void e1000_get_stats(struct e1000_stats *out) {
    uint32_t flags = irq_save();
    if (present) {
        stats.rx_missed += reg_read(MPC);
    }
    *out = stats;
    irq_restore(flags);
}
