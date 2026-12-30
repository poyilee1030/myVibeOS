/* =============================================================================
 * udp.c — UDP（Step 33）
 * =============================================================================
 *  IP 把封包交到一台機器，UDP 再用 port 交到那台機器上的某一個程式。只有這樣：不保證送到、不保證順序、
 *  不重送。要不要重送、等多久，是程式自己的事（user/dns.c）。
 *
 * 【假的標頭】檢查和除了 UDP 自己，還要加上兩邊的 IP 位址、協定與長度。這 12 bytes 不會送出去，
 *  只是一起算：封包要是被送錯機器，IP 位址不一樣，檢查和就對不起來。
 *
 * 【0 有特別的意思】檢查和欄位是 0 表示「沒有算」。所以算出來剛好是 0 的時候要改送 0xFFFF，兩個在這種加法裡是同一個數。
 * ========================================================================== */

#include "udp.h"
#include "ip.h"
#include "socket.h"
#include "syscall_nr.h"

/* 假的標頭加上 UDP（標頭與內容）的總和 */
static uint32_t sum_with_pseudo(uint32_t src, uint32_t dst, const void *udp, uint32_t len) {
    struct {
        uint32_t src, dst;
        uint8_t  zero, proto;
        uint16_t len;
    } __attribute__((packed)) pseudo = { htonl(src), htonl(dst), 0, IP_UDP, htons((uint16_t)len) };
    return sum_add(sum_add(0, &pseudo, sizeof pseudo), udp, len);
}

int udp_send(uint32_t dst, uint16_t src_port, uint16_t dst_port, uint8_t *frame, uint32_t len) {
    struct udp_hdr *h = (struct udp_hdr *)(frame + IP_SPACE);
    len += UDP_HLEN;
    h->src_port = htons(src_port);
    h->dst_port = htons(dst_port);
    h->len = htons((uint16_t)len);
    h->sum = 0;
    uint16_t sum = sum_end(sum_with_pseudo(NET_IP, dst, h, len));
    h->sum = sum ? sum : 0xFFFF;
    return ip_send(dst, IP_UDP, frame, len);
}

void udp_input(uint32_t src, const uint8_t *p, uint32_t len) {
    const struct udp_hdr *h = (const struct udp_hdr *)p;
    uint32_t n = len < UDP_HLEN ? 0 : ntohs(h->len);
    if (n < UDP_HLEN || n > len || (h->sum && sum_end(sum_with_pseudo(src, NET_IP, p, n)) != 0)) {
        net_drop(&net_drops.bad_udp);
        return;
    }
    sock_deliver(SOCK_UDP, ntohs(h->dst_port), src, ntohs(h->src_port), p + UDP_HLEN, n - UDP_HLEN);
}
