/* =============================================================================
 * mouse.h — PS/2 滑鼠（Step 53）
 * ========================================================================== */
#ifndef MOUSE_H
#define MOUSE_H

#include "types.h"

void mouse_init(void);              /* 打開 8042 的第二個埠，叫滑鼠開始回報。沒有滑鼠就印一行，什麼都不做 */
void mouse_byte(uint8_t b);         /* 從 0x60 讀到一個屬於滑鼠的 byte（keyboard.c 分好的）*/

#endif /* MOUSE_H */
