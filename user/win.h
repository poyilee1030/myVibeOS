/* =============================================================================
 * win.h — 在桌面上開視窗的程式用的小函式庫（Step 55；user/win.c），與它和桌面的約定
 * =============================================================================
 *  桌面（desk.c）fork、exec 這個程式之前，先替它開好三個 fd：
 *    3  事件，從桌面來：就是 read(畫面的 fd) 的 struct event，只是 EV_MOVE 的 x、y 是在視窗裡的位置，不是動了多少。
 *       第一件一定是 EV_SIZE：視窗多大。讀到檔尾 = 視窗關了
 *    4  要求，到桌面去：struct request，一次一整個
 *    5  像素，shm：寬 × 高個 32 位元的數字，接著是 4096 bytes 的字型
 *  像素不走 pipe：一個視窗幾十萬 bytes，抄進 kernel 再抄出來太慢。pipe 上只說「哪裡變了」。
 * ========================================================================== */
#ifndef WIN_H
#define WIN_H

#include "draw.h"
#include "ulib.h"

#define WIN_EVENTS   3
#define WIN_REQUESTS 4
#define WIN_PIXELS   5

#define EV_SIZE      16                   /* x、y = 寬、高 */

struct request {
    short type;                           /* 下面兩種；不認得的，桌面不理 */
    short x, y, w, h;                     /* REQ_SHOW：這一塊畫好了，請抄去疊 */
    char title[22];                       /* REQ_TITLE */
};
#define REQ_SHOW     1
#define REQ_TITLE    2

struct win {
    struct canvas in;                     /* 畫在這裡：自己的記憶體，畫到一半別人看不到 */
    struct canvas shared;                 /* 和桌面共用的那一塊；win_show 才抄過去 */
    const unsigned char *font;
};

int  win_open(struct win *w, const char *title);            /* 0，或不是桌面開的 -1 */
void win_show(struct win *w, int x, int y, int width, int height);   /* 這一塊畫好了 */
int  win_event(struct event *e, int ms);                    /* 1 = 拿到一件；0 = 等了 ms 毫秒都沒有（負的 = 一直等）。視窗關了就直接結束程式 */

#endif /* WIN_H */
