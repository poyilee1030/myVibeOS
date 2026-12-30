/* =============================================================================
 * dns.c — 名字 → 位址（Step 33；要用的程式在 Makefile 裡多連一個 dns.o）
 * =============================================================================
 *  DNS 是一問一答的兩個 UDP 封包。查名字在 ring 3 做，kernel 只負責把封包送到。
 *  問誰：根目錄有 DNS.TXT（內容像「10.0.2.2 10053」）就照它說的，沒有就問 10.0.2.3 的 port 53，
 *  那是 QEMU 給的，它會轉給主機自己的 DNS。
 *
 * 【UDP 可能掉】等 2 秒沒有回答就再送一次，最多三次。這 2 秒從送出去算起，中間來了別的東西也不重算。三次用同一個識別碼：第一次的回答晚到，照樣能用。
 *
 * 【回答不能信】識別碼要對、問題要和我問的一樣；裡面的每一個長度、每一個指標都先確定沒有超出封包。
 *  名字可以用指標指到前面出現過的地方，壞的封包會指成一個圈，所以跳的次數有上限。
 *
 * 【CNAME】答案常常是「它的本名是另一個名字」，再接著那個名字的位址，所以不能拿第一筆當位址。
 * ========================================================================== */
#include "ulib.h"

#define TRIES     3
#define WAIT_MS   2000
#define SLICE_MS  100                  /* read 一次最多等這麼久：好知道 2 秒過了沒有 */
#define MSG_MAX   512                  /* UDP 上的 DNS 最多這麼長 */
#define NAME_TEXT 256
#define TYPE_A     1
#define TYPE_CNAME 5
#define CLASS_IN   1                   /* Internet；別的類別裡，A 不是 IPv4 位址 */
#define BUSY_MAX   20                  /* 網卡忙、送不出去：隔 100 ms 再試，最多這麼多次 */

static unsigned char ask[MSG_MAX], msg[MSG_MAX];

static int get16(const unsigned char *p) { return p[0] << 8 | p[1]; }

static char lower(char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; }

static int same_name(const char *a, const char *b) {
    while (*a && lower(*a) == lower(*b)) a++, b++;
    return lower(*a) == lower(*b);
}

/* 「www.example.com」→ 3www7example3com0。回傳寫了幾 bytes；名字不合規定回 0 */
static int put_name(unsigned char *out, const char *name) {
    int at = 0, len = strlen(name);
    if (len == 0 || len > 253) return 0;
    while (*name) {
        int n = 0;
        while (name[n] && name[n] != '.') n++;
        if (n == 0 || n > 63) return 0;
        out[at++] = (unsigned char)n;
        for (int i = 0; i < n; i++) out[at++] = (unsigned char)name[i];
        name += n;
        if (*name == '.') name++;      /* 結尾多一個點也可以 */
    }
    out[at++] = 0;
    return at;
}

/* 從 msg[at] 讀一個名字，寫成有點的字串。回傳這個名字「在原地」佔到哪裡為止；壞的回 -1 */
static int get_name(int size, int at, char text[NAME_TEXT]) {
    int end = -1, used = 0, jumps = 0;
    for (;;) {
        if (at >= size) return -1;
        int n = msg[at];
        if (n >= 0xC0) {               /* 指標：後面的在別的地方 */
            if (at + 1 >= size || ++jumps > 16) return -1;
            if (end < 0) end = at + 2;
            at = (n & 0x3F) << 8 | msg[at + 1];
            continue;
        }
        if (n > 63) return -1;
        at++;
        if (n == 0) {
            text[used ? used - 1 : 0] = 0;   /* 蓋掉最後一個點 */
            return end < 0 ? at : end;
        }
        if (at + n > size || used + n + 1 >= NAME_TEXT) return -1;
        for (int i = 0; i < n; i++) text[used++] = (char)msg[at + i];
        text[used++] = '.';
        at += n;
    }
}

/* msg 是不是我那個問題的回答：識別碼、QR 位元、問題那一段都要和送出去的一樣 */
static int is_mine(int size, int asked) {
    if (size < asked || msg[0] != ask[0] || msg[1] != ask[1] || !(msg[2] & 0x80) || get16(msg + 4) != 1) return 0;
    for (int i = 12; i < asked; i++) {
        if (lower((char)msg[i]) != lower((char)ask[i])) return 0;
    }
    return 1;
}

/* 在答案裡找 want 的位址；遇到「本名是另一個」就改找那一個。每一輪都從頭找，不靠順序 */
static int find_address(int size, int asked, const char *name, unsigned *ip) {
    static char want[NAME_TEXT], owner[NAME_TEXT];
    int code = msg[3] & 15, count = get16(msg + 6);
    if (code) return code == 3 ? DNS_NO_NAME : DNS_REFUSED;
    int n = 0;
    for (; name[n]; n++) want[n] = name[n];
    if (n && want[n - 1] == '.') n--;
    want[n] = 0;
    for (int hops = 0; hops < 8; hops++) {
        int at = asked, alias = -1, alias_end = 0;
        for (int i = 0; i < count; i++) {
            at = get_name(size, at, owner);
            if (at < 0 || at + 10 > size) return DNS_BAD;
            int type = get16(msg + at), class = get16(msg + at + 2), len = get16(msg + at + 8);
            at += 10;                  /* 種類、類別、保存多久、長度 */
            if (at + len > size) return DNS_BAD;
            if (class == CLASS_IN && same_name(owner, want)) {
                if (type == TYPE_A && len == 4) {
                    *ip = (unsigned)get16(msg + at) << 16 | (unsigned)get16(msg + at + 2);
                    return 0;
                }
                if (type == TYPE_CNAME) alias = at, alias_end = at + len;
            }
            at += len;
        }
        if (alias < 0) return msg[2] & 2 ? DNS_TOO_LONG : DNS_NO_ADDRESS;   /* TC：放不下，後面的沒寄 */
        if (get_name(size, alias, want) != alias_end) return DNS_BAD;   /* 名字要剛好用完它自己說的長度 */
    }
    return DNS_BAD;                    /* 本名的本名的本名……：繞圈了 */
}

/* DNS.TXT：「位址 port」。讀不到或看不懂就用預設的 */
static void which_server(unsigned *ip, int *port) {
    char text[32], *p = text;
    int fd = open("/DNS.TXT"), n = fd < 0 ? 0 : read(fd, text, sizeof text - 1);
    if (fd >= 0) close(fd);
    *ip = IP4(10, 0, 2, 3);
    *port = 53;
    text[n > 0 ? n : 0] = 0;
    while (*p && *p != ' ' && *p != '\n') p++;
    int more = *p == ' ', v = 0;
    *p++ = 0;
    unsigned a = parse_ip(text);
    if (!a) return;
    *ip = a;
    while (more && *p >= '0' && *p <= '9' && v < 65536) v = v * 10 + *p++ - '0';
    if (v > 0 && v < 65536) *port = v;
}

/* 只有數字和點：是位址，或打錯的位址，不是名字。沒有一個頂層網域是純數字的，問了也沒有用 */
static int only_numbers(const char *s) {
    int digits = 0;
    for (; (*s >= '0' && *s <= '9') || *s == '.'; s++) digits += *s != '.';
    return *s == 0 && digits;
}

int resolve(const char *name, unsigned *ip) {
    unsigned server;
    if (only_numbers(name)) return DNS_NUMBERS;
    int port, n = put_name(ask + 12, name);
    if (!n) return DNS_NO_NAME;
    which_server(&server, &port);

    struct sysinfo s;
    sysinfo(&s);
    unsigned id = s.ticks * 40503u + (unsigned)getpid() * 257u;   /* 沒有真的亂數：只求每次不一樣，擋不住存心猜的人 */
    ask[0] = (unsigned char)(id >> 8);
    ask[1] = (unsigned char)id;
    ask[2] = 1;                        /* RD：請你幫我一路問到底 */
    ask[5] = 1;                        /* 一個問題 */
    int asked = 12 + n;
    ask[asked++] = 0;                  /* 這四格都要寫：同一個行程問第二個名字時，這裡是上一個名字的字 */
    ask[asked++] = TYPE_A;
    ask[asked++] = 0;
    ask[asked++] = 1;                  /* IN */

    int fd = socket(SOCK_UDP, SLICE_MS), r = fd < 0 ? fd : connect(fd, server, port);
    if (r == 0) r = DNS_TIMEOUT;
    for (int i = 0; i < TRIES && r == DNS_TIMEOUT; i++) {
        int w, busy = 0;
        while ((w = write(fd, (char *)ask, asked)) == -ENOBUFS && busy++ < BUSY_MAX) {
            sleep(100);                /* 網卡忙、沒送出去：不算問過，也不能怪名稱伺服器沒有回答 */
        }
        if (w < 0) {
            r = w;
            break;
        }
        unsigned start = now_ms();
        while (now_ms() - start < WAIT_MS) {   /* 不是我的回答：不理它，繼續等到 2 秒為止 */
            int size = read(fd, (char *)msg, sizeof msg);
            if (size == -ETIMEDOUT) continue;
            if (size < 0) {
                r = size;
                break;
            }
            if (is_mine(size, asked)) {
                r = find_address(size, asked, name, ip);
                break;
            }
        }
    }
    if (fd >= 0) close(fd);
    return r;
}

/* resolve 失敗的原因，用一句話說 */
const char *resolve_error(int e) {
    return e == DNS_NO_NAME    ? "no such name"
         : e == DNS_NO_ADDRESS ? "the name exists, but it has no address"
         : e == DNS_TIMEOUT    ? "no answer from the name server"
         : e == DNS_REFUSED    ? "the name server could not answer"
         : e == DNS_TOO_LONG   ? "the answer does not fit in one packet"
         : e == DNS_BAD        ? "the answer makes no sense"
         : e == DNS_NUMBERS    ? "only numbers: not a name, and an address is four of them, 0 to 255"
         :                       "cannot reach the name server";
}
