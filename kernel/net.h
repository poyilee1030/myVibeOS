/* =============================================================================
 * net.h — 封包的格式、byte 順序與網路的入口（Step 31）
 * =============================================================================
 *  網路上超過 1 byte 的欄位一律高位元組在前（big-endian），x86 相反。規則只有一條：
 *  在封包裡的是網路順序，拿出封包就換過來。kernel 的變數（包括 IP 位址）全部是自己的順序，
 *  10.0.2.15 就是 0x0A00020F。
 * ========================================================================== */
#ifndef NET_H
#define NET_H

#include "types.h"

#define IP4(a, b, c, d) ((uint32_t)(a) << 24 | (uint32_t)(b) << 16 | (uint32_t)(c) << 8 | (uint32_t)(d))

/* 位址寫死：QEMU 的 user 網路給客機的就是這一組（沒有做 DHCP）*/
#define NET_IP      IP4(10, 0, 2, 15)
#define NET_MASK    IP4(255, 255, 255, 0)
#define NET_GATEWAY IP4(10, 0, 2, 2)
#define NET_DNS     IP4(10, 0, 2, 3)

static inline uint16_t htons(uint16_t v) { return (uint16_t)(v << 8 | v >> 8); }
static inline uint32_t htonl(uint32_t v) { return __builtin_bswap32(v); }
#define ntohs htons                    /* 換過去和換回來是同一件事；兩個名字是給人看的 */
#define ntohl htonl

#define ETH_IP   0x0800
#define ETH_ARP  0x0806
#define ETH_HLEN 14u

struct eth_hdr {
    uint8_t  dst[6], src[6];
    uint16_t type;
} __attribute__((packed));

struct net_stats {                     /* 丟掉的封包，按原因分 */
    uint32_t too_short, not_ours, unknown_type, bad_arp;                    /* Ethernet、ARP */
    uint32_t bad_ip, not_our_ip, fragment, unknown_proto, no_mac;           /* IP（Step 32）*/
    uint32_t bad_icmp, other_icmp, bad_udp, nobody, queue_full, no_memory;  /* ICMP、UDP 與 socket */
    uint32_t bad_tcp;                                                       /* TCP（Step 44）*/
};

void net_init(void);                   /* 啟動 netd。沒有網卡也要：送給自己的 TCP 由它拿（Step 44）*/
void net_wake(void);                   /* 叫醒 netd：有新的期限、或有東西排進送給自己的那條佇列 */
/* frame 的前 14 bytes 留給 Ethernet 標頭，這裡填；len 是整個封包的長度。0，或 -1 = 送不出去 */
int  eth_send(const uint8_t dst[6], uint16_t type, uint8_t *frame, uint32_t len);
void net_input(const uint8_t *frame, uint32_t len);   /* 收到一個封包（netd 呼叫；測試也直接塞）*/
void net_get_stats(struct net_stats *out);
void net_print_ip(uint32_t ip);
void net_print_mac(const uint8_t mac[6]);

extern struct net_stats net_drops;
void net_drop(uint32_t *counter);      /* 各層丟掉封包時加一：net_drop(&net_drops.bad_arp) */

int same_mac(const uint8_t *a, const uint8_t *b);

#endif /* NET_H */
