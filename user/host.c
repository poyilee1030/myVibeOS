/* =============================================================================
 * host.c — 查名字（Step 33）
 * =============================================================================
 *  host example.com：印出它的位址。給好幾個名字就一個名字一個行程，同時去問，誰先查到誰先印。
 *  結束碼：全部都查到 0，有一個不行就是 1。
 * ========================================================================== */
#include "ulib.h"

static int look_up(const char *name) {
    unsigned ip = 0;
    int e = resolve(name, &ip);
    if (e) {
        eputs("host: ");
        eputs(name);
        eputs(": ");
        eputs(resolve_error(e));
        eputs("\n");
        return 1;
    }
    puts(name);
    puts(" has address ");
    putip(ip);
    puts("\n");
    return 0;
}

int main(int argc, char **argv) {
    if (argc < 2) {
        eputs("usage: host NAME..., for example host example.com\n");
        return 1;
    }
    if (argc == 2) return look_up(argv[1]);
    int kids[ARG_COUNT_MAX], bad = 0;
    for (int i = 1; i < argc; i++) {
        kids[i] = fork();
        if (kids[i] == 0) exit(look_up(argv[i]));
        if (kids[i] < 0) bad |= look_up(argv[i]);   /* 行程不夠：自己來 */
    }
    for (int i = 1; i < argc; i++) {
        int code = 0;
        if (kids[i] > 0 && wait(kids[i], &code) == 0) bad |= code != 0;
    }
    return bad;
}
