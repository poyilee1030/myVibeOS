/* =============================================================================
 * arp.h — 用 IP 位址問出 MAC 位址（Step 31）
 * ========================================================================== */
#ifndef ARP_H
#define ARP_H

#include "pit.h"
#include "types.h"

/* 問 ip 的 MAC。表裡有就直接回；沒有就廣播、睡著等，一秒沒回再問，三次都沒有就放棄。
 *  0；-EHOSTUNREACH 沒有人回答（或表滿了）；-EINTR 等的時候收到 signal。netd 不能呼叫（見 net.c）。 */
int  arp_resolve(uint32_t ip, uint8_t mac[6]);
int  arp_lookup(uint32_t ip, uint8_t mac[6]);          /* 有 1，沒有 0；不會睡（netd 用，Step 32）。沒有的話送一個詢問，下一次就有了 */
void arp_input(const uint8_t *p, uint32_t len);        /* 收到一個 ARP：Ethernet 標頭之後的部分 */
void arp_count(uint32_t *known, uint32_t *asking);     /* 表裡有答案的、還在問的（測試用）*/

#ifndef ARP_TTL
#define ARP_TTL (60 * PIT_HZ)          /* 答案用多久；實驗可以用 -D 改短 */
#endif
extern uint32_t arp_ttl;               /* 平常就是 ARP_TTL，自我測試會暫時改短 */

#endif /* ARP_H */
