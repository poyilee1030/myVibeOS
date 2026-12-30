/* =============================================================================
 * pci.c — 掃描 PCI 匯流排、讀寫設定空間（Step 29）
 * =============================================================================
 *
 * 【兩個 port】設定空間不在記憶體裡。先把「要看哪裡」寫進 0xCF8，再從 0xCFC 讀寫那 4 個 byte：
 *      bit 31     1 = 這是設定空間的存取（忘了它，0xCFC 讀到的都是 0xFFFFFFFF）
 *      bit 16–23  匯流排      bit 11–15  裝置      bit 8–10  功能      bit 2–7  位移（4 的倍數）
 *  兩步之間不能被別人插進來改掉 0xCF8，所以關中斷。
 *
 * 【沒有裝置】沒有人回應的時候，讀到的每個位元都是 1。沒有一家廠商的編號是 0xFFFF，
 *  所以讀到它就是「這個位置是空的」。掃描就是把 32 個位置都問一次。
 *
 * 【一個裝置、好幾個功能】一塊晶片可以同時是 ISA 橋接器、硬碟控制器與電源管理，各佔一個功能號碼。
 *  標頭類型的 bit 7 是 1 才有功能 1–7；不看它就全部去讀的話，有些裝置會在每個功能號碼都回同一份。
 *
 * 只掃匯流排 0：QEMU 的 pc 機型只有這一條。真的機器上 PCI bridge 後面還有別的匯流排，這裡不找。
 * ========================================================================== */

#include "pci.h"
#include "io.h"
#include "print.h"
#include "vga.h"

#define CONFIG_ADDRESS 0xCF8
#define CONFIG_DATA    0xCFC
#define MAX_DEVS       256             /* 32 個裝置 × 8 個功能：匯流排 0 上再多也放得下 */

static struct pci_dev devs[MAX_DEVS];
static uint32_t ndevs;

static uint32_t address(uint32_t dev, uint32_t func, uint32_t off) {
    return 0x80000000u | dev << 11 | func << 8 | (off & 0xFC);
}

uint32_t pci_read(uint32_t dev, uint32_t func, uint32_t off) {
    uint32_t flags = irq_save();
    outl(CONFIG_ADDRESS, address(dev, func, off));
    uint32_t v = inl(CONFIG_DATA);
    irq_restore(flags);
    return v;
}

void pci_write(uint32_t dev, uint32_t func, uint32_t off, uint32_t value) {
    uint32_t flags = irq_save();
    outl(CONFIG_ADDRESS, address(dev, func, off));
    outl(CONFIG_DATA, value);
    irq_restore(flags);
}

/* pci_bar_size：BAR 的低位元是寫死的 0，佔 128 KB 的裝置只讓你改 bit 17 以上。所以寫全 1 再讀回來，
 *  還是 0 的那些位元就是大小。量的時候 BAR 裡是亂的位址，先叫裝置不要回應記憶體，量完全部放回去。
 *  寫命令暫存器時上半部填 0：那是狀態位元，寫 1 會清掉它，寫 0 沒有作用。 */
uint32_t pci_bar_size(const struct pci_dev *d, uint32_t off) {
    uint32_t bar = pci_read(d->dev, d->func, off);
    if (bar & 1) {
        return 0;                              /* bit 0 = 1：I/O port，不是記憶體 */
    }
    uint32_t flags = irq_save();
    uint32_t cmd = pci_read(d->dev, d->func, PCI_COMMAND) & 0xFFFF;
    pci_write(d->dev, d->func, PCI_COMMAND, cmd & ~(uint32_t)PCI_CMD_MEMORY);
    pci_write(d->dev, d->func, off, 0xFFFFFFFFu);
    uint32_t mask = pci_read(d->dev, d->func, off) & ~0xFu;   /* 低 4 位是旗標，不是位址 */
    pci_write(d->dev, d->func, off, bar);
    pci_write(d->dev, d->func, PCI_COMMAND, cmd);
    irq_restore(flags);
    return -mask;                              /* 0xFFFE0000 → 0x20000；沒有用到的 BAR 是 0 → 0 */
}

static const char *class_name(uint8_t class) {
    switch (class) {
    case 0x01: return "storage";
    case 0x02: return "network";
    case 0x03: return "display";
    case 0x06: return "bridge";
    }
    return "other";
}

static void print_dev(const struct pci_dev *d) {
    vga_write("  00:");
    print_hex8(d->dev);
    vga_putchar('.');
    print_dec(d->func);
    vga_putchar(' ');
    print_hex8((uint8_t)(d->vendor >> 8));
    print_hex8((uint8_t)d->vendor);
    vga_putchar(':');
    print_hex8((uint8_t)(d->device >> 8));
    print_hex8((uint8_t)d->device);
    vga_write(" class ");
    print_hex8(d->class);
    vga_putchar('.');
    print_hex8(d->subclass);
    vga_putchar(' ');
    vga_write(class_name(d->class));
    if (d->irq != 0xFF) {
        vga_write(", IRQ ");
        print_dec(d->irq);
    }
    vga_putchar('\n');
}

/* 記下一個功能；那裡沒有東西回 0 */
static int probe(uint32_t dev, uint32_t func) {
    uint32_t id = pci_read(dev, func, PCI_ID);
    if ((id & 0xFFFF) == 0xFFFF) {
        return 0;
    }
    uint32_t class = pci_read(dev, func, PCI_CLASS);
    uint32_t intr = pci_read(dev, func, PCI_INTERRUPT);
    struct pci_dev *d = &devs[ndevs++];
    d->dev = (uint8_t)dev;
    d->func = (uint8_t)func;
    d->vendor = (uint16_t)id;
    d->device = (uint16_t)(id >> 16);
    d->class = (uint8_t)(class >> 24);
    d->subclass = (uint8_t)(class >> 16);
    d->irq = (intr >> 8 & 0xFF) ? (uint8_t)intr : 0xFF;
    print_dev(d);
    return 1;
}

void pci_init(void) {
    vga_write("pci: devices on bus 0:\n");
    for (uint32_t dev = 0; dev < 32; dev++) {
        if (probe(dev, 0) && (pci_read(dev, 0, PCI_HEADER) & 0x00800000u)) {   /* 標頭類型的 bit 7：不只一個功能 */
            for (uint32_t func = 1; func < 8; func++) {
                probe(dev, func);
            }
        }
    }
}

const struct pci_dev *pci_find(uint16_t vendor, uint16_t device) {
    for (uint32_t i = 0; i < ndevs; i++) {
        if (devs[i].vendor == vendor && devs[i].device == device) {
            return &devs[i];
        }
    }
    return 0;
}
