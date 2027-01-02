/* =============================================================================
 * mouse.c — PS/2 滑鼠：三個 byte 湊成一次移動（Step 53）
 * =============================================================================
 *
 * 【接在哪裡】8042 有兩個埠，第一個接鍵盤，第二個接滑鼠（IRQ12）。兩邊的 byte 都從 port 0x60 出來，
 *  狀態的 bit 5 說這一個是誰的。所以平常讀 0x60 的只有一個地方（keyboard.c 的 keyboard_irq），分好再交過來。
 *  例外是開機時打開它的那一段：一問一答，中斷關著，自己讀。
 *
 * 【一次回報三個 byte】
 *      第一個  bit 0、1、2 左、右、中鍵按著；bit 3 永遠是 1；bit 4、5 是 x、y 的正負號；bit 6、7 動太多了，數字不能信
 *      第二個  x 動了多少（低 8 位元），往右是正的
 *      第三個  y 動了多少，往「上」是正的：和畫面相反
 *  滑鼠只說動了多少，不說在哪裡。位置是程式自己加出來的。
 *
 * 【對齊】少收一個 byte，之後每三個一組就全部切錯。兩個辦法一起用：
 *    第一個 byte 的 bit 3 一定是 1，bit 6、7 不會同時是 1。不是這樣就不是第一個，丟掉。
 *      只看 bit 3 不夠：−1 到 −8 是 0xFF 到 0xF8，bit 3 也是 1，滑鼠一直慢慢往左的時候就一直錯下去，還會多出三個按下的鍵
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
#define CMD_DISABLE_AUX  0xA7
#define CMD_ENABLE_AUX   0xA8
#define CMD_STOP_KBD     0xAD
#define CMD_START_KBD    0xAE
#define CMD_TO_MOUSE     0xD4        /* 下一個寫到 0x60 的 byte 交給滑鼠 */
#define CONFIG_IRQ12     0x02
#define CONFIG_KBD_OFF   0x10        /* 1 = 第一個埠的時脈停著 */
#define CONFIG_AUX_OFF   0x20        /* 1 = 第二個埠的 */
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
    if (have == 0 && (!(b & 0x08) || (b & 0xC0) == 0xC0)) {
        return;                      /* 不可能是第一個 */
    }
    packet[have++] = b;
    if (have < 3) {
        return;
    }
    have = 0;
    uint8_t f = packet[0];
    if (f & 0xC0) {
        return;                      /* 動太多了：整個不算。按鈕變了的話，下一次還看得到 */
    }
    int dx = packet[1] - (f & 0x10 ? 256 : 0), dy = packet[2] - (f & 0x20 ? 256 : 0);
    if (dx || dy) input_move(dx, -dy);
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

/* 讀一個回答；from 是 ST_AUX 就要滑鼠的，0 是 8042 自己的。另一種不是回答，丟掉 */
static int answer(uint8_t from) {
    for (int i = 0; i < 16; i++) {
        if (wait_status(ST_OUTFULL, ST_OUTFULL) != 0) {
            return -1;
        }
        uint8_t st = inb(PS2_STATUS), b = inb(PS2_DATA);
        if ((st & ST_AUX) == from) return b;
    }
    return -1;
}

static int write_config(int c) {
    return send(PS2_STATUS, CMD_WRITE_CONFIG) == 0 ? send(PS2_DATA, (uint8_t)c) : -1;
}

static int tell_mouse(uint8_t command) {
    return send(PS2_STATUS, CMD_TO_MOUSE) == 0 && send(PS2_DATA, command) == 0 && answer(ST_AUX) == MOUSE_ACK ? 0 : -1;
}

void ps2_pretend(int from_mouse, uint8_t b) {
    send(PS2_STATUS, from_mouse ? 0xD3 : 0xD2);
    send(PS2_DATA, b);
    wait_status(ST_OUTFULL, ST_OUTFULL);
}

/* 【先請鍵盤停一下】8042 自己的回答和鍵盤的 byte 長得一樣，分不出來：剛好有人按鍵的話，按鍵碼會被當成設定檔，改一個位元再寫回去，
 *  鍵盤的中斷、時脈、翻譯就全部關掉了。所以先停掉鍵盤那個埠，把已經送到的收好，再開始問；鍵盤自己會把這段時間的按鍵留著 */
int mouse_start(void) {
    uint32_t irq = irq_save();       /* 一問一答：中斷開著的話，回答會被 handler 讀走 */
    int ok = 0, config = -1;
    if (inb(PS2_STATUS) != 0xFF && send(PS2_STATUS, CMD_STOP_KBD) == 0) {
        keyboard_irq(0);             /* 已經在門口的 */
        if (send(PS2_STATUS, CMD_READ_CONFIG) == 0) config = answer(0);
    }
    if (config >= 0) {
        config &= ~CONFIG_KBD_OFF;   /* 剛才停掉的不算。其他的照原樣：鍵盤的中斷與翻譯也在這裡面 */
        ok = send(PS2_STATUS, CMD_ENABLE_AUX) == 0 && write_config((config | CONFIG_IRQ12) & ~CONFIG_AUX_OFF) == 0
             && tell_mouse(MOUSE_DEFAULTS) == 0 && tell_mouse(MOUSE_REPORT) == 0;
        if (!ok) {                   /* 沒有滑鼠。埠開著、中斷卻沒有人收的話，之後插上一個，它的第一個 byte 就塞在門口，鍵盤也進不來了 */
            write_config(config);
            send(PS2_STATUS, CMD_DISABLE_AUX);
            for (int i = 0; i < 16 && inb(PS2_STATUS) & ST_OUTFULL; i++) inb(PS2_DATA);
        }
    }
    if (ok) irq_set_handler(12, keyboard_irq);
    send(PS2_STATUS, CMD_START_KBD);
    irq_restore(irq);
    return ok ? 0 : -1;
}

void mouse_init(void) {
    vga_write(mouse_start() == 0 ? "mouse: PS/2 mouse on IRQ 12\n" : "mouse: none\n");
}
