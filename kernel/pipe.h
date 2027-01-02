/* =============================================================================
 * pipe.h — 行程之間的管線（Step 27）
 * =============================================================================
 *  kernel 裡的一個環狀緩衝區，一頭寫、一頭讀。只有 file.c 用：每一端是一個開檔物件。
 *    讀：空的就睡；空的而且寫端已經關了，回 0（檔尾）
 *    寫：滿了就睡，全部寫完才回來；讀端已經關了，回 -EPIPE（寫了一部分就回那個數字）
 * ========================================================================== */
#ifndef PIPE_H
#define PIPE_H

#include "types.h"

#define PIPE_SIZE 512                  /* 2 的次方：位置用 & 取餘數 */

struct pipe;

struct pipe *pipe_create(void);                                      /* 兩端都開著；heap 不夠回 0 */
int  pipe_read(struct pipe *p, uint32_t ubuf, uint32_t len);         /* ubuf 是使用者的位址；中斷要關著 */
int  pipe_write(struct pipe *p, uint32_t ubuf, uint32_t len);
int  pipe_ready(struct pipe *p, int write_end);                      /* 現在讀（寫）不用等嗎；讀到檔尾、寫給沒有人讀的也不用等（Step 55）*/
void pipe_close(struct pipe *p, int write_end);                      /* 關掉一端、叫醒另一端；兩端都關了就釋放 */

#endif /* PIPE_H */
