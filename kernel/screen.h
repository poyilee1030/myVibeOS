/* =============================================================================
 * screen.h — 圖形模式：一塊像素、一個 fd（Step 52）
 * =============================================================================
 *  kernel 不畫圖。它只換模式、把顯示記憶體交給一個程式，那個程式結束時換回文字。
 * ========================================================================== */
#ifndef SCREEN_H
#define SCREEN_H

#include "types.h"

struct screeninfo;

void     screen_init(void);                         /* 找顯示卡。要在 pci_init 之後 */
int      screen_enter(struct screeninfo *info, uint8_t *font);   /* 換成圖形。0、-ENODEV 沒有這張卡、-EBUSY 有人在用。font 是 4096 bytes */
void     screen_kill(void);                         /* 結束每一個拿著畫面的行程（Ctrl+Alt+Backspace；Step 53）*/
void     screen_halt(void);                         /* 停機之前：別顆都停住，再換回文字 */
void     screen_leave(void);                        /* 換回文字；本來就是文字的話什麼都不做 */
uint32_t screen_frame(void);                        /* 顯示記憶體的實體位址 */
uint32_t screen_bytes(void);                        /* 整個畫面幾個 bytes */

#endif /* SCREEN_H */
