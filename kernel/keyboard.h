/* =============================================================================
 * keyboard.h — PS/2 鍵盤驅動的公開介面（Step 8）
 * =============================================================================
 *  分成兩半（「中斷收資料、主迴圈慢慢處理」，Step 7 計時器的同一套分工）：
 *    中斷那一半：IRQ1 進來時從 port 0x60 讀一個 scancode，原封不動放進環狀緩衝區。
 *    主迴圈那一半：keyboard_getchar() 從緩衝區拿 scancode，追蹤 Shift / Caps Lock，
 *                  查表翻成 ASCII。
 * ========================================================================== */
#ifndef KEYBOARD_H
#define KEYBOARD_H

#include "types.h"

struct regs;

#define KBD_BUF_SIZE 64   /* 環狀緩衝區大小（2 的次方，取餘數可以用 & 代替 %）*/

/* 統計數字，給驗收與教學用（keyboard_stats 填）*/
struct kbd_stats {
    uint32_t scancodes;   /* 主迴圈從緩衝區拿到的 scancode 總數 */
    uint32_t makes;       /* 其中「按下」（bit 7 = 0）的個數 */
    uint32_t breaks;      /* 其中「放開」（bit 7 = 1）的個數 */
    uint32_t dropped;     /* 緩衝區滿了、IRQ1 只好丟掉的個數 */
    uint32_t resyncs;     /* 主迴圈讀到「丟過 byte 的位置」、把修飾鍵狀態歸零的次數 */
};

void keyboard_init(void);          /* 清掉控制器裡殘留的 byte、掛上 IRQ1（要先 irq_install）*/
void keyboard_irq(struct regs *r); /* IRQ1 與 IRQ12 共用：把 8042 裡等著的都讀完，分給鍵盤或滑鼠（Step 53）*/
void keyboard_byte(uint8_t sc);    /* 鍵盤送來的一個 byte */
void keyboard_set_graphic(int on); /* 1 = 圖形模式：按鍵變成事件（input.c），不進主控台，Ctrl+C 也不是 signal（Step 53）*/
int  keyboard_graphic(void);
int  keyboard_ready(void);         /* 現在要一個字，不用等嗎（Step 55）*/
int  keyboard_getchar(void);       /* 取下一個字元；緩衝區裡已經沒有能變成字元的 scancode 時回 -1 */
int  keyboard_wait(void);          /* 睡到 IRQ1 再收到 scancode（中斷要關著；Step 25）；被 signal 打斷 -EINTR */
void keyboard_stats(struct kbd_stats *out);
uint32_t keyboard_trace(uint8_t *out, uint32_t max);  /* 複製開機以來最早的 max 個 scancode，回傳個數 */

#endif /* KEYBOARD_H */
