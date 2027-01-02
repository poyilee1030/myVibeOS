/* =============================================================================
 * gfx.c — GFX.ELF：換成圖形模式，畫漸層、方塊與一行字（Step 52）
 * =============================================================================
 *  gfx         畫完等一個鍵，結束。畫面自己換回文字
 *  gfx font    把字型印出來（主機上的 scripts/screen-check.py 用它認畫面上的字）
 *  gfx loop    fork 一個，兩個一直畫，不結束：拿來按 Ctrl+Alt+Backspace（Ctrl+C 沒有用，Step 53），與看停機的時候畫面乾不乾淨
 *  gfx crash   畫完寫壞指標：被結束之後也要回到文字
 *  gfx test    其他的：第二個人開、fork 之後兩邊都能畫、不合理的 mmap、kill
 * ========================================================================== */
#include "draw.h"
#include "ulib.h"

static unsigned char font[FONT_BYTES];
static struct screeninfo info;
static struct canvas screen;

static int same(const char *a, const char *b) {
    while (*a && *a == *b) a++, b++;
    return *a == *b;
}

/* 開畫面、把像素接進來。回 fd，或負的錯誤碼 */
static int start(void) {
    int fd = screen_open(&info, font);
    if (fd < 0) return fd;
    int at = mmap(fd, (int)(info.height * info.row_bytes), MAP_SHARED);
    if (at < 0) return at;
    screen = (struct canvas){ (unsigned *)at, (int)info.width, (int)info.height, (int)info.row_bytes / 4 };
    return fd;
}

static void picture(void) {
    for (int y = 0; y < screen.h; y++) {           /* 左上黑，往右變紅，往下變藍 */
        for (int x = 0; x < screen.w; x++) {
            screen.at[y * screen.row + x] = (unsigned)(x / 4) << 16 | (unsigned)(y / 3);
        }
    }
    fill(&screen, 100, 100, 200, 120, 0xFF0000);
    fill(&screen, 400, 100, 200, 120, 0x00FF00);
    fill(&screen, 700, 100, 200, 120, 0x0000FF);
    fill(&screen, 1000, 700, 200, 200, 0xFFFFFF);  /* 超出右邊與下面：只畫看得到的那一角 */
    text(&screen, font, 100, 300, "Hello from ring 3! 1024 x 768 pixels, 8 x 16 font.", 0xFFFF00);
}

static void print_font(void) {
    static const char hex[] = "0123456789abcdef";
    for (int c = ' '; c < 127; c++) {
        char line[40] = "font ";
        for (int i = 0; i < 16; i++) {
            line[5 + i * 2] = hex[font[c * 16 + i] >> 4];
            line[6 + i * 2] = hex[font[c * 16 + i] & 15];
        }
        line[37] = '\n';
        puts(line);
    }
}

static int failed(const char *what, int code) {    /* 準備的步驟就失敗了：說是哪一步，不要怪到後面的檢查 */
    puts("gfx: cannot ");
    puts(what);
    puts(": ");
    putd(code);
    puts("\n");
    return 0;
}

static int child_fills(int x) {                    /* 子行程畫一塊就結束 */
    int pid = fork(), code = -1;
    if (pid == 0) {
        fill(&screen, x, 500, 50, 50, 0xFF00FF);
        exit(0);
    }
    wait(pid, &code);
    return code == 0 && screen.at[510 * screen.row + x + 10] == 0xFF00FF;
}

static int test(int fd) {
    struct screeninfo other;
    int pid = fork(), code = -1, ok = 1;
    if (pid < 0) return failed("fork with the screen open", pid);
    if (pid == 0) exit(screen_open(&other, font) == -EBUSY ? 0 : 1);
    wait(pid, &code);
    puts(code == 0 ? "gfx: a second program gets -16\n" : "gfx: a second program GOT IN\n");
    ok &= code == 0;
    int bytes = (int)(info.height * info.row_bytes);
    int bad = mmap(fd, bytes + 1, MAP_SHARED) == -EINVAL && mmap(fd, bytes, 0) == -EINVAL && mmap(fd, 0, MAP_SHARED) == -EINVAL;
    puts(bad ? "gfx: too long, private, empty: -22\n" : "gfx: a BAD MMAP worked\n");
    int again = mmap(fd, 4096, MAP_SHARED);        /* 第二次映射看到的是同一塊 */
    if (again < 0) return failed("map the screen again", again);
    *(volatile unsigned *)again = 0x123456;
    int shared = screen.at[0] == 0x123456 && munmap(again) == 0 && child_fills(200);
    puts(shared ? "gfx: two mappings and a child all draw on the same screen\n" : "gfx: the screen is NOT SHARED\n");
    close(fd);                                     /* 映射還在，所以還是圖形模式 */
    int held = screen_open(&other, font) == -EBUSY;
    munmap((int)screen.at);                        /* 這一次才是最後一個 */
    fd = start();
    puts(held && fd >= 0 ? "gfx: closed after the last mapping is gone, opened again\n" : "gfx: open and close are WRONG\n");
    if (fd < 0) return 0;
    picture();
    pid = fork();                                  /* 父行程結束，子行程還拿著：被殺掉才換回文字 */
    if (pid < 0) return failed("fork again", pid);
    if (pid == 0) for (;;) sleep(1000);
    close(fd);
    munmap((int)screen.at);
    held &= screen_open(&other, font) == -EBUSY;
    kill(pid, SIGKILL);
    wait(pid, 0);
    fd = screen_open(&other, font);
    puts(held && fd >= 0 ? "gfx: held by a child until it was killed\n" : "gfx: a killed child did NOT let go\n");
    return ok && bad && shared && held && fd >= 0;
}

int main(int argc, char **argv) {
    const char *what = argc > 1 ? argv[1] : "";
    int fd = start();
    if (fd < 0) {
        puts("gfx: cannot open the screen: ");
        putd(fd);
        puts("\n");
        return 1;
    }
    if (same(what, "font")) {
        print_font();
        return 0;
    }
    picture();
    if (same(what, "test")) {
        int ok = test(fd);
        puts(ok ? "gfx: all as expected\n" : "gfx: FAILED\n");
        return !ok;
    }
    puts("gfx: drawn\n");                          /* 圖形模式時看不到，換回文字之後才在畫面上 */
    if (same(what, "crash")) *(volatile int *)16 = 1;
    if (same(what, "loop")) {                      /* 兩個行程，在兩顆 CPU 上就有兩邊同時在畫 */
        fork();
        for (;;) picture();
    }
    struct event e;
    do {                                           /* Step 53：圖形模式時按鍵不進主控台，變成事件 */
        if (read(fd, (char *)&e, sizeof e) < 0) return 1;
    } while (e.type != EV_KEY || e.x != EV_DOWN);
    return 0;
}
