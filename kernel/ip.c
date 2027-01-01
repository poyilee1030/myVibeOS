/* =============================================================================
 * ip.c — IP：標頭、檢查和、路由（Step 32）
 * =============================================================================
 *
 * 【多一層做什麼】Ethernet 只到得了同一條線上的機器。IP 標頭寫的是「最後要給誰」，一路不變；
 *  外面那一層 Ethernet 標頭寫的是「這一段先交給誰」，每過一台路由器就換一次。
 *
 * 【路由】整張路由表只有兩行：同一個網段的直接找它，其他的都交給閘道。
 *
 * 【檢查和】把標頭當成一串 16 位元的數字加起來，進位加回最低位，最後取反。放進去之後，收的人整段再加一次
 *  （連檢查和一起）一定是全 1，取反就是 0。照記憶體裡的順序相加、照原樣放回去，不管機器是哪一種 byte 順序都對。
 *
 * 【不做的】分片。送出去的都放得進一個封包；收到分片的就丟掉。
 *
 * 【送給自己】不經過網卡：填好標頭，直接交給接收的那一段。TCP 不行（Step 44）：它收一個就要回一個，
 *  回的又是送給自己。當場處理的話，送的那一行還沒返回，回答已經進來改了狀態；而且一層套一層，都在 4 KB 的
 *  kernel 堆疊上。所以抄一份排進佇列，由 netd 一個一個收。
 * ========================================================================== */

#include "ip.h"
#include "arp.h"
#include "heap.h"
#include "icmp.h"
#include "io.h"
#include "syscall_nr.h"
#include "tcp.h"
#include "udp.h"

uint32_t sum_add(uint32_t sum, const void *p, uint32_t len) {
    const uint8_t *b = p;
    for (; len > 1; len -= 2, b += 2) {
        sum += (uint32_t)(b[0] | b[1] << 8);
    }
    return len ? sum + b[0] : sum;     /* 奇數：當成後面補一個 0。最多 1500 bytes，32 位元不會滿 */
}

uint16_t sum_end(uint32_t sum) {
    while (sum >> 16) {
        sum = (sum & 0xFFFF) + (sum >> 16);
    }
    return (uint16_t)~sum;
}

uint32_t sum_pseudo(uint32_t src, uint32_t dst, int proto, uint32_t len) {
    struct {
        uint32_t src, dst;
        uint8_t  zero, proto;
        uint16_t len;
    } __attribute__((packed)) h = { htonl(src), htonl(dst), 0, (uint8_t)proto, htons((uint16_t)len) };
    return sum_add(0, &h, sizeof h);
}

int ip_one_machine(uint32_t ip) {
    uint32_t host = ip & ~NET_MASK;
    if ((ip & NET_MASK) == (NET_IP & NET_MASK) && (host == 0 || host == ~NET_MASK)) {
        return 0;                      /* 網段本身、整個網段的廣播 */
    }
    return ip >> 24 != 0 && ip >> 24 != 127 && ip >> 24 < 224;
}

static uint32_t next_hop(uint32_t dst) {
    return (dst & NET_MASK) == (NET_IP & NET_MASK) ? dst : NET_GATEWAY;
}

static void receive(const uint8_t *p, uint32_t len, int from_wire);

#define LOOP_MAX 32u

static struct looped {
    struct looped *next;
    uint32_t len;
    uint8_t  p[];
} *loop_head, *loop_tail;
static uint32_t loop_count;

static int loop_put(const uint8_t *p, uint32_t len) {
    uint32_t flags = irq_save();
    struct looped *l = loop_count < LOOP_MAX ? kmalloc(sizeof *l + len) : 0;
    if (l) {
        for (uint32_t i = 0; i < len; i++) l->p[i] = p[i];
        l->next = 0;
        l->len = len;
        if (loop_head) loop_tail->next = l; else loop_head = l;
        loop_tail = l;
        loop_count++;
        net_wake();
    }
    irq_restore(flags);
    return l ? 0 : -ENOBUFS;
}

int ip_loop_ready(void) {
    return loop_head != 0;
}

void ip_loop_poll(void) {
    for (;;) {
        uint32_t flags = irq_save();
        struct looped *l = loop_head;
        if (l) {
            loop_head = l->next;
            loop_count--;
        }
        irq_restore(flags);
        if (!l) {
            return;
        }
        receive(l->p, l->len, 0);
        kfree(l);
    }
}

static int emit(uint32_t dst, const uint8_t *mac, int proto, uint8_t *frame, uint32_t len) {
    static uint16_t next_id;
    struct ip_hdr *h = (struct ip_hdr *)(frame + ETH_HLEN);
    uint32_t flags = irq_save();
    h->id = htons(next_id++);          /* 分片用的；我們不分片，還是每個都不一樣 */
    irq_restore(flags);
    h->ver_len = 0x45;                 /* IPv4，標頭 5 × 4 bytes */
    h->tos     = 0;
    h->len     = htons((uint16_t)(IP_HLEN + len));
    h->frag    = 0;
    h->ttl     = 64;                   /* 最多過 64 台路由器：繞圈的封包總會被丟掉 */
    h->proto   = (uint8_t)proto;
    h->src     = htonl(NET_IP);
    h->dst     = htonl(dst);
    h->sum     = 0;                    /* 算之前要先清掉 */
    h->sum     = sum_end(sum_add(0, h, IP_HLEN));
    if (dst == NET_IP && proto == IP_TCP) {
        return loop_put((uint8_t *)h, IP_HLEN + len);
    }
    if (dst == NET_IP) {
        receive((uint8_t *)h, IP_HLEN + len, 0);
        return 0;
    }
    return eth_send(mac, ETH_IP, frame, IP_SPACE + len) == 0 ? 0 : -ENOBUFS;
}

int ip_ready(uint32_t dst, uint8_t mac[6]) {
    return dst == NET_IP ? 0 : arp_resolve(next_hop(dst), mac);
}

int ip_send(uint32_t dst, int proto, uint8_t *frame, uint32_t len) {
    uint8_t mac[6];
    int e = ip_ready(dst, mac);
    return e ? e : emit(dst, mac, proto, frame, len);
}

int ip_reply(uint32_t dst, int proto, uint8_t *frame, uint32_t len) {
    uint8_t mac[6];
    if (dst != NET_IP && !arp_lookup(next_hop(dst), mac)) {
        net_drop(&net_drops.no_mac);
        return -EHOSTUNREACH;
    }
    return emit(dst, mac, proto, frame, len);
}

/* 每一個數字都是對方寫的：先確定標頭完整、檢查和對，才看裡面說什麼 */
static void receive(const uint8_t *p, uint32_t len, int from_wire) {
    const struct ip_hdr *h = (const struct ip_hdr *)p;
    uint32_t hlen = len < IP_HLEN ? 0 : (h->ver_len & 15u) * 4, total = len < IP_HLEN ? 0 : ntohs(h->len);
    if (hlen < IP_HLEN || h->ver_len >> 4 != 4 || total < hlen || total > len || sum_end(sum_add(0, p, hlen)) != 0) {
        net_drop(&net_drops.bad_ip);
        return;
    }
    uint32_t src = ntohl(h->src);
    if (ntohl(h->dst) != NET_IP || !ip_one_machine(src) || (from_wire && src == NET_IP)) {
        net_drop(&net_drops.not_our_ip);   /* 給別人的；或是冒充我們自己寄來的 */
        return;
    }
    if (ntohs(h->frag) & 0x3FFF) {     /* 後面還有（bit 13），或不是第一片（低 13 位）*/
        net_drop(&net_drops.fragment);
        return;
    }
    if (h->proto == IP_ICMP) {
        icmp_input(src, p + hlen, total - hlen);   /* 用標頭寫的長度：短的封包後面有 Ethernet 補的 0 */
    } else if (h->proto == IP_UDP) {
        udp_input(src, p + hlen, total - hlen);
    } else if (h->proto == IP_TCP) {
        tcp_input(src, p + hlen, total - hlen);
    } else {
        net_drop(&net_drops.unknown_proto);
    }
}

void ip_input(const uint8_t *p, uint32_t len) {
    receive(p, len, 1);
}
