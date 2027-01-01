/* =============================================================================
 * net.c — Ethernet 這一層，與收封包的 netd（Step 31）
 * =============================================================================
 *
 * 【netd】一個 kernel thread。沒有封包就睡在網卡的接收佇列上，IRQ 叫醒它，它把環裡的全部處理完再睡。
 *  不在中斷裡處理：那時中斷關著，做越久，漏掉的時鐘與按鍵越多。
 *
 * 【不只等封包】Step 44 起 netd 還要替 TCP 看時間，也要拿「送給自己」的封包，三件事都睡在同一條佇列上：
 *  哪一件來了都叫得醒它，醒來把三件都看一遍。
 *
 * 【誰和誰同時動】netd 開著中斷跑，隨時可能被換走；system call 關著中斷跑。兩邊都會碰的東西
 *  （ARP 表、之後的 socket）一律在 irq_save 裡改。
 *
 * 【netd 不能等別人】它自己呼叫 arp_resolve 的話，會睡著等一個回覆，而收那個回覆的就是它自己：每次都逾時。
 * ========================================================================== */

#include "net.h"
#include "arp.h"
#include "e1000.h"
#include "io.h"
#include "ip.h"
#include "print.h"
#include "task.h"
#include "tcp.h"
#include "vga.h"

static const uint8_t everyone[6] = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };

struct net_stats net_drops;

void net_drop(uint32_t *counter) {
    uint32_t flags = irq_save();
    (*counter)++;
    irq_restore(flags);
}

int same_mac(const uint8_t *a, const uint8_t *b) {
    for (int i = 0; i < 6; i++) {
        if (a[i] != b[i]) return 0;
    }
    return 1;
}

int eth_send(const uint8_t dst[6], uint16_t type, uint8_t *frame, uint32_t len) {
    struct eth_hdr *h = (struct eth_hdr *)frame;
    for (int i = 0; i < 6; i++) {
        h->dst[i] = dst[i];
        h->src[i] = e1000_mac()[i];
    }
    h->type = htons(type);
    return e1000_send(frame, len);
}

/* 只看標頭，決定交給誰。len 是網卡說的長度：短的封包後面補了 0，所以裡面的內容多長要看下一層自己的欄位 */
void net_input(const uint8_t *frame, uint32_t len) {
    const struct eth_hdr *h = (const struct eth_hdr *)frame;
    if (len < ETH_HLEN) {
        net_drop(&net_drops.too_short);
        return;
    }
    if (!same_mac(h->dst, e1000_mac()) && !same_mac(h->dst, everyone)) {
        net_drop(&net_drops.not_ours);
        return;
    }
    switch (ntohs(h->type)) {
    case ETH_ARP:
        arp_input(frame + ETH_HLEN, len - ETH_HLEN);
        break;
    case ETH_IP:
        ip_input(frame + ETH_HLEN, len - ETH_HLEN);
        break;
    default:
        net_drop(&net_drops.unknown_type);
    }
}

static void netd(void) {
    for (;;) {
        uint32_t until, flags = irq_save();
        for (;;) {
            task_reap();               /* sleep_on 也會做，可是它在檢查之後：收掉的行程剛好有連線的話，新的期限就沒有人看到 */
            int timed = tcp_deadline(&until);   /* 每次睡之前重新問：剛剛那一輪可能改過 */
            if (e1000_rx_ready() || ip_loop_ready() || (timed && tick_due(until))) break;
            if (timed) sleep_on_until(&e1000_rxq, until); else sleep_on(&e1000_rxq);
        }
        irq_restore(flags);
        e1000_poll(net_input);
        ip_loop_poll();
        tcp_expire();
    }
}

void net_wake(void) {
    uint32_t flags = irq_save();
    wake_all(&e1000_rxq);
    irq_restore(flags);
}

void net_print_ip(uint32_t ip) {
    for (int shift = 24; shift >= 0; shift -= 8) {
        print_dec(ip >> shift & 0xFF);
        if (shift) vga_putchar('.');
    }
}

void net_print_mac(const uint8_t mac[6]) {
    for (int i = 0; i < 6; i++) {
        if (i) vga_putchar(':');
        print_hex8(mac[i]);
    }
}

void net_init(void) {
    struct task *t = task_create("netd", netd);
    if (!t) {
        vga_write("net: no memory for netd\n");
        return;
    }
    if (!e1000_present()) {
        return;
    }
    vga_write("net: ");
    net_print_ip(NET_IP);
    vga_write("/24, gateway ");
    net_print_ip(NET_GATEWAY);
    vga_write(", DNS ");
    net_print_ip(NET_DNS);
    vga_write("; netd is pid ");
    print_dec(t->pid);
    vga_putchar('\n');
}

void net_get_stats(struct net_stats *out) {
    uint32_t flags = irq_save();
    *out = net_drops;
    irq_restore(flags);
}
