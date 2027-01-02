/* =============================================================================
 * keys.h — 按鍵事件變成字（Step 54；user/keys.c）
 * =============================================================================
 *  主控台的字是 kernel 翻好的；圖形模式拿到的是「哪個鍵按下、哪個鍵放開」，要自己翻。用的是同一張表（kernel/keymap.h）。
 * ========================================================================== */
#ifndef KEYS_H
#define KEYS_H

#include "ulib.h"

struct keys { int shift, ctrl, caps; };                   /* 現在按著什麼；一開始全部是 0 */

/* 這件事打出哪幾個 byte（方向鍵是 ESC 開頭的一串；按著 Ctrl 的字母是 1 到 26），回傳幾個；0 = 放開、Shift 之類沒有字的 */
#define KEY_BYTES 4
int key_bytes(struct keys *k, const struct event *e, char out[KEY_BYTES]);

#endif /* KEYS_H */
