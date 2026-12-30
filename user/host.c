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
    /* 整行湊好才寫：好幾個行程同時在印，一段一段寫會混在一起 */
    static char line[320];
    int n = 0;
    for (; name[n]; n++) line[n] = name[n];
    for (const char *s = " has address "; *s; s++) line[n++] = *s;
    for (int shift = 24; shift >= 0; shift -= 8) {
        char d[12];
        for (int i = int_text((int)(ip >> shift & 255), d, sizeof d); i < (int)sizeof d; i++) line[n++] = d[i];
        line[n++] = shift ? '.' : '\n';
    }
    emit(line, n);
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
