/* =============================================================================
 * arp.c — ARP：表、詢問、回答（Step 31）
 * =============================================================================
 *
 * 【為什麼要問】IP 位址是人配的，網卡只認得 MAC。同一條線上要送給 10.0.2.2，得先大聲問一次
 *  「10.0.2.2 是誰？」，它會回「是我，我的 MAC 是…」。答案記在表裡，下一次不用再問。
 *
 * 【一格的三種狀態】空的、問了還沒回、有答案。「還沒回」的那一格由正在等它的人撐著（waiters）：
 *  最後一個等的人放棄時把它還成空的，不然它會永遠停在「還沒回」。
 *
 * 【先問還是先睡】送出詢問到睡下去之間，中斷要一直關著。QEMU 在我們推 tail 的那一刻就把封包送完了，
 *  回覆可能比 sleep 還早到；那時沒有人在睡，叫醒就落空了（Step 25 的 lost wakeup）。
 * ========================================================================== */

#include "arp.h"
#include "e1000.h"
#include "io.h"
#include "net.h"
#include "pit.h"
#include "syscall_nr.h"
#include "wait.h"

#define NARP      8
#define ARP_TRIES 3u
#define ARP_ASK   1
#define ARP_REPLY 2

struct arp_pkt {
    uint16_t hw, proto;                /* 1 = Ethernet、0x0800 = IPv4 */
    uint8_t  hw_len, proto_len;        /* 6、4 */
    uint16_t op;                       /* 1 = 問、2 = 答 */
    uint8_t  sender_mac[6];
    uint32_t sender_ip;                /* 位移 14：不是 4 的倍數，所以一定要 packed */
    uint8_t  target_mac[6];
    uint32_t target_ip;
} __attribute__((packed));

enum { FREE, ASKING, KNOWN };

static struct arp_entry {
    int      state;
    uint32_t ip;
    uint8_t  mac[6];
    uint32_t waiters;                  /* 幾個 task 在等這一格；不是 0 就不能拿去給別人用 */
    uint32_t ask_again;                /* ASKING：到這個 tick 還沒回就再問一次 */
    uint32_t used;                     /* KNOWN：最後一次用到的 tick，表滿了先丟最久沒用的 */
} table[NARP];

static struct wait_queue answered;     /* 等答案的人都睡在這裡，醒來各自看自己那一格 */

static void copy_mac(uint8_t *to, const uint8_t *from) {
    for (int i = 0; i < 6; i++) to[i] = from[i];
}

static struct arp_entry *find(uint32_t ip) {
    for (int i = 0; i < NARP; i++) {
        if (table[i].state != FREE && table[i].ip == ip) return &table[i];
    }
    return 0;
}

/* 找一格給 ip：空的，不然最久沒用的。每一格都有人在等就沒辦法，回 0 */
static struct arp_entry *claim(uint32_t ip, int state) {
    struct arp_entry *best = 0;
    for (int i = 0; i < NARP; i++) {
        struct arp_entry *e = &table[i];
        if (e->waiters) {
            continue;
        }
        if (e->state == FREE) {
            best = e;
            break;
        }
        if (!best || (int32_t)(e->used - best->used) < 0) {
            best = e;
        }
    }
    if (best) {
        best->state = state;
        best->ip = ip;
        best->used = best->ask_again = pit_ticks();
    }
    return best;
}

static void send_arp(int op, const uint8_t *eth_to, const uint8_t *target_mac, uint32_t target_ip) {
    uint8_t frame[ETH_HLEN + sizeof(struct arp_pkt)];
    struct arp_pkt *a = (struct arp_pkt *)(frame + ETH_HLEN);
    a->hw        = htons(1);
    a->proto     = htons(ETH_IP);
    a->hw_len    = 6;
    a->proto_len = 4;
    a->op        = htons((uint16_t)op);
    copy_mac(a->sender_mac, e1000_mac());
    a->sender_ip = htonl(NET_IP);
    copy_mac(a->target_mac, target_mac);
    a->target_ip = htonl(target_ip);
    eth_send(eth_to, ETH_ARP, frame, sizeof frame);
}

int arp_resolve(uint32_t ip, uint8_t mac[6]) {
    static const uint8_t everyone[6] = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF }, nobody[6];
    if (!e1000_present()) {
        return -EHOSTUNREACH;
    }
    uint32_t flags = irq_save();
    struct arp_entry *e = find(ip);
    if (!e) {
        e = claim(ip, ASKING);
    }
    if (!e) {
        irq_restore(flags);
        return -EHOSTUNREACH;
    }
    e->waiters++;
    uint32_t give_up = pit_ticks() + ARP_TRIES * PIT_HZ;
    int r = 0;
    while (e->state != KNOWN) {
        if (r == -EINTR || tick_due(give_up)) {
            r = r == -EINTR ? r : -EHOSTUNREACH;
            break;
        }
        if (tick_due(e->ask_again)) {      /* 好幾個人在等同一格：先發現時間到的那個問，其他人看到新的時間就不問 */
            e->ask_again = pit_ticks() + PIT_HZ;
            send_arp(ARP_ASK, everyone, nobody, ip);
        }
        r = sleep_on_until(&answered, e->ask_again);
    }
    if (e->state == KNOWN) {
        copy_mac(mac, e->mac);
        e->used = pit_ticks();
        r = 0;
    }
    if (--e->waiters == 0 && e->state == ASKING) {
        e->state = FREE;                   /* 最後一個也放棄了：還回去，下次從頭問起 */
    }
    irq_restore(flags);
    return r;
}

static void learn(struct arp_entry *e, const uint8_t *mac) {
    copy_mac(e->mac, mac);
    e->state = KNOWN;
    wake_all(&answered);
}

/* 線上的任何人都能送任何東西來：每個固定的欄位都要對，才看內容。
 *  沒問過的回答不記：不然誰都能主動寄一個「10.0.2.2 是我」過來。 */
void arp_input(const uint8_t *p, uint32_t len) {
    const struct arp_pkt *a = (const struct arp_pkt *)p;
    int op = len < sizeof *a ? 0 : ntohs(a->op);
    if (len < sizeof *a || a->hw != htons(1) || a->proto != htons(ETH_IP) || a->hw_len != 6 || a->proto_len != 4 ||
        (op != ARP_ASK && op != ARP_REPLY) || ntohl(a->sender_ip) == NET_IP) {
        net_drops.bad_arp++;
        return;
    }
    if (ntohl(a->target_ip) != NET_IP) {
        return;                            /* 別人之間的事：正常，不算錯 */
    }
    uint32_t from = ntohl(a->sender_ip), flags = irq_save();
    struct arp_entry *e = find(from);
    if (!e && op == ARP_ASK) {
        e = claim(from, KNOWN);            /* 他問我，多半接著就要跟我說話：先記下來。claim 之後中斷沒開過，別人看不到還沒填的 MAC */
    }
    if (e) {
        learn(e, a->sender_mac);
    }
    if (op == ARP_ASK) {
        send_arp(ARP_REPLY, a->sender_mac, a->sender_mac, from);
    }
    irq_restore(flags);
}

void arp_count(uint32_t *known, uint32_t *asking) {
    *known = *asking = 0;
    uint32_t flags = irq_save();
    for (int i = 0; i < NARP; i++) {
        *known  += table[i].state == KNOWN;
        *asking += table[i].state == ASKING;
    }
    irq_restore(flags);
}
