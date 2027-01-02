/* =============================================================================
 * tcp.h — TCP：建立與結束一條連線（Step 44）、收送資料（Step 45）、等人來連（Step 48）
 * =============================================================================
 *  一條連線是兩邊各記的一份狀態。它比 fd 活得久：程式關掉之後還有 FIN 要送、要等，所以它不是 socket，
 *  socket 只是指著它；程式不要了之後的事由 netd 做完。
 * ========================================================================== */
#ifndef TCP_H
#define TCP_H

#include "types.h"

#define TCP_MAX 16                     /* 同時最多幾條，含關掉之後還在等的 */
#define LISTEN_MAX 4                   /* 同時最多在幾個 port 上聽 */

struct tcp_hdr {
    uint16_t src_port, dst_port;
    uint32_t seq, ack;                 /* 這個封包從第幾號開始；下一個要收第幾號 */
    uint8_t  off, flags;               /* off 的高 4 位：標頭有幾個 4 bytes */
    uint16_t window, sum, urgent;      /* window：我還放得下多少 */
} __attribute__((packed));

#define TCP_HLEN 20u
#define TCP_FIN  0x01
#define TCP_SYN  0x02
#define TCP_RST  0x04
#define TCP_PSH  0x08                  /* 我手上的都送完了，不用等後面的 */
#define TCP_ACK  0x10

struct tcp;
struct listener;
struct connent;

/* 給 socket.c，在 system call 裡呼叫。0 以上 = 成功，負數 = -errno */
int  tcp_connect(uint32_t ip, uint16_t port, uint16_t local, struct tcp **out);   /* 送 SYN、睡到連上或失敗 */
int  tcp_read(struct tcp *c, uint32_t ubuf, uint32_t len, uint32_t timeout);   /* 有多少拿多少；對方說完而且讀光了回 0。timeout 是幾個 tick，0 = 一直等 */
int  tcp_write(struct tcp *c, uint32_t ubuf, uint32_t len, uint32_t timeout);   /* 抄進傳送環就返回；滿了就睡，timeout 同上。對方不在了：-EPIPE，還有 SIGPIPE */
void tcp_close(struct tcp *c);         /* 程式不要了。不會睡：reap 也會呼叫它 */
int  tcp_listen(uint16_t port, uint32_t most, struct listener **out);   /* 從現在起有人連 port，握手由這裡做完；沒有人領的最多 most 條 */
int  tcp_accept(struct listener *l, struct tcp **out);   /* 領走一條；沒有就睡 */
int  tcp_waiting(const struct listener *l);   /* 有沒有人可以領（Step 55）*/
int  tcp_ready(const struct tcp *c, int out); /* 讀（寫）不用等嗎 */
void tcp_unlisten(struct listener *l); /* 不聽了：還沒有人領的都切掉。不會睡 */
int  tcp_port_used(uint16_t local);    /* 這個本機的 port 還有連線在用（包括等著消失的）*/

/* 給 netd */
void tcp_input(uint32_t src, const uint8_t *p, uint32_t len);
int  tcp_deadline(uint32_t *tick);     /* 最早到期的是哪一個 tick；沒有在等的回 0 */
void tcp_expire(void);                 /* 到期的都處理掉 */

int  tcp_list(uint32_t i, struct connent *out);   /* netstat 的第 i 格：前 LISTEN_MAX 格是在聽的，後面是連線；空的回 0 */

#endif /* TCP_H */
