/* =============================================================================
 * mouse.c — PS/2 滑鼠：三個 byte 湊成一次移動（Step 53）
 * =============================================================================
 *
 * 【接在哪裡】8042 有兩個埠，第一個接鍵盤，第二個接滑鼠（IRQ12）。兩邊的 byte 都從 port 0x60 出來，
 *  狀態的 bit 5 說這一個是誰的。所以讀 0x60 的只有一個地方（keyboard.c 的 ps2_irq），分好再交過來。
 *
 * 【一次回報三個 byte】
 *      第一個  bit 0、1、2 左、右、中鍵按著；bit 3 永遠是 1；bit 4、5 是 x、y 的正負號；bit 6、7 動太多了，數字不能信
 *      第二個  x 動了多少（低 8 位元），往右是正的
 *      第三個  y 動了多少，往「上」是正的：和畫面相反
 *  滑鼠只說動了多少，不說在哪裡。位置是程式自己加出來的。
 *
 * 【對齊】少收一個 byte，之後每三個一組就全部切錯。兩個辦法一起用：
 *    第一個 byte 的 bit 3 一定是 1，不是的話就不是第一個，丟掉
 *    三個 byte 是連著來的。上一個已經過了 GAP 個 tick，就表示剛才那一組少了，從頭開始
 * ========================================================================== */

#include "mouse.h"
#include "input.h"
#include "io.h"
#include "irq.h"
#include "keyboard.h"
#include "pit.h"
#include "vga.h"

#define PS2_DATA     0x60
#define PS2_STATUS   0x64            /* 讀：狀態；寫：給 8042 自己的命令 */
#define ST_OUTFULL   0x01            /* 0x60 有一個 byte 等著讀 */
#define ST_INFULL    0x02            /* 上次寫的還沒被拿走：先不要再寫 */
#define ST_AUX       0x20            /* 那個 byte 是滑鼠的 */

#define CMD_READ_CONFIG  0x20
#define CMD_WRITE_CONFIG 0x60
#define CMD_ENABLE_AUX   0xA8
#define CMD_TO_MOUSE     0xD4        /* 下一個寫到 0x60 的 byte 交給滑鼠 */
#define CONFIG_IRQ12     0x02
#define CONFIG_AUX_OFF   0x20        /* 1 = 第二個埠的時脈停著 */
#define MOUSE_DEFAULTS   0xF6
#define MOUSE_REPORT     0xF4        /* 動了就自己說，不用問 */
#define MOUSE_ACK        0xFA

#define GAP 3                        /* 30 ms */

static uint8_t packet[3];
static uint32_t have, last_tick;
static uint8_t buttons;

void mouse_byte(uint8_t b) {
    uint32_t now = pit_ticks();
    if (have && now - last_tick > GAP) have = 0;
    last_tick = now;
    if (have == 0 && !(b & 0x08)) {
        return;                      /* 不可能是第一個 */
    }
    packet[have++] = b;
    if (have < 3) {
        return;
    }
    have = 0;
    if (!keyboard_graphic()) {
        buttons = 0;
        return;                      /* 文字模式沒有人要 */
    }
    uint8_t f = packet[0];
    if (!(f & 0xC0)) {
        int dx = packet[1] - (f & 0x10 ? 256 : 0), dy = packet[2] - (f & 0x20 ? 256 : 0);
        if (dx || dy) input_move(dx, -dy);
    }
    for (uint32_t i = 0; i < 3; i++) {   /* 先動再按：按下的時候，滑鼠已經在那裡了 */
        if ((f ^ buttons) >> i & 1) input_button(i, f >> i & 1);
    }
    buttons = f & 7;
}

/* 等 8042 準備好。沒有這顆晶片的機器，狀態讀到的是 0xFF，所以都有上限 */
static int wait_status(uint8_t mask, uint8_t want) {
    for (uint32_t i = 0; i < 100000; i++) {
        if ((inb(PS2_STATUS) & mask) == want) return 0;
    }
    return -1;
}

static int send(uint16_t port, uint8_t v) {
    if (wait_status(ST_INFULL, 0) != 0) {
        return -1;
    }
    outb(port, v);
    return 0;
}

/* 讀一個回答。等的時候可能剛好有人按鍵盤：那個 byte 不是回答，交給鍵盤，不能丟 */
static int answer(uint8_t from) {
    for (int i = 0; i < 16; i++) {
        if (wait_status(ST_OUTFULL, ST_OUTFULL) != 0) {
            return -1;
        }
        uint8_t st = inb(PS2_STATUS), b = inb(PS2_DATA);
        if ((st & ST_AUX) == from) return b;
        if (!(st & ST_AUX)) keyboard_byte(b);
    }
    return -1;
}

static int tell_mouse(uint8_t command) {
    return send(PS2_STATUS, CMD_TO_MOUSE) == 0 && send(PS2_DATA, command) == 0 && answer(ST_AUX) == MOUSE_ACK ? 0 : -1;
}

void mouse_init(void) {
    uint32_t irq = irq_save();       /* 一問一答：中斷開著的話，回答會被 IRQ1 的 handler 讀走 */
    int ok = 0, config;
    if (inb(PS2_STATUS) != 0xFF && send(PS2_STATUS, CMD_ENABLE_AUX) == 0
        && send(PS2_STATUS, CMD_READ_CONFIG) == 0 && (config = answer(0)) >= 0
        && send(PS2_STATUS, CMD_WRITE_CONFIG) == 0
        && send(PS2_DATA, (uint8_t)((config | CONFIG_IRQ12) & ~CONFIG_AUX_OFF)) == 0) {   /* 其他的照原樣：鍵盤的中斷與翻譯也在這裡面 */
        ok = tell_mouse(MOUSE_DEFAULTS) == 0 && tell_mouse(MOUSE_REPORT) == 0;
    }
    if (ok) irq_set_handler(12, keyboard_irq);
    irq_restore(irq);
    vga_write(ok ? "mouse: PS/2 mouse on IRQ 12\n" : "mouse: none\n");
}
