/* =============================================================================
 * get.c — 抓一個網頁（Step 47）
 * =============================================================================
 *  get http://10.0.2.2:8000/notes.txt：內容寫到標準輸出，所以 get … > page.htm 與 get … | wc 都能用；
 *  狀態與錯誤寫到 fd 2。結束碼：整份都拿到、也都寫出去了 0，不然 1。
 *
 *  用 HTTP/1.0：一條連線只問一件事，對方送完就關。網址的每一段交給不同的一層：
 *      http://  example.com  :80   /index.html
 *      說什麼話  DNS 查成位址  TCP  寫在要求裡
 *
 *  TCP 給的是一串 byte，回應的邊界要自己找：標頭一行一行，到空行為止；後面全是內容，到 Content-Length 或檔尾為止。
 *  一行可能被切在兩次 read 中間，所以讀的人（next）一次只給一個 byte，不管它是哪一次來的。
 *  不做的：https（要加密）、轉址（只說要去哪裡）、chunked（HTTP/1.1 才有，對方還是用了就說不會）。
 * ========================================================================== */
#include "ulib.h"

#define PORT        80
#define PATIENCE    30000              /* 對方這麼久沒有消息就算了（毫秒）*/
#define HEAD_MAX    32768              /* 標頭最多讀這麼多：沒有結尾的標頭不能讀一輩子 */
#define NAME_MAX_   256

static char host[NAME_MAX_], request[1024];
static char buf[4096];                 /* 從 fd 讀進來、還沒用掉的：buf[at] 到 buf[have] */
static int fd, at, have, trouble;      /* trouble：read 的錯誤；0 = 好好的檔尾 */
static char line[512];                 /* 一行標頭；太長的只留前面，後面照樣讀過去 */

static int fail(const char *what, const char *why) {
    eputs("get: ");
    eputs(what);
    eputs(why);
    eputs("\n");
    return 1;
}

static const char *error_text(int e) {
    switch (e) {
    case -ECONNREFUSED: return ": nobody is listening there";
    case -ETIMEDOUT:    return ": no answer";
    case -EHOSTUNREACH: return ": no such machine";
    case -EPIPE:
    case -ECONNRESET:   return ": the connection was cut";
    case -ENOBUFS:      return ": too many connections";
    case -EINTR:        return ": interrupted";
    default:            return ": network error";
    }
}

/* 對方寫的字要印到畫面上：只留看得見的，不然它可以移動游標、改顏色 */
static void show(const char *s) {
    for (; *s; s++) write(2, *s >= ' ' && *s < 127 ? s : "?", 1);
}

/* 下一個 byte；沒有了回 -1（檔尾或出錯，看 trouble）*/
static int next(void) {
    if (at == have) {
        int n = read(fd, buf, sizeof buf);
        if (n <= 0) {
            trouble = n;
            return -1;
        }
        at = 0;
        have = n;
    }
    return (unsigned char)buf[at++];
}

/* 讀一行標頭到 line，不含換行。規格是 \r\n，只有 \n 的也收。回 0：連線先結束了，或標頭太長（left 用完了）*/
static int next_line(int *left) {
    int n = 0, c;
    while (--*left > 0 && (c = next()) >= 0) {
        if (c == '\n') {
            if (n > 0 && line[n - 1] == '\r') n--;
            line[n] = 0;
            return 1;
        }
        if (n < (int)sizeof line - 1) line[n++] = (char)c;
    }
    return 0;
}

static char lower(char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; }

/* line 是不是 name 這個標頭（大小寫不分）；是的話回傳值從哪裡開始，不是回 0 */
static const char *header(const char *name) {
    int i = 0;
    while (name[i] && lower(line[i]) == name[i]) i++;
    if (name[i] || line[i] != ':') return 0;
    const char *v = line + i + 1;
    while (*v == ' ' || *v == '\t') v++;
    return v;
}

/* 一個不是負的整數，後面只能有空白。不對或太大回 -1 */
static int number(const char *s) {
    int v = 0;
    if (*s < '0' || *s > '9') return -1;
    for (; *s >= '0' && *s <= '9'; s++) {
        if (v > (0x7FFFFFFF - 9) / 10) return -1;
        v = v * 10 + *s - '0';
    }
    while (*s == ' ' || *s == '\t') s++;
    return *s ? -1 : v;
}

static int add(int n, const char *s) {  /* 接到 request 後面；放不下回一個超過大小的數 */
    while (*s && n < (int)sizeof request) request[n++] = *s++;
    return *s ? (int)sizeof request + 1 : n;
}

static int starts(const char *s, const char *with) {
    while (*with && lower(*s) == *with) s++, with++;
    return !*with;
}

/* 網址拆成 host、port、路徑。request 填好整個要求。回傳要求有多長，負的 = 不是能用的網址（已經印了）*/
static int parse(const char *url, int *port) {
    const char *s = url;
    if (starts(s, "https://")) return fail(url, ": https needs encryption, which we do not have"), -1;
    if (starts(s, "http://")) s += 7;
    int n = 0;
    while (*s && *s != '/' && *s != ':' && *s != '?' && *s != '#') {
        if (n == (int)sizeof host - 1) return fail(url, ": the name is too long"), -1;
        host[n++] = *s++;
    }
    host[n] = 0;
    *port = PORT;
    const char *digits = s;
    if (*s == ':') {
        *port = 0;
        for (s++; *s >= '0' && *s <= '9' && *port < 65536; s++) *port = *port * 10 + *s - '0';
    }
    if (n == 0 || *port < 1 || *port > 65535 || (*s && *s != '/' && *s != '?' && *s != '#')) {
        return fail(url, ": not an address like http://example.com/"), -1;
    }
    int len = add(0, "GET ");
    if (*s != '/') len = add(len, "/");    /* 只有名字的話，要的是首頁 */
    for (; *s && *s != '#' && len < (int)sizeof request; s++) request[len++] = *s;   /* # 後面是給瀏覽器自己看的，不送 */
    len = add(len, " HTTP/1.0\r\nHost: ");   /* 一台機器可以有好多個網站，所以要說是找哪一個 */
    len = add(len, host);
    for (; *digits == ':' || (*digits >= '0' && *digits <= '9'); digits++) {
        if (len < (int)sizeof request) request[len++] = *digits;
    }
    len = add(len, "\r\nUser-Agent: myVibeOS\r\nConnection: close\r\n\r\n");
    if (len > (int)sizeof request) return fail(url, ": too long"), -1;
    return len;
}

static int dial(const char *url, int port) {
    unsigned ip = parse_ip(host);
    if (!ip) {
        int e = resolve(host, &ip);
        if (e) {
            eputs("get: ");
            eputs(host);
            eputs(": ");
            eputs(resolve_error(e));
            eputs("\n");
            return 1;
        }
    }
    int e = fd = socket(SOCK_TCP, PATIENCE);
    if (e >= 0) e = connect(fd, ip, port);
    return e < 0 ? fail(url, error_text(e)) : 0;
}

/* 內容：size 個，或到檔尾（size = -1）*/
static int body(const char *url, int size) {
    int got = 0;
    while (size < 0 || got < size) {
        if (at == have) {
            at = have = 0;
            int c = next();            /* 讀一批進來 */
            if (c < 0) break;
            at--;
        }
        int n = have - at;
        if (size >= 0 && n > size - got) n = size - got;
        emit(buf + at, n);             /* 一次 read 來的一起寫，不是一個一個 */
        if (out_error) return fail("standard output", ": write error");
        at += n;
        got += n;
    }
    if (trouble) return fail(url, error_text(trouble));
    if (size >= 0 && got < size) {
        eputs("get: ");
        eputs(url);
        eputs(": the connection ended after ");
        eputd(got);
        eputs(" of ");
        eputd(size);
        eputs(" bytes\n");
        return 1;
    }
    eputs("get: ");
    eputd(got);
    eputs(" bytes\n");
    return 0;
}

int main(int argc, char **argv) {
    if (argc != 2) {
        eputs("usage: get URL, for example get http://10.0.2.2:8000/notes.txt\n");
        return 1;
    }
    const char *url = argv[1];
    at = have = trouble = 0;
    int port, len = parse(url, &port);
    if (len < 0 || dial(url, port)) return 1;
    signal(SIGPIPE, SIG_IGN);          /* 一連上就被切斷的話，write 會讓我們被結束，一個字都來不及說 */
    for (int done = 0, n; done < len; done += n) {
        n = write(fd, request + done, len - done);
        if (n < 0) return fail(url, error_text(n));
    }
    signal(SIGPIPE, SIG_DFL);          /* 標準輸出的那一種照舊：get … | 讀夠就走的人，我們也跟著停 */

    int left = HEAD_MAX, size = -1, code, moved = 0;
    const char *odd = 0;               /* 內容會讀不出來的原因：先看狀態，真的要讀內容的時候才算錯 */
    static char status[sizeof line], where[sizeof line];
    if (!next_line(&left)) return fail(url, trouble ? error_text(trouble) : have ? ": that is not a web server" : ": no answer, they just closed");
    /* HTTP/1.0 200 OK：版本、三位數字、給人看的說明（可以沒有）*/
    const char *s = line + 5;
    if (!starts(line, "http/")) return fail(url, ": that is not a web server");
    while (*s && *s != ' ') s++;
    while (*s == ' ') s++;
    code = s[0] >= '1' && s[0] <= '5' && s[1] >= '0' && s[1] <= '9' && s[2] >= '0' && s[2] <= '9' ? (s[0] - '0') * 100 + (s[1] - '0') * 10 + s[2] - '0' : 0;
    if (!code) return fail(url, ": that is not a web server");
    for (int i = 0; (status[i] = s[i]); i++) { }
    for (;;) {
        if (!next_line(&left)) return fail(url, trouble ? error_text(trouble) : left <= 0 ? ": the headers never end" : ": the connection ended in the middle of the headers");
        if (!line[0]) break;           /* 空行：標頭到這裡為止 */
        const char *v;
        if ((v = header("content-length"))) {
            int n = number(v);
            if (n < 0 || (size >= 0 && n != size)) odd = ": a Content-Length that makes no sense";   /* 兩個不一樣的：不知道該信哪一個 */
            size = n;
        } else if (header("transfer-encoding")) {
            odd = ": they send it in chunks, which we cannot read";
        } else if ((v = header("location"))) {
            moved = 1;
            for (int i = 0; (where[i] = v[i]); i++) { }
        }
    }
    if (code / 100 != 2) {             /* 沒有拿到要的東西：那一頁是給人看的說明，不寫進檔案 */
        eputs("get: ");
        eputs(url);
        eputs(": ");
        show(status);
        if (moved) {
            eputs(", it is now at ");
            show(where);
        }
        eputs("\n");
        return 1;
    }
    return odd ? fail(url, odd) : body(url, size);
}
