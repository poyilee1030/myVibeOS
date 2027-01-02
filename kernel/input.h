/* =============================================================================
 * input.h — 圖形模式的輸入：按鍵與滑鼠排成同一條事件的佇列（Step 53）
 * =============================================================================
 *  文字模式的主控台要的是「字」，圖形程式要的是「發生了什麼事」：哪個鍵按下、哪個鍵放開、滑鼠動了多少，
 *  照發生的順序。送的人在中斷裡（keyboard.c、mouse.c），拿的人是 read(畫面的 fd)。
 * ========================================================================== */
#ifndef INPUT_H
#define INPUT_H

#include "types.h"

struct event;

/* 下面三個在文字模式也要呼叫：換過去的時候，才知道哪些鍵早就按著了 */
void input_key(uint32_t code, int down);       /* 按下（重送也算）或放開 */
void input_button(uint32_t button, int down);
void input_move(int dx, int dy);
void input_listen(int on);                     /* 換模式：1 = 有人要事件了，從空的開始。0 的時候只記得哪些鍵按著 */
int  input_ready(void);                        /* 有沒有東西可拿 */
int  input_take(struct event *e);              /* 拿最早的一件；沒有回 0 */
int  input_wait(void);                         /* 睡到有新的（中斷要關著）；被 signal 打斷 -EINTR */
uint32_t input_dropped(void);                  /* 佇列滿了、沒有收下的件數 */

#endif /* INPUT_H */
