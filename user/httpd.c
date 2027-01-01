/* =============================================================================
 * httpd.c — 網頁伺服器（Step 48）
 * =============================================================================
 *  httpd [port]：在 port（沒寫就是 80）上等人來，把 /WWW 底下的檔案給他。/ 是 INDEX.HTM，/STATUS 是當場算的。
 *  一直跑到 Ctrl+C 為止。每回答一次印一行。
 *
 *  【一個客人一個行程】accept 到一個，就 fork 一個出來服務他，自己馬上回去等下一個。瀏覽器會先多開幾條連線、
 *  什麼都不說；一次只服務一個人的話，就卡在那一條上，後面的都進不來。
 *  【孩子誰來收】wait 一次只能等一個指名的，這裡不能停下來等。所以 fork 兩次：中間那個馬上結束，孫子變成孤兒，
 *  以後由 pid 0 收（Step 20）。
 *  【不相信客人】要求多長、多久說完、要哪個檔案，都是他說的：長度與時間有上限，路徑一段一段看。
 * ========================================================================== */
#include "ulib.h"

#define PORT     80
#define PATIENCE 5000                  /* 這麼久沒有動靜就不等了（毫秒）：讀是他沒說話，寫是他不收 */
#define ASK_TIME 10000                 /* 整個要求說了這麼久就不聽了：每 4 秒擠一個 byte 也不行。最後一次 read 可能再多等 PATIENCE */
#define SEND_TRIES 6                   /* 送的時候多等幾次：30 秒都不收，才是真的不要了 */
#define ROOT     "/WWW"

static char ask[2048];                 /* 他的要求。標頭都不看，可是要讀完 */
static char out[8192];                 /* 要送的：標頭，後面接內容 */
static int  len;

/* ------------------------------------------------------------------ 寫到 out 後面；放不下的不要 */
static void add(const char *s) {
    while (*s && len < (int)sizeof out) out[len++] = *s++;
}
static void addn(int v) {
    char d[12];
    for (int i = int_text(v, d, sizeof d); i < (int)sizeof d; i++) {
        if (len < (int)sizeof out) out[len++] = d[i];
    }
}

/* 全部送出去；他不在了，或 SEND_TRIES 次都沒有進展，回 0。
 *  只等一個 PATIENCE 的話，線不好的人會被誤殺：同一段掉三次，光等重送就要 1＋2＋4 秒（Step 46）*/
static int send(int fd, const char *p, int n) {
    for (int stuck = 0; n > 0; stuck = 0) {
        int w;
        while ((w = write(fd, p, n)) == -ETIMEDOUT && ++stuck < SEND_TRIES) { }
        if (w <= 0) return 0;
        p += w;
        n -= w;
    }
    return 1;
}

static void head(const char *status, const char *type, int size) {
    len = 0;
    add("HTTP/1.0 ");
    add(status);
    add("\r\nServer: myVibeOS\r\nContent-Type: ");
    add(type);
    add("\r\nContent-Length: ");
    addn(size);
    add("\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n");
}

/* ------------------------------------------------------------------ 讀要求 */

/* 讀到空行為止。回傳多長；0 = 他什麼都沒說；-1 = 太長；-2 = 說到一半就沒了 */
static int listen_to(int fd) {
    int n = 0, seen = 0;
    unsigned start = now_ms();
    while (n < (int)sizeof ask - 1) {
        int r = read(fd, ask + n, (int)sizeof ask - 1 - n);
        if (r <= 0 || now_ms() - start > ASK_TIME) return n ? -2 : 0;
        for (int end = n + r; n < end; n++) {          /* 空行可能切在兩次 read 中間，所以一路數：連續兩個換行，中間的 \r 不算 */
            if (ask[n] == '\n' && ++seen == 2) return ask[n + 1] = 0, n + 1;
            if (ask[n] != '\n' && ask[n] != '\r') seen = 0;
        }
    }
    return -1;
}

static int hex(char c) {
    return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

/* 網址裡的路徑 → 檔案的路徑，放在 ROOT 底下。不能用的回 0。先把 %2e 變回「.」再檢查：反過來的話，%2e%2e 就走得出去 */
static int file_path(const char *url, char *path) {
    int n = 0, from;
    for (const char *r = ROOT; *r; r++) path[n++] = *r;
    while (*url == '/') {
        while (*url == '/') url++;
        path[n++] = '/';
        from = n;
        for (; *url && *url != '/' && *url != '?'; url++) {
            char c = *url;
            if (c == '%') {
                int hi = hex(url[1]), lo = hi < 0 ? -1 : hex(url[2]);
                if (lo < 0) return 0;
                c = (char)(hi << 4 | lo);
                url += 2;
            }
            if (c <= ' ' || c > '~' || c == '/' || n >= PATH_MAX - 10) return 0;
            path[n++] = c;
        }
        if (n > from && path[from] == '.') return 0;               /* . 與 ..：不准往上走。磁碟上也沒有「.」開頭的檔名 */
    }
    if (path[n - 1] == '/') {
        for (const char *i = "INDEX.HTM"; *i; i++) path[n++] = *i;
    }
    path[n] = 0;
    return 1;
}

static int same(const char *a, const char *b) {        /* 大小寫不分：磁碟上的檔名也不分 */
    for (; *a && *b; a++, b++) {
        char x = *a >= 'a' && *a <= 'z' ? (char)(*a - 32) : *a;
        if (x != *b) return 0;
    }
    return *a == *b;
}

static const char *type_of(const char *path) {         /* 瀏覽器照這個決定怎麼畫，不看檔名 */
    static const char *const types[][2] = {
        { ".HTM", "text/html; charset=utf-8" }, { ".TXT", "text/plain; charset=utf-8" }, { ".CSS", "text/css" },
        { ".JS", "text/javascript" }, { ".SVG", "image/svg+xml" }, { ".PNG", "image/png" } };
    const char *dot = path;
    for (; *path; path++) if (*path == '.') dot = path;
    for (unsigned i = 0; i < sizeof types / sizeof types[0]; i++) {
        if (same(dot, types[i][0])) return types[i][1];
    }
    return "application/octet-stream";
}

/* ------------------------------------------------------------------ 當場算的那一頁 */

static void row(const char *name, int v, const char *unit) {
    add("\n<tr><th>");
    add(name);
    add("<td>");
    addn(v);
    add(unit);
}

static void status_page(void) {
    static struct psent task[16];
    static struct connent conn[20];
    struct sysinfo s;
    sysinfo(&s);
    add("<!doctype html><html lang=\"zh-Hant\"><meta charset=\"utf-8\"><meta name=\"viewport\" content=\"width=device-width\">"
        "<title>現在的 myVibeOS</title><link rel=\"icon\" href=\"data:,\"><link rel=\"stylesheet\" href=\"/STYLE.CSS\">"
        "\n<h1>這台機器現在的樣子</h1><p>這一頁不是檔案，是剛剛算出來的。重新整理，數字就會變。</p><table>");
    row("開機到現在", (int)(s.ticks / s.hz), " 秒");
    row("空的記憶體", (int)(s.free_frames * 4), " KB");
    row("從硬碟讀過", (int)s.disk_reads, " 個磁區");
    row("CPU", (int)s.cpus, " 顆");
    add("</table>\n<h2>正在跑的</h2><table><tr><th>PID<th>狀態<th>名字");
    int n = ps(task, 16);
    for (int i = 0; i < n; i++) {
        add("\n<tr><td>");
        addn((int)task[i].pid);
        add("<td>");
        add(task[i].state);
        add("<td>");
        add(task[i].name);
    }
    add("</table>\n<h2>TCP 連線</h2><table><tr><th>這裡的 port<th>對方<th>狀態");
    n = netstat(conn, 20);
    for (int i = 0; i < n; i++) {
        add("\n<tr><td>");
        addn((int)conn[i].local);
        add("<td>");
        for (int shift = 24; shift >= 0 && conn[i].peer; shift -= 8) {
            addn((int)(conn[i].peer >> shift & 255));
            add(shift ? "." : ":");
        }
        if (conn[i].peer) addn((int)conn[i].peer_port);
        add("<td>");
        add(conn[i].state);
    }
    add("</table>\n<p><a href=\"/\">回首頁</a></p></html>\n");
}

/* ------------------------------------------------------------------ 回答 */

static void note(const char *what, const char *code, int size) {      /* 一次寫完一行：好幾個行程同時在印 */
    char l[96];
    int n = 0;
    for (const char *s = "httpd: "; *s; s++) l[n++] = *s;
    for (; *what && *what != '\r' && *what != '\n' && n < 64; what++) l[n++] = *what > ' ' && *what < 127 ? *what : *what == ' ' ? ' ' : '?';
    l[n++] = ' ';
    for (int i = 0; i < 3; i++) l[n++] = code[i];
    if (size >= 0) {
        char d[12];
        l[n++] = ' ';
        for (int i = int_text(size, d, sizeof d); i < (int)sizeof d; i++) l[n++] = d[i];
    }
    l[n++] = '\n';
    write(1, l, n);
}

static void answer(int fd, const char *what, const char *status, const char *body_of, int with_body) {
    static char body[sizeof out];
    int size;
    if (body_of) {                                     /* 錯誤：一頁說明 */
        len = 0;
        add("<!doctype html><meta charset=\"utf-8\"><title>");
        add(status);
        add("</title><h1>");
        add(status);
        add("</h1><p>");
        add(body_of);
        add("</p>\n");
    } else {
        len = 0;
        status_page();
    }
    size = len;
    for (int i = 0; i < size; i++) body[i] = out[i];   /* 標頭要先說多長，所以先把內容做出來 */
    head(status, "text/html; charset=utf-8", size);
    note(what, status, size);
    if (send(fd, out, len) && with_body) send(fd, body, size);
}

static void refuse(int fd, const char *what, const char *status, const char *why) {
    answer(fd, what, status, why, 1);
    /* 他可能還在送。沒讀完就關，送出去的是 RST，他會把剛收到的回答丟掉（Step 45）：讀到他關為止，也只等 PATIENCE 這麼久 */
    unsigned start = now_ms();
    for (int got = 0, n; got < 65536 && now_ms() - start < PATIENCE && (n = read(fd, ask, sizeof ask)) > 0; got += n) { }
}

static void talk(int fd) {
    int n = listen_to(fd), body = 1;
    if (n == 0) return;                                /* 瀏覽器先開好、沒用到的那種：不用說什麼 */
    if (n == -1) return refuse(fd, "too long", "431 Request Header Fields Too Large", "你的要求太長了。");
    if (n == -2) return refuse(fd, "unfinished", "408 Request Timeout", "等了很久，你還沒說完。");
    /* GET /路徑 HTTP/1.1 */
    char *url = ask, *end;
    while (*url > ' ') url++;
    if (*url != ' ' || url[1] != '/') return refuse(fd, ask, "400 Bad Request", "看不懂你的要求。");
    for (end = ++url; *end > ' '; end++) { }
    if (*end != ' ' || end[1] != 'H' || end[2] != 'T' || end[3] != 'T' || end[4] != 'P' || end[5] != '/') {
        return refuse(fd, ask, "400 Bad Request", "看不懂你的要求。");
    }
    *end = 0;
    if (ask[0] == 'H' && ask[1] == 'E' && ask[2] == 'A' && ask[3] == 'D' && ask[4] == ' ') {
        body = 0;
    } else if (ask[0] != 'G' || ask[1] != 'E' || ask[2] != 'T' || ask[3] != ' ') {
        return refuse(fd, ask, "501 Not Implemented", "這裡只會 GET 與 HEAD。");
    }
    char path[PATH_MAX + 1];
    int ok = file_path(url, path);
    if (ok && same(path, ROOT "/STATUS")) return answer(fd, ask, "200 OK", 0, body);
    int f = ok ? open(path) : -ENOENT, size = f < 0 ? f : lseek(f, 0, SEEK_END);
    int none = f == -ENOENT || f == -ENOTDIR || f == -EISDIR || f == -ENAMETOOLONG;
    if ((f < 0 && !none) || (f >= 0 && (size < 0 || lseek(f, 0, SEEK_SET) < 0))) {
        return refuse(fd, ask, "500 Internal Server Error", "這台機器自己出錯了。");
    }
    if (f < 0) return answer(fd, ask, "404 Not Found", "沒有這一頁。", body);
    head("200 OK", type_of(path), size);
    note(ask, "200", size);
    for (int left = body ? size : 0; ; len = 0) {      /* 標頭和第一塊一起送；檔案讀多少送多少，不用整個放進記憶體 */
        int room = (int)sizeof out - len, r = left ? read(f, out + len, left < room ? left : room) : 0;
        if (r > 0) len += r;
        if (!send(fd, out, len) || r <= 0) return;     /* 讀到一半出錯：直接關。說好的長度不夠，他看得出來 */
        left -= r;
    }
}

/* fork 兩次，讓孫子去服務 fd。行程表滿了回 0 */
static int hand_over(int door, int fd) {
    int code = 1, mid = fork();
    if (mid < 0) return 0;
    if (mid == 0) {
        int pid = fork();
        if (pid) exit(pid < 0);
        close(door);
        talk(fd);
        exit(0);                                       /* fd 也關了：客人看到檔尾，就知道送完了 */
    }
    wait(mid, &code);
    return code == 0;
}

int main(int argc, char **argv) {
    int port = 0, door = socket(SOCK_TCP, PATIENCE);
    for (const char *p = argc > 1 ? argv[1] : "80"; *p; p++) port = *p >= '0' && *p <= '9' && port < 65536 ? port * 10 + *p - '0' : 65536;
    int e = door < 0 ? door : bind(door, port);
    if (e == 0) e = listen(door, 8);
    if (e) {
        eputs(e == -EADDRINUSE ? "httpd: somebody already listens on that port\n" : "httpd: cannot listen; usage: httpd [port]\n");
        return 1;
    }
    puts("httpd: waiting on port ");
    putd(port);
    puts(", Ctrl+C to stop\n");
    for (;;) {
        int fd = accept(door);
        if (fd < 0) {                                  /* 記憶體一時不夠：客人還在佇列裡，等一下再領 */
            sleep(50);
            continue;
        }
        while (!hand_over(door, fd)) sleep(50);        /* 行程表滿了：等前面的客人走。這時新來的在佇列裡等 */
        close(fd);                                     /* 一定要關：這裡還拿著的話，孫子關了也不算關，客人一直等不到結束 */
    }
}
