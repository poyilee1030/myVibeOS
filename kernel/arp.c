/* =============================================================================
 * arp.c — ARP：表、詢問、回答（Step 31）
 * =============================================================================
 *
 * 【為什麼要問】IP 位址是人配的，網卡只認得 MAC。同一條線上要送給 10.0.2.2，得先大聲問一次
 *  「10.0.2.2 是誰？」，它會回「是我，我的 MAC 是…」。答案記在表裡，下一次不用再問。
 *
 * 【一格的三種狀態】空的、問了還沒回、有答案。「還沒回」的那一格由正在等它的人撐著（waiters）：
 *  最後一個等的人放棄時把它還成空的，不然它會永遠停在「還沒回」。netd 也會問，但是它不等：那一格沒有人撐著，
 *  一秒內有回答就收，過了就是可以拿走的（stale）。
 *
 * 【答案會過期】對方可能換了網卡。記了 60 秒的答案，下一次要用時重新問。
 *
 * 【沒有人驗證】ARP 沒有任何身分檢查，線上的人說什麼就是什麼。這裡只做得到兩件事：沒問過的「回答」不收、
 *  還沒過期的答案，不會因為有人自稱是那個位址就換掉。搶在真的回答之前、或趁表裡沒有的時候來騙，還是擋不住。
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

uint32_t arp_ttl = ARP_TTL;

enum { FREE, ASKING, KNOWN };

static struct arp_entry {
    int      state;
    uint32_t ip;
    uint8_t  mac[6];
    uint32_t waiters;                  /* 幾個 task 在等這一格；不是 0 就不能拿去給別人用 */
    uint32_t ask_again;                /* ASKING：到這個 tick 還沒回就再問一次 */
    uint32_t used, learned;            /* KNOWN：最後一次用到的 tick（表滿了先丟最久沒用的）、什麼時候得到答案 */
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

/* 沒有用了：過期的答案，或 netd 問了一秒、沒有人回的（有人在等的那種先看 waiters）*/
static int stale(const struct arp_entry *e) {
    return tick_due(e->state == KNOWN ? e->learned + arp_ttl : e->ask_again);
}

/* 找一格給 ip：先找空的，再來是沒有用的；還有用的那些，evict = 1 才准趕走最久沒用的。找不到回 0 */
static struct arp_entry *claim(uint32_t ip, int state, int evict) {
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
        if (!evict && !stale(e)) {
            continue;
        }
        if (!best || stale(e) > stale(best) || (stale(e) == stale(best) && (int32_t)(e->used - best->used) < 0)) {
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

static int send_arp(int op, const uint8_t *eth_to, const uint8_t *target_mac, uint32_t target_ip) {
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
    return eth_send(eth_to, ETH_ARP, frame, sizeof frame);
}

static void ask(struct arp_entry *e) {
    static const uint8_t everyone[6] = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF }, nobody[6];
    int sent = send_arp(ARP_ASK, everyone, nobody, e->ip) == 0;
    e->ask_again = pit_ticks() + (sent ? PIT_HZ : 1);   /* 網卡忙、沒送出去：不能當成問過了，下一個 tick 再試 */
}

int arp_resolve(uint32_t ip, uint8_t mac[6]) {
    if (!e1000_present()) {
        return -EHOSTUNREACH;
    }
    uint32_t flags = irq_save();
    struct arp_entry *e = find(ip);
    if (!e) {
        e = claim(ip, ASKING, 1);
    } else if (e->state == KNOWN && stale(e)) {
        e->state = ASKING;                 /* 太舊了：重新問 */
        e->ask_again = pit_ticks();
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
            ask(e);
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

/* 給不能睡的人。過期的也給：對方剛剛才寄東西來，舊的答案多半還對，總比不回好。
 * 但是有人正在重新問的那一格不給（狀態已經是 ASKING），要等回答到了。
 * 沒有的話問一聲就走：這一個封包回不了，對方再寄來時就回得了。過期的也順便問，不然對方換了網卡，我們會一直
 * 回給舊的那一張。一秒最多問一次，也不趕走還有用的 */
int arp_lookup(uint32_t ip, uint8_t mac[6]) {
    uint32_t flags = irq_save();
    struct arp_entry *e = find(ip);
    int known = e && e->state == KNOWN;
    if (known) {
        copy_mac(mac, e->mac);
        e->used = pit_ticks();
    } else if (!e) {
        e = claim(ip, ASKING, 0);
    }
    if (e && (!known || stale(e)) && tick_due(e->ask_again)) {
        ask(e);
    }
    irq_restore(flags);
    return known;
}

static void learn(struct arp_entry *e, const uint8_t *mac) {
    copy_mac(e->mac, mac);
    e->state = KNOWN;
    e->learned = e->ask_again = pit_ticks();   /* 問到了：下一次要問的時候不用等 */
    wake_all(&answered);
}

/* 能代表一台機器的 MAC：不是廣播或多播（第一個 byte 的最低位是 1），也不是全 0 */
static int one_machine(const uint8_t *mac) {
    return !(mac[0] & 1) && (mac[0] | mac[1] | mac[2] | mac[3] | mac[4] | mac[5]);
}

/* 同一個網段、而且是一台機器的位址（不是網段本身、也不是整個網段的廣播）*/
static int neighbour(uint32_t ip) {
    uint32_t host = ip & ~NET_MASK;
    return (ip & NET_MASK) == (NET_IP & NET_MASK) && host != 0 && host != ~NET_MASK;
}

/* 線上的任何人都能送任何東西來：每個固定的欄位都要對，才看內容 */
void arp_input(const uint8_t *p, uint32_t len) {
    const struct arp_pkt *a = (const struct arp_pkt *)p;
    int op = len < sizeof *a ? 0 : ntohs(a->op);
    if (len < sizeof *a || a->hw != htons(1) || a->proto != htons(ETH_IP) || a->hw_len != 6 || a->proto_len != 4 ||
        (op != ARP_ASK && op != ARP_REPLY) || ntohl(a->sender_ip) == NET_IP || !one_machine(a->sender_mac)) {
        net_drop(&net_drops.bad_arp);
        return;
    }
    if (ntohl(a->target_ip) != NET_IP) {
        return;                            /* 別人之間的事：正常，不算錯 */
    }
    uint32_t from = ntohl(a->sender_ip), flags = irq_save();
    struct arp_entry *e = find(from);
    /* 正在問：有人在等，或 netd 這一秒內問過 */
    int asked = e && (e->state == ASKING ? e->waiters || !stale(e) : stale(e) && !tick_due(e->ask_again));
    if (op == ARP_ASK) {
        int news = !e || e->state != KNOWN || stale(e);   /* 不然誰都能自稱是閘道、來問一聲，就把它換掉 */
        if (!e && neighbour(from)) {       /* 他問我，多半接著就要跟我說話：有空位就先記下來，但不趕走別人 */
            e = claim(from, KNOWN, 0);
        }
        if (e && (news || same_mac(e->mac, a->sender_mac))) {
            learn(e, a->sender_mac);
        }
        send_arp(ARP_REPLY, a->sender_mac, a->sender_mac, from);
    } else if (asked) {
        learn(e, a->sender_mac);           /* 有在問的才收：不然誰都能主動寄一個「10.0.2.2 是我」過來 */
    }
    irq_restore(flags);
}

void arp_count(uint32_t *known, uint32_t *asking) {
    *known = *asking = 0;
    uint32_t flags = irq_save();
    for (int i = 0; i < NARP; i++) {
        *known  += table[i].state == KNOWN;
        *asking += table[i].state == ASKING && (table[i].waiters || !stale(&table[i]));
    }
    irq_restore(flags);
}
