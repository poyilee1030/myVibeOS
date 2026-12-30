/* =============================================================================
 * icmp.c — ICMP echo（Step 32）
 * =============================================================================
 *  別人問我（type 8）：內容原封不動送回去（type 0），這是 kernel 自己做的，不需要有程式在跑。
 *  別人答我（type 0）：照識別碼交給當初問的那個 socket。
 *  這兩件事都在 netd 裡（或送給自己時在 system call 裡）做，不能睡：所以用 ip_reply，不用 ip_send。
 *  其他種類（連不到、超時……）只計數，不處理。
 * ========================================================================== */

#include "icmp.h"
#include "heap.h"
#include "ip.h"
#include "socket.h"
#include "syscall_nr.h"

int icmp_send(uint32_t dst, uint16_t id, uint8_t *frame, uint32_t len) {
    struct icmp_hdr *h = (struct icmp_hdr *)(frame + IP_SPACE);
    if (len < ICMP_HLEN || h->type != ICMP_REQUEST || h->code != 0) {
        return -EINVAL;                /* 只准問：不然程式可以假裝別人的回答、或送「連不到」去騙人 */
    }
    h->id  = htons(id);
    h->sum = 0;
    h->sum = sum_end(sum_add(0, h, len));
    return ip_send(dst, IP_ICMP, frame, len);
}

static void answer(uint32_t src, const uint8_t *p, uint32_t len) {
    uint8_t *frame = kmalloc(IP_SPACE + len);
    if (!frame) {
        net_drop(&net_drops.no_memory);
        return;
    }
    struct icmp_hdr *h = (struct icmp_hdr *)(frame + IP_SPACE);
    for (uint32_t i = 0; i < len; i++) {
        ((uint8_t *)h)[i] = p[i];      /* 識別碼、序號、內容都照抄 */
    }
    h->type = ICMP_REPLY;
    h->sum = 0;
    h->sum = sum_end(sum_add(0, h, len));
    ip_reply(src, IP_ICMP, frame, len);
    kfree(frame);                      /* e1000_send 已經抄進自己的緩衝區了 */
}

void icmp_input(uint32_t src, const uint8_t *p, uint32_t len) {
    const struct icmp_hdr *h = (const struct icmp_hdr *)p;
    if (len < ICMP_HLEN || sum_end(sum_add(0, p, len)) != 0) {
        net_drop(&net_drops.bad_icmp);
    } else if (h->type == ICMP_REQUEST && h->code == 0) {
        answer(src, p, len);
    } else if (h->type == ICMP_REPLY && h->code == 0) {
        sock_deliver(SOCK_PING, ntohs(h->id), src, 0, p, len);
    } else {
        net_drop(&net_drops.other_icmp);
    }
}
