/* =============================================================================
 * socket.c — socket（Step 32）
 * =============================================================================
 *
 * 【一條佇列】每個 socket 有自己的一串封包，最多 4 個。netd 放進去、叫醒；read 拿走。滿了就丟新的：
 *  程式不來收，記憶體不能一直讓它佔。
 *
 * 【怎麼知道是誰的】種類、本機的號碼（ping 是識別碼、UDP 是 port）、對方的位址與 port 都要對。本機的號碼由 kernel 發，
 *  程式自己填的不算，所以兩個 ping 一起跑也不會拿到對方的。
 *
 * 【誰和誰同時動】system call 關著中斷跑，netd 開著中斷跑：netd 進來的那一條路（sock_deliver）要自己關中斷。
 * ========================================================================== */

#include "socket.h"
#include "heap.h"
#include "icmp.h"
#include "io.h"
#include "ip.h"
#include "paging.h"
#include "pit.h"
#include "poll.h"
#include "syscall_nr.h"
#include "tcp.h"
#include "uaccess.h"
#include "udp.h"
#include "wait.h"

#define SOCK_QUEUE 4
#define FIRST_PORT 49152u              /* 這以上留給「隨便配一個」的 port（IANA 的約定）*/

struct packet {
    struct packet *next;
    uint32_t len;
    uint8_t  data[];
};

struct socket {
    struct socket *next;               /* 全部的 socket 串成一串 */
    int      kind;
    uint32_t timeout;                  /* read 最多等幾個 tick；0 = 一直等 */
    uint32_t peer;                     /* 對方的位址；0 = 還沒 connect */
    uint16_t peer_port, local;         /* local：ping 是識別碼，UDP 是本機的 port */
    struct packet *head, *tail;
    uint32_t queued;
    struct wait_queue readers;
    struct tcp *tcp;                   /* SOCK_TCP（Step 44）：連上的那一條；0 = 還沒 connect，或沒連成 */
    int      bound;                    /* 1 = local 是程式自己選的（bind，Step 48）：只能拿來聽 */
    struct listener *listener;         /* 聽的那一種：永遠沒有 tcp */
};

static struct socket *all;

static struct socket *find(int kind, uint16_t local) {
    for (struct socket *s = all; s; s = s->next) {
        if (s->kind == kind && s->local == local) return s;
    }
    return 0;
}

static void flush(struct socket *s) {
    while (s->head) {
        struct packet *p = s->head;
        s->head = p->next;
        kfree(p);
    }
    s->tail = 0;
    s->queued = 0;
}

/* 給一個沒有人在用的本機號碼。輪流發，剛還回來的不會馬上再用：遲到的回應不會跑到下一個程式手上 */
static uint16_t new_local(int kind) {
    static uint16_t last[SOCK_TCP + 1];
    uint32_t first = kind == SOCK_PING ? 1 : FIRST_PORT;
    uint16_t *l = &last[kind];
    do {
        *l = *l < first || *l == 0xFFFF ? (uint16_t)first : (uint16_t)(*l + 1);
    } while (find(kind, *l) || (kind == SOCK_TCP && tcp_port_used(*l)));   /* 8 個行程、一個最多 8 個 fd、表有 16 格：一定有空的 */
    return *l;
}

int sock_create(int kind, uint32_t timeout_ms, struct socket **out) {
    if (kind < SOCK_PING || kind > SOCK_TCP || (int32_t)timeout_ms < 0) {
        return -EINVAL;
    }
    struct socket *s = kmalloc(sizeof *s);
    if (!s) {
        return -ENOMEM;
    }
    *s = (struct socket){ .next = all, .kind = kind, .local = new_local(kind), .timeout = pit_ms_to_ticks(timeout_ms) };
    all = s;
    *out = s;
    return 0;
}

int sock_connect(struct socket *s, uint32_t ip, uint32_t port) {
    if (!ip_one_machine(ip) || port > 0xFFFF || (s->kind != SOCK_PING && port == 0)) {
        return -EINVAL;
    }
    if (s->bound) {
        return -EINVAL;                /* 選了 port 就是要聽的 */
    }
    if (s->kind == SOCK_TCP) {         /* 一條連線只有一個對方，不能換 */
        if (!s->tcp && tcp_port_used(s->local)) {
            s->local = new_local(SOCK_TCP);   /* 上一次沒連成，可是還沒完全結束：換一個 port */
        }
        return s->tcp ? -EISCONN : tcp_connect(ip, (uint16_t)port, s->local, &s->tcp);
    }
    flush(s);                          /* 換人說話：上一個人送來的不要了 */
    s->peer = ip;
    s->peer_port = s->kind == SOCK_PING ? 0 : (uint16_t)port;   /* ICMP 沒有 port：程式給什麼都不看 */
    return 0;
}

/* ------------------------------------------------------------------ 等人來連（Step 48）
 *  兩種 socket：聽的那一個只有 port，沒有對方；accept 每次給一個新的，那個才能讀寫。
 *  port 有沒有人要，只問別的「選了這個 port 的 socket」，不管連線：上一個伺服器留下的 TIME_WAIT 不擋路，不然重開要等一分鐘 */
int sock_bind(struct socket *s, uint32_t port) {
    if (s->kind != SOCK_TCP || s->bound || s->tcp || port == 0 || port > 0xFFFF) {
        return -EINVAL;
    }
    for (struct socket *o = all; o; o = o->next) {
        if (o->kind == SOCK_TCP && o != s && o->local == port && (o->bound || !o->tcp)) return -EADDRINUSE;
    }
    s->local = (uint16_t)port;
    s->bound = 1;
    return 0;
}

int sock_listen(struct socket *s, uint32_t most) {
    return !s->bound || s->listener ? -EINVAL : tcp_listen(s->local, most, &s->listener);
}

int sock_accept(struct socket *s, struct socket **out) {
    if (!s->listener) {
        return -EINVAL;
    }
    struct socket *n = kmalloc(sizeof *n);   /* 先拿記憶體：領了才發現放不下，那個客人就白等了 */
    if (!n) {
        return -ENOMEM;
    }
    *n = (struct socket){ .kind = SOCK_TCP, .local = s->local, .timeout = s->timeout };
    int e = tcp_accept(s->listener, &n->tcp);
    if (e) {
        kfree(n);
        return e;
    }
    n->next = all;
    all = n;
    *out = n;
    return 0;
}

int sock_write(struct socket *s, uint32_t ubuf, uint32_t len) {
    if (s->kind == SOCK_TCP) {
        return s->tcp ? tcp_write(s->tcp, ubuf, len, s->timeout) : -ENOTCONN;   /* 一串 byte，不是一個封包：多長都可以 */
    }
    if (!s->peer) {
        return -ENOTCONN;
    }
    uint32_t head = s->kind == SOCK_UDP ? UDP_HLEN : 0;   /* UDP 標頭由 kernel 加；ICMP 的 8 bytes 是程式自己寫的 */
    if (len > IP_MTU - IP_HLEN - head) {
        return -EMSGSIZE;              /* 不切成兩個：那樣對方就分不出一次 write 到哪裡為止 */
    }
    uint8_t *frame = kmalloc(IP_SPACE + head + len);   /* 不放在堆疊上：一個封包 1.5 KB，kernel 堆疊只有 4 KB */
    if (!frame) {
        return -ENOMEM;
    }
    int e = copy_from_user(frame + IP_SPACE + head, ubuf, len) != 0 ? -EFAULT
          : s->kind == SOCK_UDP ? udp_send(s->peer, s->local, s->peer_port, frame, len)
                                : icmp_send(s->peer, s->local, frame, len);
    kfree(frame);
    return e ? e : (int)len;
}

int sock_read(struct socket *s, uint32_t ubuf, uint32_t len) {
    if (s->kind == SOCK_TCP) {
        return s->tcp ? tcp_read(s->tcp, ubuf, len, s->timeout) : -ENOTCONN;
    }
    if (!s->peer) {
        return -ENOTCONN;
    }
    if (len == 0) {
        return 0;                      /* 和檔案、pipe 一樣：不等，也不丟掉封包 */
    }
    if (len > IP_MTU) {
        len = IP_MTU;                  /* 一次最多就是一個封包：放不到東西的那些頁不用看 */
    }
    if (!user_range_ok(ubuf, len, 1)) {
        return -EFAULT;                /* 先看過：不要等了很久、拿到了才發現沒地方放 */
    }
    uint32_t give_up = pit_ticks() + s->timeout;
    while (!s->head) {
        int e = s->timeout ? sleep_on_until(&s->readers, give_up) : sleep_on_intr(&s->readers);
        if (e && !s->head) {           /* 時間到的同一刻也可能剛好有東西來 */
            return e;
        }
        if (user_pages_in(ubuf, len, 1) != 0) {
            return -EFAULT;            /* 等的時候別條執行緒把這一塊 munmap 掉了（Step 49）：封包留給下一個人。這裡可能又睡過，所以回去再看有沒有 */
        }
    }
    struct packet *p = s->head;
    uint32_t n = p->len < len ? p->len : len;
    s->head = p->next;                 /* 先從佇列拿下來再抄：抄的時候可能要讀硬碟（Step 35），睡著時別人會拿到同一個 */
    if (!s->head) {
        s->tail = 0;
    }
    s->queued--;
    int e = copy_to_user(ubuf, p->data, n);
    kfree(p);
    return e ? e : (int)n;
}

/* 沒連上的、聽的也要答得出來：讀了馬上拿到錯誤，也是「不用等」*/
int sock_ready(struct socket *s, int out) {
    if (s->listener) return out || tcp_waiting(s->listener);
    if (s->kind == SOCK_TCP) return !s->tcp || tcp_ready(s->tcp, out);
    return out || s->head || !s->peer;
}

void sock_close(struct socket *s) {
    struct socket **link = &all;
    while (*link != s) {
        link = &(*link)->next;
    }
    *link = s->next;
    if (s->listener) tcp_unlisten(s->listener);
    if (s->tcp) tcp_close(s->tcp);     /* 只是說「我不要了」：連線還要好好結束，那是 netd 的事 */
    flush(s);
    kfree(s);                          /* 沒有 fd 指著它了，也沒有人睡在上面：睡著的 system call 自己拿著一份參考（Step 49）*/
}

void sock_deliver(int kind, uint16_t local, uint32_t peer, uint16_t peer_port, const uint8_t *data, uint32_t len) {
    uint32_t flags = irq_save();
    struct socket *s = find(kind, local);
    if (!s || s->peer != peer || s->peer_port != peer_port) {
        net_drop(&net_drops.nobody);
    } else if (s->queued == SOCK_QUEUE) {
        net_drop(&net_drops.queue_full);
    } else {
        struct packet *p = kmalloc(sizeof *p + len);
        if (!p) {
            net_drop(&net_drops.no_memory);
        } else {
            for (uint32_t i = 0; i < len; i++) {
                p->data[i] = data[i];
            }
            p->next = 0;
            p->len = len;
            if (s->tail) s->tail->next = p; else s->head = p;
            s->tail = p;
            s->queued++;
            wake_all(&s->readers);
            poll_changed();
        }
    }
    irq_restore(flags);
}
