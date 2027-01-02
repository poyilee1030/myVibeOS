/* =============================================================================
 * edit.c — EDIT.ELF：文字編輯器（Step 57）
 * =============================================================================
 *      edit notes.txt          打開（沒有這個檔案就是新的，存檔的時候才建）
 *      edit hi.c 12            打開，游標在第 12 列
 *  方向鍵、Home、End、PgUp、PgDn 移動。Ctrl+S 存檔、Ctrl+F 找字、Ctrl+K 刪掉一列、Ctrl+Q 離開。
 *
 *  【記憶體裡的樣子】檔案照 '\n' 切成一列一列，每一列自己一塊 malloc 來的記憶體。結尾是 '\n' 的檔案，最後會多一個空的列，
 *   所以「每兩列中間放一個 '\n'」接回去就和原本一模一樣：沒有改過的檔案存回去，一個 byte 都不會多。
 *
 *  【存檔】先寫到同一個目錄裡的另一個檔案，全部寫好了才換名字（kernel/fat.c 的 fat_rename）。寫到一半硬碟滿了或斷電，
 *   原本的檔案都還在。
 *
 *  【畫面】記得現在螢幕上每一列是什麼，只送不一樣的那幾列。控制碼見 kernel/ansi.h。
 * ========================================================================== */
#include "ansi.h"
#include "ulib.h"

#define ROWS    (ANSI_ROWS - 1)            /* 最下面一列是狀態列 */
#define WIDTH   (ANSI_COLS - 2)            /* 第 79 格放「>」（後面還有），第 80 格不用：寫了它，游標會自己換到下一列 */
#define CTRL(c) ((c) & 31)

enum { K_UP = 256, K_DOWN, K_RIGHT, K_LEFT, K_HOME, K_END, K_DEL, K_PGUP, K_PGDN, K_ESC, K_NOTHING, K_CLOSED };

struct line {
    char *s;                               /* 沒有 '\n'，也沒有結尾的 0 */
    int len, room;
};
static struct line *lines;
static int nlines, lines_room;
static int cx, cy;                         /* 游標：第 cy 列的第 cx 個 byte 前面 */
static int want = -1;                      /* 上下移動時想待在第幾格；-1 = 照現在的 */
static int top, left;                      /* 畫面左上角是第幾列、第幾格 */
static int changed;                        /* 改過、還沒存 */
static char name[PATH_MAX + 1];
static char message[ANSI_COLS];            /* 狀態列上的一句話，按下一個鍵就換掉 */
static volatile int interrupted;

static void copy(char *to, const char *from, int n) {
    if (to < from) for (int i = 0; i < n; i++) to[i] = from[i];
    else           while (n-- > 0) to[n] = from[n];
}

/* ---------------------------------------------------------------- 一列一列的文字 */

static int room_for(struct line *l, int len) {
    if (len <= l->room) return 1;
    int room = len + len / 2 + 16;
    char *s = malloc((unsigned)room);
    if (!s) return 0;
    copy(s, l->s, l->len);
    free(l->s);
    l->s = s;
    l->room = room;
    return 1;
}

/* 在第 at 列的位置插進一個空的列；記憶體不夠回 0，什麼都沒變 */
static int insert_line(int at) {
    if (nlines == lines_room) {
        int room = nlines * 2 + 64;
        struct line *more = malloc((unsigned)room * sizeof *more);
        if (!more) return 0;
        for (int i = 0; i < nlines; i++) more[i] = lines[i];
        free(lines);
        lines = more;
        lines_room = room;
    }
    for (int i = nlines++; i > at; i--) lines[i] = lines[i - 1];
    lines[at] = (struct line){ 0, 0, 0 };
    return 1;
}

static void remove_line(int at) {
    free(lines[at].s);
    nlines--;
    for (int i = at; i < nlines; i++) lines[i] = lines[i + 1];
}

/* 把 n 個 byte 插進第 y 列的第 x 個位置 */
static int insert_text(int y, int x, const char *s, int n) {
    struct line *l = &lines[y];
    if (!room_for(l, l->len + n)) return 0;
    copy(l->s + x + n, l->s + x, l->len - x);
    copy(l->s + x, s, n);
    l->len += n;
    return 1;
}

static int split_line(void) {
    struct line *l;
    if (!insert_line(cy + 1)) return 0;
    l = &lines[cy];
    if (!insert_text(cy + 1, 0, l->s + cx, l->len - cx)) {
        remove_line(cy + 1);
        return 0;
    }
    l->len = cx;
    cy++;
    cx = 0;
    return 1;
}

/* 刪掉游標右邊的一個 byte；在一列的最後面就是刪掉換行：下一列接上來 */
static int delete_right(void) {
    struct line *l = &lines[cy];
    if (cx < l->len) {
        copy(l->s + cx, l->s + cx + 1, l->len - cx - 1);
        l->len--;
    } else if (cy + 1 < nlines) {
        if (!insert_text(cy, cx, lines[cy + 1].s, lines[cy + 1].len)) return 0;
        remove_line(cy + 1);
    }
    return 1;
}

/* ---------------------------------------------------------------- 第幾個 byte 與第幾格：Tab 佔到下一個 8 的倍數 */

static int next_col(int col, char c) {
    return c == '\t' ? (col + 8) & ~7 : col + 1;
}

static int col_of(const struct line *l, int x) {
    int col = 0;
    for (int i = 0; i < x; i++) col = next_col(col, l->s[i]);
    return col;
}

static int x_at(const struct line *l, int col) {
    int x = 0, c = 0;
    while (x < l->len && (c = next_col(c, l->s[x])) <= col) x++;
    return x;
}

/* ---------------------------------------------------------------- 畫面 */

static char shown[ANSI_ROWS][ANSI_COLS];   /* 螢幕上現在是什麼；全部是 0 = 還沒畫過 */
static char out[4096];                     /* 一次畫面的變化湊在一起，一次 write */
static int nout;

static void send(const char *s, int n) {
    for (int i = 0; i < n && nout < (int)sizeof out; i++) out[nout++] = s[i];
}

static void send_goto(int row, int col) {
    char num[12];
    int i;
    send("\033[", 2);
    i = int_text(row + 1, num, sizeof num);
    send(num + i, (int)sizeof num - i);
    send(";", 1);
    i = int_text(col + 1, num, sizeof num);
    send(num + i, (int)sizeof num - i);
    send("H", 1);
}

/* 第 row 列應該是 text 這 n 個字（後面補空白到 ANSI_COLS - 1 格）：和螢幕上的一樣就不送 */
static void show_row(int row, char *text, int n, int reverse) {
    int same = 1, end;
    while (n < ANSI_COLS - 1) text[n++] = ' ';
    for (int i = 0; i < n; i++) {
        same &= shown[row][i] == text[i];
        shown[row][i] = text[i];
    }
    if (same) return;
    for (end = n; end > 0 && text[end - 1] == ' '; end--) { }
    send_goto(row, 0);
    if (reverse) send("\033[7m", 4);
    send(text, end);
    send("\033[K", 3);                     /* 後面的用「清到這一列結尾」，不用一格一格送空白 */
    if (reverse) send("\033[m", 3);
}

static int add(char *to, int n, const char *s) {
    while (*s && n < ANSI_COLS - 1) to[n++] = *s++;
    return n;
}

static int add_int(char *to, int n, int v) {
    char num[13];
    num[12] = 0;
    return add(to, n, num + int_text(v, num, 12));
}

static void say(const char *a, const char *b) {
    message[add(message, add(message, 0, a), b)] = 0;
}

/* ask 是正在問的話（0 = 平常的狀態列）：游標停在它的後面 */
static void draw(const char *ask) {
    char row[ANSI_COLS];
    int col = col_of(&lines[cy], cx), n;
    if (cy < top) top = cy;
    if (cy >= top + ROWS) top = cy - ROWS + 1;
    if (col < left || col >= left + WIDTH) left = col < WIDTH ? 0 : col - WIDTH / 2;
    for (int y = 0; y < ROWS; y++) {
        int c = 0;
        n = 0;
        if (top + y < nlines) {
            const struct line *l = &lines[top + y];
            for (int x = 0; x < l->len && c < left + WIDTH; x++) {
                int to = next_col(c, l->s[x]);
                char shape = l->s[x] == '\t' ? ' ' : l->s[x] < ' ' || l->s[x] > '~' ? '?' : l->s[x];     /* 中文之類：字型裡沒有，一個 byte 一個 ? */
                for (; c < to; c++) if (c >= left && c < left + WIDTH) row[n++] = shape;
                if (c >= left + WIDTH && x + 1 < l->len) row[n++] = '>';
            }
        }
        show_row(y, row, n, 0);
    }
    if (ask) {
        n = add(row, 0, ask);
    } else {
        int len = strlen(name);            /* 太長只留後面（檔名在那裡）：不然後面的話會被擠出去，包括「沒有存好」 */
        n = add(row, 0, len == 0 ? "(no name)" : len > 16 ? "..." : name);
        if (len > 16) n = add(row, n, name + len - 13);
        n = add(row, n, changed ? " (changed)  line " : "  line ");
        n = add_int(row, n, cy + 1);
        n = add(row, n, " of ");
        n = add_int(row, n, nlines);
        n = add(row, n, "  ");
        n = add(row, n, message[0] ? message : "^S save  ^F find  ^K cut line  ^Q quit");
    }
    int end = n;
    show_row(ROWS, row, n, 1);
    if (ask) send_goto(ROWS, end < ANSI_COLS - 1 ? end : ANSI_COLS - 2);
    else     send_goto(cy - top, col - left);
    for (int done = 0, r; done < nout; done += r > 0 ? r : 0) {
        if ((r = write(1, out + done, nout - done)) < 0 && r != -EINTR) break;     /* 終端機滿了又剛好有人按 Ctrl+C：只寫了一部分 */
    }
    nout = 0;
}

/* ---------------------------------------------------------------- 鍵盤 */

static char keys[16];
static int nkeys, next_key;

/* 下一個 byte；-1 = 沒有了。wait = 0：現在沒有就算了，不等 */
static int next_byte(int wait) {
    if (next_key == nkeys) {
        struct pollent p = { 0, POLL_IN, 0 };
        nkeys = next_key = 0;
        if (!wait && poll(&p, 1, 0) <= 0) return -1;
        int n = read(0, keys, sizeof keys);
        if (n <= 0) return n == -EINTR ? K_NOTHING : -1;
        nkeys = n;
    }
    return (unsigned char)keys[next_key++];
}

/* 一個鍵。方向鍵是 ESC [ 開頭的一串；後面馬上沒有東西的 ESC，就是 Esc 那個鍵 */
static int get_key(void) {
    int c = next_byte(1), num = 0;
    if (c < 0) return K_CLOSED;
    if (c != 27) return c;
    if ((c = next_byte(0)) < 0) return K_ESC;
    if (c > 255) return c;
    if (c != '[') {
        next_key--;                        /* 按了 Esc 又很快按了別的：那一個還沒用 */
        return K_ESC;
    }
    while ((c = next_byte(0)) >= ' ' && c < '@') {      /* 數字之外的（「;」之類）也要收完，不認得的鍵才不會有半截變成字 */
        if (c >= '0' && c <= '9' && num < 100) num = num * 10 + c - '0';
    }
    switch (c) {
    case 'A': return K_UP;
    case 'B': return K_DOWN;
    case 'C': return K_RIGHT;
    case 'D': return K_LEFT;
    case 'H': return K_HOME;
    case 'F': return K_END;
    case '~': return num == 3 ? K_DEL : num == 5 ? K_PGUP : num == 6 ? K_PGDN : K_NOTHING;
    }
    return K_NOTHING;
}

/* 在狀態列問一句話，讓人打字。1 = 按了 Enter；0 = 按了 Esc，不要了。answer 原本的內容留著，可以接著改 */
static int ask_line(const char *question, char *answer, int size) {
    int len = strlen(answer);
    for (;;) {
        char row[ANSI_COLS];
        int n = add(row, 0, question), room = ANSI_COLS - 2 - n;
        row[add(row, n, len > room ? answer + len - room : answer)] = 0;          /* 放不下就看後面：正在打的是那裡 */
        draw(row);
        int c = get_key();
        interrupted = 0;                   /* 問話的時候按 Ctrl+C：不理它，也不要留到下一個鍵才說 */
        if (c == '\n' || c == '\r') return len > 0;
        if (c == K_ESC || c == K_CLOSED) return 0;
        if (c == '\b' && len > 0) answer[--len] = 0;
        if (c >= ' ' && c <= '~' && len < size - 1) {
            answer[len++] = (char)c;
            answer[len] = 0;
        }
    }
}

/* y 或 n；Esc 是 0 */
static int ask_yes_no(const char *question) {
    for (;;) {
        draw(question);
        int c = get_key();
        interrupted = 0;
        if (c == 'y' || c == 'Y') return 'y';
        if (c == 'n' || c == 'N') return 'n';
        if (c == K_ESC || c == K_CLOSED) return 0;
    }
}

/* ---------------------------------------------------------------- 檔案 */

static const char *reason(int e) {
    return e == -ENOSPC ? "the disk is full" : e == -EBUSY ? "another program has it open" : e == -EINVAL ? "not a name this disk can hold" :
           e == -ENAMETOOLONG ? "the name is too long" : e == -EISDIR ? "it is a directory" : e == -ENOTDIR || e == -ENOENT ? "no such directory" :
           e == -ENOMEM ? "not enough memory" : "disk error";
}

static int load(void) {
    int fd = open(name), size, got = 0, n;
    if (fd == -ENOENT) {
        say("new file", "");
        return insert_line(0) ? 0 : -ENOMEM;
    }
    if (fd < 0) return fd;
    size = lseek(fd, 0, SEEK_END);
    char *text = size < 0 ? 0 : malloc((unsigned)size + 1);
    if (!text) {
        close(fd);
        return size < 0 ? size : -ENOMEM;
    }
    lseek(fd, 0, SEEK_SET);
    while (got < size && (n = read(fd, text + got, size - got)) > 0) got += n;
    close(fd);
    if (got != size) return -EIO;          /* 讀不完整就不能打開：存回去會把沒讀到的弄丟 */
    for (int at = 0, end; at <= size; at = end + 1) {
        for (end = at; end < size && text[end] != '\n'; end++) { }
        struct line *l;
        if (!insert_line(nlines)) return -ENOMEM;
        l = &lines[nlines - 1];
        if (end == at) continue;           /* 空的列不用記憶體 */
        if (!(l->s = malloc((unsigned)(end - at)))) return -ENOMEM;
        l->len = l->room = end - at;
        copy(l->s, text + at, end - at);
    }
    free(text);
    return 0;
}

static char block[4096];                   /* 存檔時湊滿了才 write：每次 write 都是硬碟上的一批，一個字一次太慢 */
static int nblock;

static int flush_block(int fd) {
    int n = nblock ? write(fd, block, nblock) : 0;
    if (n >= 0 && n != nblock) n = -ENOSPC;
    nblock = 0;
    return n < 0 ? n : 0;
}

static int write_text(int fd, int *total) {
    int r;
    nblock = 0;
    for (int y = 0; y < nlines; y++) {
        for (int x = 0; x <= lines[y].len; x++) {
            if (x == lines[y].len && y == nlines - 1) break;              /* 最後一列後面沒有 '\n' */
            if (nblock == (int)sizeof block && (r = flush_block(fd)) != 0) return r;
            block[nblock++] = x < lines[y].len ? lines[y].s[x] : '\n';
            ++*total;
        }
    }
    return flush_block(fd);
}

/* 寫到 E<數字>.TMP，再換成 path。數字從 pid 開始，找一個沒有人用的：上次斷電留下來的那一個，可能是唯一的一份。
 * 回 0 或負的錯誤碼；不是 0 的話 path 和原本一模一樣 */
static int save_as(const char *path) {
    char temp[PATH_MAX + 20];
    int dir = 0, n, r, fd, total = 0, num = getpid();
    for (int i = 0; path[i]; i++) if (path[i] == '/') dir = i + 1;
    copy(temp, path, dir);                 /* 同一個目錄：換名字只能在同一個目錄裡 */
    temp[dir] = 'E';
    do {
        n = add_int(temp + dir, 1, num++);
        temp[dir + add(temp + dir, n, ".TMP")] = 0;
        if ((fd = open(temp)) >= 0) close(fd);
    } while (fd >= 0 || fd == -EBUSY || fd == -EISDIR);
    if ((fd = creat(temp)) < 0) return fd;
    r = write_text(fd, &total);
    close(fd);
    if (r == 0) r = rename(temp, path);
    if (r != 0) {
        unlink(temp);
        return r;
    }
    changed = 0;
    char bytes[13];
    bytes[12] = 0;
    say("saved, bytes: ", bytes + int_text(total, bytes, 12));
    return 0;
}

/* 1 = 存好了 */
static int save(void) {
    char other[PATH_MAX + 1];
    int r = name[0] ? save_as(name) : -EINVAL;
    while (r == -EINVAL || r == -ENAMETOOLONG || r == -EISDIR || r == -ENOTDIR || r == -ENOENT) {      /* 是名字不行：換一個，打的字不能丟 */
        other[0] = 0;
        if (!ask_line(!name[0] && r == -EINVAL ? "Save as: " : r == -ENAMETOOLONG ? "That path is too long. Save as: " : "That name does not work. Save as: ", other, sizeof other)) {
            say("not saved", "");
            return 0;
        }
        int fd = open(other);
        if (fd >= 0) close(fd);
        if (fd >= 0 && ask_yes_no("There is already a file with that name. Replace it? (y/n)") != 'y') continue;
        if ((r = save_as(other)) == 0) copy(name, other, sizeof other);
    }
    if (r != 0) say("NOT SAVED: ", reason(r));
    return r == 0;
}

/* ---------------------------------------------------------------- 找字：從游標的下一個字開始，到檔尾再從頭 */
static void find(void) {
    static char word[40];
    if (!ask_line("Find: ", word, sizeof word)) return;
    int n = strlen(word);
    for (int i = 0; i <= nlines; i++) {    /* 多一次：繞回來之後，游標前面的那一段也要看 */
        int y = (cy + i) % nlines;
        for (int x = i ? 0 : cx + 1; x + n <= lines[y].len; x++) {
            int k = 0;
            while (k < n && lines[y].s[x + k] == word[k]) k++;
            if (k < n) continue;
            cy = y;
            cx = x;
            want = -1;
            return;
        }
    }
    say("not found: ", word);
}

/* ---------------------------------------------------------------- */

static void up_down(int n) {
    if (want < 0) want = col_of(&lines[cy], cx);
    cy += n;
    if (cy < 0) cy = 0;
    if (cy > nlines - 1) cy = nlines - 1;
    cx = x_at(&lines[cy], want);
}

/* 會改到內容的鍵。回 0 = 記憶體不夠，什麼都沒變 */
static int edit_key(int c) {
    char byte = (char)c;
    int ok;
    want = -1;
    switch (c) {
    case '\n': case '\r':
        ok = split_line();
        break;
    case K_DEL:
        if (cx == lines[cy].len && cy == nlines - 1) return 1;
        ok = delete_right();
        break;
    case '\b':                             /* 退一步再往右刪 */
        if (cx == 0 && cy == 0) return 1;
        if (cx > 0) {
            cx--;
        } else {
            cy--;
            cx = lines[cy].len;
        }
        ok = delete_right();
        break;
    case CTRL('k'):                        /* 最後一列只清空：拿掉的話，前一列的換行也不見了 */
        if (cy == nlines - 1) {
            if (!lines[cy].len) return 1;
            lines[cy].len = 0;
        } else {
            remove_line(cy);
        }
        cx = 0;
        ok = 1;
        break;
    default:
        if (c != '\t' && (c < ' ' || c == 127 || c > 255)) return 1;
        ok = insert_text(cy, cx, &byte, 1);
        cx += ok;
    }
    changed |= ok;
    return ok;
}

static void on_interrupt(int sig) {
    interrupted = sig;
}

int main(int argc, char **argv) {
    int r = 0, c;
    if (argc > 3) {
        puts("usage: edit <file> [line]\n");
        return 1;
    }
    if (argc > 1) {
        int len = strlen(argv[1]);
        if (len <= PATH_MAX) copy(name, argv[1], len);
        r = len > PATH_MAX ? -ENAMETOOLONG : load();
    } else if (!insert_line(0)) {
        r = -ENOMEM;
    }
    if (r != 0) {
        eputs("edit: cannot open ");
        eputs(argc > 1 ? argv[1] : "");
        eputs(": ");
        eputs(reason(r));
        eputs("\n");
        return 1;
    }
    if (argc > 2) {
        int n = 0;
        for (const char *s = argv[2]; *s >= '0' && *s <= '9' && n < 1000000; s++) n = n * 10 + *s - '0';
        cy = n < 1 ? 0 : n > nlines ? nlines - 1 : n - 1;
    }
    signal(SIGINT, on_interrupt);          /* 沒有接住的話，Ctrl+C 會讓還沒存的字全部不見 */
    write(1, "\033[m\033[2J", 7);
    for (;;) {
        if (next_key == nkeys || message[0]) draw(0);      /* 已經打進來的鍵先做完，再畫一次就好；有話要說的話一定要畫出來 */
        c = get_key();
        message[0] = 0;
        if (interrupted) {
            interrupted = 0;
            say("^C does nothing here; ^Q leaves", "");
        }
        switch (c) {
        case K_UP:      up_down(-1); break;
        case K_DOWN:    up_down(1); break;
        case K_PGUP:    up_down(-(ROWS - 1)); break;
        case K_PGDN:    up_down(ROWS - 1); break;
        case K_HOME:    cx = 0; want = -1; break;
        case K_END:     cx = lines[cy].len; want = -1; break;
        case K_LEFT:
            if (cx > 0)      cx--;
            else if (cy > 0) cx = lines[--cy].len;
            want = -1;
            break;
        case K_RIGHT:
            if (cx < lines[cy].len) {
                cx++;
            } else if (cy < nlines - 1) {
                cy++;
                cx = 0;
            }
            want = -1;
            break;
        case K_NOTHING: case K_ESC: break;
        case CTRL('s'): save(); break;
        case CTRL('f'): find(); break;
        case CTRL('q'):
            if (changed) {
                c = ask_yes_no("Save the changes? (y = save, n = leave without saving, Esc = stay)");
                if (c == 0 || (c == 'y' && !save())) break;
            }
            /* fall through */
        case K_CLOSED:
            write(1, "\033[m\033[2J\033[H", 10);
            return c == K_CLOSED;
        default:
            if (!edit_key(c)) say("NOT ENOUGH MEMORY: save now", "");
        }
    }
}
