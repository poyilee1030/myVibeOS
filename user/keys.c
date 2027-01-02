/* =============================================================================
 * keys.c — 按鍵事件變成字（Step 54）
 * ========================================================================== */
#include "keys.h"
#include "keymap.h"

int key_char(struct keys *k, const struct event *e) {
    int code = e->code, held = e->x != EV_UP;
    if (e->type != EV_KEY) return -1;
    switch (code) {
    case 0x2A: k->shift = held ? k->shift | 1 : k->shift & ~1; return -1;    /* 左右分開記：放開一邊，另一邊還按著 */
    case 0x36: k->shift = held ? k->shift | 2 : k->shift & ~2; return -1;
    case 0x1D: k->ctrl  = held ? k->ctrl  | 1 : k->ctrl  & ~1; return -1;
    case 0x9D: k->ctrl  = held ? k->ctrl  | 2 : k->ctrl  & ~2; return -1;
    case 0x3A: k->caps ^= e->x == EV_DOWN; return -1;                         /* 按著不放的重送不算 */
    }
    if (!held) return -1;
    if (code & 0x80) {                                                        /* 前面有 0xE0 的：只有數字鍵盤的 Enter 與 / 打得出字 */
        return code == 0x9C ? '\n' : code == 0xB5 ? '/' : -1;
    }
    int letter = keymap[code] >= 'a' && keymap[code] <= 'z';
    if (letter && k->ctrl) return keymap[code] & 31;
    int c = (letter ? !k->shift != !k->caps : k->shift) ? keymap_shift[code] : keymap[code];
    return c ? c : -1;
}
