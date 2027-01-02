/* =============================================================================
 * input.c — 事件的佇列（Step 53）
 * =============================================================================
 *
 * 【滿了怎麼辦】程式一時沒有來讀，佇列會滿。三種事件不一樣重要：
 *    移動     只有加起來的結果重要。上一件還沒被拿走的也是移動，就併進去，所以一直動滑鼠不會塞滿
 *    按下     丟了就是沒按到，再按一次就好。可是丟了「按下」，之後的「放開」也要丟，不然程式看到一個沒按過的鍵放開
 *    放開     不能丟：程式會以為那個鍵一直按著，之後每個字都變大寫
 *  所以收下一個「按下」的時候，就替它的「放開」留一格：空格比「還欠幾個放開」多，才收別的。
 *
 *  全部在關中斷、拿著大鎖的時候做：中斷處理與 system call 都是。
 * ========================================================================== */

#include "input.h"
#include "io.h"
#include "poll.h"
#include "syscall_nr.h"
#include "wait.h"

#define EVENTS 256u                            /* 2 的次方 */
#define BUTTON 256u                            /* 滑鼠的按鈕接在 256 個鍵後面，同一張表 */

static struct event ring[EVENTS];
static uint32_t head, tail;                    /* 一直往上加；head − tail = 有幾件 */
static uint8_t  held[BUTTON + 8];              /* 真的按著 */
static uint8_t  down[BUTTON + 8];              /* 告訴過程式「按下」，還沒告訴它「放開」*/
static int      listening;
static uint32_t owed;                          /* down 裡有幾個 1：要替它們留的格子 */
static uint32_t dropped;
static struct wait_queue readers;

static uint32_t room(void) { return EVENTS - (head - tail); }

static void push(uint32_t type, uint32_t code, int x, int y) {
    ring[head++ % EVENTS] = (struct event){ (uint16_t)type, (uint16_t)code, (int16_t)x, (int16_t)y };
    wake_all(&readers);
    poll_changed();
}

static void press(uint32_t type, uint32_t code, uint32_t slot, int is_down) {
    int before = held[slot];
    held[slot] = (uint8_t)is_down;
    if (!listening) {
        return;
    }
    if (!is_down) {
        if (down[slot]) {                      /* 沒有說過「按下」的，放開也不說 */
            down[slot] = 0;
            owed--;
            push(type, code, EV_UP, 0);
        }
    } else if (down[slot]) {                   /* 按著不放，鍵盤一直重送 */
        if (room() > owed) push(type, code, EV_AGAIN, 0);
        else               dropped++;
    } else if (before) {
        return;                                /* 換模式之前就按著，或那一次「按下」丟掉了：這是重送，不是剛按的 */
    } else if (room() > owed + 1) {            /* 自己一格，它的放開一格 */
        down[slot] = 1;
        owed++;
        push(type, code, EV_DOWN, 0);
    } else {
        dropped++;
    }
}

void input_key(uint32_t code, int is_down)      { press(EV_KEY, code, code & 255, is_down); }
void input_button(uint32_t button, int is_down) { press(EV_BUTTON, button, BUTTON + (button & 7), is_down); }

void input_move(int dx, int dy) {
    if (!listening) return;
    struct event *last = &ring[(head - 1) % EVENTS];
    if (head != tail && last->type == EV_MOVE) {
        int x = last->x + dx, y = last->y + dy;
        if (x == (int16_t)x && y == (int16_t)y) {
            last->x = (int16_t)x;
            last->y = (int16_t)y;
            return;
        }
    }
    if (room() > owed) push(EV_MOVE, 0, dx, dy);
    else               dropped++;
}

void input_listen(int on) {
    listening = on;
    head = tail = owed = 0;
    for (uint32_t i = 0; i < sizeof down; i++) down[i] = 0;
}

int input_take(struct event *e) {
    if (head == tail) {
        return 0;
    }
    *e = ring[tail++ % EVENTS];
    return 1;
}

int      input_ready(void)   { return head != tail; }
int      input_wait(void)    { return sleep_on_intr(&readers); }
uint32_t input_dropped(void) { return dropped; }
