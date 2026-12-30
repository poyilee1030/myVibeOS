/* =============================================================================
 * icmp.h — ICMP echo：ping 的問與答（Step 32）
 * ========================================================================== */
#ifndef ICMP_H
#define ICMP_H

#include "types.h"

#define ICMP_HLEN    8u
#define ICMP_REPLY   0                 /* type：答 */
#define ICMP_REQUEST 8                 /* type：問 */

struct icmp_hdr {
    uint8_t  type, code;
    uint16_t sum;                      /* 整個 ICMP（標頭加內容）的檢查和 */
    uint16_t id, seq;                  /* 識別碼：哪一個 ping 問的；序號：第幾次 */
} __attribute__((packed));

void icmp_input(uint32_t src, const uint8_t *p, uint32_t len);
/* 程式寫好的一個 echo（在 frame 的 IP_SPACE 之後，len bytes）：填識別碼與檢查和，送出去 */
int  icmp_send(uint32_t dst, uint16_t id, uint8_t *frame, uint32_t len);

#endif /* ICMP_H */
