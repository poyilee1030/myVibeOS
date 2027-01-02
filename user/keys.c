/* =============================================================================
 * keys.c — 按鍵事件變成字（Step 54）
 * ========================================================================== */
#include "keys.h"
#include "keymap.h"

int key_bytes(struct keys *k, const struct event *e, char out[KEY_BYTES]) {
    int code = e->code, held = e->x != EV_UP;
    if (e->type != EV_KEY) return 0;
    switch (code) {
    case 0x2A: k->shift = held ? k->shift | 1 : k->shift & ~1; return 0;    /* 左右分開記：放開一邊，另一邊還按著 */
    case 0x36: k->shift = held ? k->shift | 2 : k->shift & ~2; return 0;
    case 0x1D: k->ctrl  = held ? k->ctrl  | 1 : k->ctrl  & ~1; return 0;
    case 0x9D: k->ctrl  = held ? k->ctrl  | 2 : k->ctrl  & ~2; return 0;
    case 0x3A: k->caps ^= e->x == EV_DOWN; return 0;                         /* 按著不放的重送不算 */
    }
    if (!held) return 0;
    return key_text(code, k->shift, k->caps, k->ctrl, out);
}
