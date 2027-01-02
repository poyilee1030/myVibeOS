/* =============================================================================
 * clock.c — CLOCK.ELF：一直在動的視窗（Step 55）
 * =============================================================================
 *  沒有人知道現在幾點（沒有讀 RTC），所以從開機開始算。秒針一秒一格，分針一分鐘一格；下面的數字一秒換十次
 * ========================================================================== */
#include "win.h"

/* sin(0°)、sin(6°)…sin(90°) × 1000：一圈 60 格，四分之一圈就夠了，其他的翻過去 */
static const short quarter[16] = { 0, 105, 208, 309, 407, 500, 588, 669, 743, 809, 866, 914, 951, 978, 995, 1000 };

static int sine(int k) {                          /* 第 k 格，一圈 60 格 */
    k %= 60;
    int v = quarter[k % 30 <= 15 ? k % 30 : 30 - k % 30];
    return k < 30 ? v : -v;
}

/* 從中心往第 k 格的方向，從 from 到 to，一路放方塊 */
static void hand(struct win *w, int cx, int cy, int k, int from, int to, int thick, unsigned color) {
    for (int r = from; r <= to; r++) {
        int x = cx + r * sine(k) / 1000, y = cy - r * sine(k + 15) / 1000;
        fill(&w->in, x - thick / 2, y - thick / 2, thick, thick, color);
    }
}

int main(void) {
    struct win w;
    if (win_open(&w, "Clock") != 0) {
        puts("clock: open it on the desk: desk clock\n");
        return 1;
    }
    int cx = w.in.w / 2, r = (w.in.w < w.in.h - 24 ? w.in.w : w.in.h - 24) / 2 - 8, cy = r + 8;
    for (;;) {
        unsigned ms = now_ms(), s = ms / 1000;
        char line[12] = "00:00:00.0";
        unsigned digit[7] = { s / 36000 % 10, s / 3600 % 10, s / 600 % 6, s / 60 % 10, s / 10 % 6, s % 10, ms / 100 % 10 };
        static const char where[7] = { 0, 1, 3, 4, 6, 7, 9 };
        for (int i = 0; i < 7; i++) line[(int)where[i]] = (char)('0' + digit[i]);
        fill(&w.in, 0, 0, w.in.w, w.in.h, 0xF0F0E8);
        for (int k = 0; k < 60; k++) hand(&w, cx, cy, k, k % 5 ? r - 3 : r - 10, r, k % 5 ? 1 : 3, 0x404040);
        hand(&w, cx, cy, (int)(s / 720 % 60), 0, r / 2, 5, 0x202020);
        hand(&w, cx, cy, (int)(s / 60 % 60), 0, r * 3 / 4, 3, 0x202020);
        hand(&w, cx, cy, (int)(s % 60), 0, r - 12, 1, 0xD02020);
        text(&w.in, w.font, cx - 40, w.in.h - 20, line, 0x202020);
        win_show(&w, 0, 0, w.in.w, w.in.h);
        struct event e;
        unsigned next = ms - ms % 100 + 100;      /* 下一個十分之一秒。等的時候有事件就拿掉 */
        for (int left; (left = (int)(next - now_ms())) > 0; ) win_event(&e, left);
    }
}
