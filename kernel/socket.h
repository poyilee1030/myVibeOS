/* =============================================================================
 * socket.h — socket：讓 ring 3 的程式收送封包的門（Step 32）
 * =============================================================================
 *  一個 socket 是一種開檔物件，所以 fork、dup2、結束時自動關掉都沿用 file.c。只有 file.c 與收封包的那一邊用。
 *    connect 記住對方；write 一次就是一個封包；read 一次拿一個封包（放不下的部分不要了）。
 *  Step 44：SOCK_TCP 是例外，connect 真的去敲門，連線本身在 tcp.c。
 * ========================================================================== */
#ifndef SOCKET_H
#define SOCKET_H

#include "types.h"

struct socket;

/* 前五個都在 system call 裡（中斷關著）呼叫。回傳 0 以上 = 成功，負數 = -errno */
int  sock_create(int kind, uint32_t timeout_ms, struct socket **out);
int  sock_connect(struct socket *s, uint32_t ip, uint32_t port);
int  sock_bind(struct socket *s, uint32_t port);        /* Step 48：自己選 port。只有 TCP */
int  sock_listen(struct socket *s, uint32_t most);      /* 從現在起有人連得上；還沒有人領的最多 most 條 */
int  sock_accept(struct socket *s, struct socket **out);   /* 領走一條，變成一個新的 socket；沒有就睡 */
int  sock_read(struct socket *s, uint32_t ubuf, uint32_t len);
int  sock_write(struct socket *s, uint32_t ubuf, uint32_t len);
int  sock_ready(struct socket *s, int out);   /* 現在讀（寫）不用等嗎（Step 55）*/
void sock_close(struct socket *s);     /* 連同還沒讀的封包一起釋放。不會睡：reap 也會呼叫它 */

/* 收到一個給 local（ping 的識別碼、UDP 的 port）、從 peer 來的封包：抄一份放進它的佇列、叫醒在等的人。沒有這個 socket 就丟掉 */
void sock_deliver(int kind, uint16_t local, uint32_t peer, uint16_t peer_port, const uint8_t *data, uint32_t len);

#endif /* SOCKET_H */
