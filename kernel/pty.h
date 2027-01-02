/* =============================================================================
 * pty.h — 終端機：前景屬於它；以及假的終端機 pseudo-terminal（Step 56）
 * =============================================================================
 *  一對 fd。程式那一頭（slave）和主控台一樣：read 拿到打的字，write 把字印出去。
 *  終端機那一頭（master）的另一邊是一個普通的程式：它 write 的是「使用者打的字」，read 到的是「要印的字」。
 * ========================================================================== */
#ifndef PTY_H
#define PTY_H

#include "types.h"

struct tty {
    uint32_t foreground;            /* 前景的 pgid：在這個終端機按 Ctrl+C，送給這一組；0 = 還沒有 */
};
extern struct tty console_tty;      /* 真的鍵盤與螢幕 */

struct pty;

struct pty *pty_create(void);                                          /* 兩頭都開著；heap 不夠回 0 */
struct tty *pty_tty(struct pty *p);
int  pty_read(struct pty *p, int master, uint32_t ubuf, uint32_t len);   /* 沒有就睡；另一頭關了，讀完之後回 0 */
int  pty_write(struct pty *p, int master, uint32_t ubuf, uint32_t len);
void pty_print(struct pty *p, const char *s);                          /* kernel 自己要說的話。放不下就算了，不等 */
int  pty_ready(struct pty *p, int master, int out);                    /* 不用等嗎（poll.c）*/
void pty_close(struct pty *p, int master);                             /* 這一頭沒有人了；兩頭都沒有就釋放 */

#endif /* PTY_H */
