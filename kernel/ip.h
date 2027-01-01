/* =============================================================================
 * ip.h — IP：標頭、檢查和、下一站是誰（Step 32）
 * ========================================================================== */
#ifndef IP_H
#define IP_H

#include "types.h"
#include "net.h"

#define IP_HLEN  20u
#define IP_ICMP  1
#define IP_TCP   6                     /* Step 44 */
#define IP_UDP   17                    /* Step 33 */
#define IP_MTU   1500u                 /* Ethernet 一次最多裝這麼多；不切片，所以這就是一個 IP 封包的上限 */
#define IP_SPACE (ETH_HLEN + IP_HLEN)  /* 送出去的緩衝區，前面要空下來的 bytes */

struct ip_hdr {
    uint8_t  ver_len, tos;             /* 高 4 位是版本 4，低 4 位是標頭有幾個 4 bytes */
    uint16_t len, id, frag;            /* len：標頭加內容；frag：切片用的 */
    uint8_t  ttl, proto;
    uint16_t sum;
    uint32_t src, dst;
} __attribute__((packed));

/* frame 從 Ethernet 標頭開始，前 IP_SPACE bytes 這裡填；len 只算後面的內容。
 * ip_send 可能睡著（問 MAC），給 system call 用：0、-EHOSTUNREACH、-EINTR、-ENOBUFS。
 * ip_reply 不會睡，給 netd 用：MAC 不在表裡就放棄 */
int  ip_send(uint32_t dst, int proto, uint8_t *frame, uint32_t len);
int  ip_reply(uint32_t dst, int proto, uint8_t *frame, uint32_t len);
int  ip_ready(uint32_t dst, uint8_t mac[6]);            /* 只問下一站的 MAC，不送：之後就能一直用 ip_reply（Step 45）。會睡；回傳值和 ip_send 一樣 */
void ip_input(const uint8_t *p, uint32_t len);          /* 線上收到的：Ethernet 標頭之後的部分 */
int  ip_one_machine(uint32_t ip);                       /* 這個位址能代表一台機器嗎（不是 0、本機、多播、廣播）*/

/* 檢查和：sum_add 可以分段加（除了最後一段，長度都要是偶數），sum_end 收尾，結果直接放進欄位，不用 htons */
uint32_t sum_add(uint32_t sum, const void *p, uint32_t len);
uint16_t sum_end(uint32_t sum);
uint32_t sum_pseudo(uint32_t src, uint32_t dst, int proto, uint32_t len);   /* UDP 與 TCP 一起算的假標頭：兩邊的位址、協定、長度 */

/* 送給自己的 TCP 先排在這裡，由 netd 拿（Step 44）*/
int  ip_loop_ready(void);
void ip_loop_poll(void);

#endif /* IP_H */
