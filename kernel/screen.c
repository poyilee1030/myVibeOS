/* =============================================================================
 * screen.c — 換成 1024×768 個像素，再換回 80×25 的文字（Step 52）
 * =============================================================================
 *
 * 【framebuffer】圖形模式時，畫面就是一塊記憶體：一個像素 4 bytes（0x00RRGGBB），第 y 列第 x 個在
 *  y × 一列幾 bytes ＋ x × 4。一列幾 bytes 要問顯示卡，不一定是寬 × 4。
 *
 * 【這張卡】QEMU 預設的顯示卡（1234:1111，Bochs 相容）多了一組暫存器：號碼寫進 port 0x1CE、值在 0x1CF。
 *  寬、高、一個像素幾位元寫好，再打開 ENABLE，顯示記憶體就在 PCI 的 BAR0 那裡。真的顯示卡沒有這一組，
 *  要在開機時還在 real mode 就請 BIOS（VBE）換好。
 *
 * 【換回來要還原三樣】打開 ENABLE 的時候，顯示卡會改掉幾個 VGA 暫存器，關掉時不會自己改回去；
 *  文字模式的字型與文字都放在同一塊顯示記憶體的開頭，被像素蓋掉了。所以：
 *    暫存器   進去之前全部讀出來存著
 *    字型     同上（放在第 2 個平面，一個字 32 bytes，用到前 16）。順便給程式一份：圖形模式沒有人替它畫字
 *    文字     vga.c 在 RAM 裡一直有一份，整份再畫一次
 * ========================================================================== */

#include "screen.h"
#include "file.h"
#include "io.h"
#include "keyboard.h"
#include "pci.h"
#include "print.h"
#include "process.h"
#include "signal.h"
#include "smp.h"
#include "syscall_nr.h"
#include "vga.h"

#define VBE_INDEX   0x1CE
#define VBE_DATA    0x1CF
enum { VBE_ID, VBE_WIDTH, VBE_HEIGHT, VBE_BPP, VBE_ENABLE, VBE_BANK, VBE_ROW };   /* 第 6 個：一列幾個像素 */
#define VBE_ON      0x41                       /* 打開，而且像素從 BAR0 直接看得到 */

#define WIDTH   1024
#define HEIGHT  768

#define SEQ     0x3C4                          /* VGA 的三組暫存器：也是先寫號碼、再讀寫下一個 port */
#define GFX     0x3CE
#define CRTC    0x3D4
static const struct { uint16_t port; uint8_t count; } group[3] = { { SEQ, 5 }, { GFX, 9 }, { CRTC, 25 } };

static uint32_t frame, row_bytes;              /* frame = 0：沒有這張卡 */
static int on;                                 /* 現在是圖形模式 */
static uint8_t regs[3][25];
static uint8_t glyphs[FONT_BYTES];

static uint16_t vbe_read(uint16_t n)              { outw(VBE_INDEX, n); return inw(VBE_DATA); }
static void     vbe_write(uint16_t n, uint16_t v) { outw(VBE_INDEX, n); outw(VBE_DATA, v); }

static uint8_t vga_read(uint16_t port, uint8_t n)             { outb(port, n); return inb(port + 1); }
static void    vga_reg(uint16_t port, uint8_t n, uint8_t v)   { outb(port, n); outb(port + 1, v); }

void screen_init(void) {
    const struct pci_dev *d = pci_find(0x1234, 0x1111);
    if (!d || (vbe_read(VBE_ID) & 0xFFF0) != 0xB0C0 || pci_bar_size(d, PCI_BAR0) < WIDTH * HEIGHT * 4) {
        vga_write("screen: no graphics, text only\n");
        return;
    }
    pci_write(d->dev, d->func, PCI_COMMAND, (pci_read(d->dev, d->func, PCI_COMMAND) & 0xFFFF) | PCI_CMD_MEMORY);
    frame = pci_read(d->dev, d->func, PCI_BAR0) & ~0xFu;
    vga_write("screen: video memory at ");
    print_hex32(frame);
    vga_write(", ");
    print_dec(pci_bar_size(d, PCI_BAR0) / 1024);
    vga_write(" KB\n");
}

static void save_regs(void) {
    for (int g = 0; g < 3; g++) {
        for (uint8_t n = 0; n < group[g].count; n++) regs[g][n] = vga_read(group[g].port, n);
    }
}

static void load_regs(void) {
    vga_reg(CRTC, 0x11, regs[2][0x11] & 0x7F);  /* bit 7 是 1 的時候，CRTC 的第 0–7 個寫不進去 */
    for (int g = 0; g < 3; g++) {
        for (uint8_t n = 0; n < group[g].count; n++) vga_reg(group[g].port, n, regs[g][n]);
    }
}

/* 讀或寫字型。平常 CPU 看到的是文字的兩個平面，先把第 2 個平面接到 0xA0000，做完再還原。中途不能印字 */
static void font(int write) {
    volatile uint8_t *mem = (volatile uint8_t *)0xA0000;
    vga_reg(SEQ, 2, 0x04);                     /* 寫進第 2 個平面 */
    vga_reg(SEQ, 4, 0x06);                     /* 位址不要分單雙 */
    vga_reg(GFX, 4, 0x02);                     /* 從第 2 個平面讀 */
    vga_reg(GFX, 5, 0x00);
    vga_reg(GFX, 6, 0x04);                     /* 0xA0000 起 64 KB */
    for (uint32_t i = 0; i < FONT_BYTES; i++) {
        uint32_t at = i / 16 * 32 + i % 16;
        if (write) mem[at] = glyphs[i];
        else       glyphs[i] = mem[at];
    }
    load_regs();
}

int screen_enter(struct screeninfo *info, uint8_t *to) {
    if (!frame) {
        return -ENODEV;
    }
    if (on) {
        return -EBUSY;
    }
    uint32_t irq = irq_save();
    save_regs();
    font(0);
    keyboard_set_graphic(1);
    vga_hide(1);                               /* 從這裡起印字只寫 RAM 那一份（與序列埠）*/
    vbe_write(VBE_ENABLE, 0);                  /* 開著的時候不能改大小 */
    vbe_write(VBE_WIDTH, WIDTH);
    vbe_write(VBE_HEIGHT, HEIGHT);
    vbe_write(VBE_BPP, 32);
    vbe_write(VBE_ENABLE, VBE_ON);
    row_bytes = vbe_read(VBE_ROW) * 4u;
    on = 1;
    irq_restore(irq);
    *info = (struct screeninfo){ .width = WIDTH, .height = HEIGHT, .row_bytes = row_bytes };
    for (uint32_t i = 0; i < FONT_BYTES; i++) to[i] = glyphs[i];
    return 0;
}

/* 不是只結束打開它的那一個：fork 出來的也拿著，少一個就換不回來 */
void screen_kill(void) {
    for (uint32_t i = 0; i < MAX_PROCS; i++) {
        struct process *p = process_at(i);
        if (p && p->threads && file_has_screen(p)) signal_send(p, SIGKILL);
    }
}

/* 停機之前叫這一個：別顆的程式可能還在畫（smp.c）*/
void screen_halt(void) {
    if (on) smp_halt_others();
    screen_leave();
}

void screen_leave(void) {
    uint32_t irq = irq_save();
    if (on) {
        on = 0;
        vbe_write(VBE_ENABLE, 0);
        load_regs();
        font(1);
        vga_hide(0);
        keyboard_set_graphic(0);
    }
    irq_restore(irq);
}

uint32_t screen_frame(void) { return frame; }
uint32_t screen_bytes(void) { return row_bytes * HEIGHT; }
