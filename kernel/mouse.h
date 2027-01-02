/* =============================================================================
 * mouse.h — PS/2 滑鼠（Step 53）
 * ========================================================================== */
#ifndef MOUSE_H
#define MOUSE_H

#include "types.h"

int  mouse_start(void);             /* 下面那個的本體：0 = 滑鼠會說話了 */
void ps2_pretend(int from_mouse, uint8_t b);   /* 測試用：請 8042 假裝滑鼠或鍵盤送來一個 byte */
void mouse_init(void);              /* 打開 8042 的第二個埠，叫滑鼠開始回報。沒有滑鼠就印一行，什麼都不做 */
void mouse_byte(uint8_t b);         /* 從 0x60 讀到一個屬於滑鼠的 byte（keyboard.c 分好的）*/

#endif /* MOUSE_H */
