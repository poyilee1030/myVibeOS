/* =============================================================================
 * udp.h — UDP：在 IP 上面加兩個 port（Step 33）
 * ========================================================================== */
#ifndef UDP_H
#define UDP_H

#include "types.h"

#define UDP_HLEN 8u

struct udp_hdr {
    uint16_t src_port, dst_port;       /* 誰寄的、交給誰：同一台機器上的哪一個程式 */
    uint16_t len;                      /* 標頭加內容 */
    uint16_t sum;                      /* 連同一段假的標頭一起算；0 = 寄的人沒有算 */
} __attribute__((packed));

/* 內容已經在 frame 的 IP_SPACE + UDP_HLEN 之後，len bytes：填標頭、送出去。可能睡著（問 MAC）*/
int  udp_send(uint32_t dst, uint16_t src_port, uint16_t dst_port, uint8_t *frame, uint32_t len);
void udp_input(uint32_t src, const uint8_t *p, uint32_t len);

#endif /* UDP_H */
