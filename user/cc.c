/* =============================================================================
 * cc.c — CC.ELF：小的 C 編譯器（Step 58 是骨架，Step 59 加上型別，寫得出真的程式）
 * =============================================================================
 *      cc lib.c hi.c hi.elf    前面都是原始檔，照順序當成一份；最後一個是產物。沒有另外的組譯器與連結器
 *
 *  【一邊讀一邊吐】從頭讀到尾只有一次。next() 一次切下一個詞；下面照文法一層叫一層的函式看懂它，看懂一點就馬上把機器碼
 *   放進 text。中間沒有樹，也沒有組合語言。
 *
 *  【堆疊機器】每一個運算都是同一招：左邊算好在 eax，推進堆疊；右邊算好在 eax；把左邊拿回來，算，結果放 eax。
 *   很慢，可是再複雜的式子都不用想「暫存器夠不夠」。
 *
 *  【先空著】往前跳的時候還不知道要跳多遠，先留 4 個 byte，知道了再用 patch() 回來填。
 *
 *  【型別】只有 int、char、void 和它們的指標。型別決定三件事：從記憶體拿幾個 byte、加 1 是走幾個 byte、兩邊能不能放在一起。
 *   陣列不是型別，是「好幾個放在一起的變數」；它的名字就是第一個的位址。
 *
 *  語言：int char void、指標、一維陣列、全域與區域變數；+ - * / % & | ^ ~ << >> ! && || 比較、= += 之類、++ --；if else while for
 *   break continue return；函式、參數、遞迴；字串與字元常數、sizeof、轉型、註解、#define 名字 數字。
 *  沒有：struct union enum typedef、switch do goto、? :、函式指標、二維陣列、unsigned 之類、浮點數、#include。
 *  內建一個 syscall(號碼, a, b, c)，其他的都用它寫（硬碟上的 LIB.C）。看不懂的一律說「哪個檔案第幾行、看到什麼」，不產生檔案。
 *
 *  呼叫的規矩（自己的，和 gcc 的 cdecl 不一樣）：參數從左到右推，所以最後一個離 ebp 最近；呼叫的人收回堆疊；結果在 eax。
 * ========================================================================== */
#include "ulib.h"

#define TEXT_AT   0x40000000              /* 程式從這裡開始；ELF 的標頭也在這一段的最前面 */
#define STRING_AT 0x40100000              /* 字串常數：另外一段，只能讀。位址先講好，吐程式的時候就不用回頭填 */
#define DATA_AT   0x40180000              /* 有初始值的全域變數 */
#define ZERO_AT   0x40200000              /* 沒有初始值的：檔案裡不用放，只說要多大。heap 從它後面開始 */
#define PART_MAX  0x7F000                 /* 每一段最多快要 512 KB：加上標頭也不能碰到下一段 */
#define FRAME_MAX 48000                   /* 一個函式的區域變數：堆疊一共只有 64 KB */
#define DEEP_MAX  100                     /* 括號與大括號最多幾層：這個編譯器自己也是遞迴的，堆疊只有 64 KB */
#define CHAIN_MAX 400                     /* 等著右邊的運算最多幾個：a || a && a | a ( … 每一層括號可以有十個 */

static const char *file;                  /* 正在讀的原始檔，錯誤訊息用 */

/* ---------------------------------------------------------------- 出錯：說清楚就結束。產物還沒有建，所以不用收拾 */

/* 「hi.c:3: a'word'b」；word 可以是 0 */
static void fail(int line, const char *a, const char *word, int len, const char *b) {
    eputs(file);
    if (line) {
        eputs(":");
        eputd(line);
    }
    eputs(": ");
    eputs(a);
    if (word) {
        eputs("'");
        write(2, word, len < 40 ? len : 40);
        eputs("'");
    }
    eputs(b);
    eputs("\n");
    exit(1);
}

/* ---------------------------------------------------------------- 會長大的一塊記憶體 */

struct part {
    char *at;
    int len, room;
};
static struct part text, strings, data;
static int zero;                          /* ZERO_AT 那一段用了幾個 byte */

static void put(struct part *p, int byte) {
    if (p->len == p->room) {
        int room = p->room * 2 + 1024 < PART_MAX ? p->room * 2 + 1024 : PART_MAX;
        char *more = p->len < PART_MAX ? malloc((unsigned)room) : 0;
        if (!more) fail(0, "the program is too big", 0, 0, "");
        for (int i = 0; i < p->len; i++) more[i] = p->at[i];
        free(p->at);
        p->at = more;
        p->room = room;
    }
    p->at[p->len++] = (char)byte;
}

static void put4(struct part *p, int v) {
    for (int i = 0; i < 4; i++) put(p, v >> (8 * i));
}

/* ---------------------------------------------------------------- 切詞 */

enum {                                    /* 一個字的符號就用它自己的號碼 */
    T_END = 256, T_NUMBER, T_STRING, T_NAME, T_EQ, T_NE, T_LE, T_GE, T_AND, T_OR, T_LEFT, T_RIGHT, T_PLUS, T_MINUS,
    T_INT, T_CHAR, T_VOID, T_IF, T_ELSE, T_WHILE, T_FOR, T_BREAK, T_CONTINUE, T_RETURN, T_SIZEOF, T_UNKNOWN,
    T_SET = 512                           /* += 是 T_SET + '+'，<<= 是 T_SET + T_LEFT */
};
static const struct { const char *word; int token; } words[] = {
    { "int", T_INT }, { "char", T_CHAR }, { "void", T_VOID }, { "if", T_IF }, { "else", T_ELSE }, { "while", T_WHILE }, { "for", T_FOR },
    { "break", T_BREAK }, { "continue", T_CONTINUE }, { "return", T_RETURN }, { "sizeof", T_SIZEOF },
    { "do", T_UNKNOWN }, { "switch", T_UNKNOWN }, { "case", T_UNKNOWN }, { "default", T_UNKNOWN }, { "goto", T_UNKNOWN }, { "short", T_UNKNOWN },
    { "long", T_UNKNOWN }, { "signed", T_UNKNOWN }, { "unsigned", T_UNKNOWN }, { "float", T_UNKNOWN }, { "double", T_UNKNOWN }, { "struct", T_UNKNOWN },
    { "union", T_UNKNOWN }, { "enum", T_UNKNOWN }, { "typedef", T_UNKNOWN }, { "static", T_UNKNOWN }, { "const", T_UNKNOWN }, { "extern", T_UNKNOWN },
};

static const char *at, *end;              /* 讀到哪裡、檔案到哪裡為止 */
static int line;                          /* at 在第幾行 */
static int token;                         /* 現在看到的詞 */
static const char *word;                  /* 它在原始碼的哪裡、多長 */
static int word_len;
static int word_line, last_line;          /* 它在第幾行；前一個詞在第幾行 */
static int number;                        /* T_NUMBER 的值 */

static struct constant {                  /* #define 過的名字 */
    const char *name;
    int len, value;
} constants[256];
static int nconstants;

static int is_letter(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; }
static int is_digit(char c)  { return c >= '0' && c <= '9'; }

static int same(const char *a, int a_len, const char *b, int b_len) {
    for (int i = 0; i < a_len && i < b_len; i++) if (a[i] != b[i]) return 0;
    return a_len == b_len;
}

static int hex_digit(char c) {
    return is_digit(c) ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

/* 字串或字元常數裡的一個字；*s 走到它的後面。反斜線開頭的要翻譯 */
static int letter(const char **s) {
    static const char from[] = "ntrb\\\"'", to[] = "\n\t\r\b\\\"'";
    int c = *(*s)++, i = 0;
    if (c != '\\') return c;
    c = *(*s)++;
    while (from[i] && from[i] != c) i++;
    if (from[i]) return to[i];
    if (c >= '0' && c <= '7') {                          /* \0、\033：八進位，最多三位 */
        c -= '0';
        for (i = 1; i < 3 && **s >= '0' && **s <= '7'; i++) c = c * 8 + *(*s)++ - '0';
    } else {
        if (c != 'x' || hex_digit(**s) < 0) fail(word_line, "this compiler does not know ", *s - 2, 2, "");
        for (c = 0; hex_digit(**s) >= 0 && c < 256; (*s)++) c = c * 16 + hex_digit(**s);
    }
    if (c > 255) fail(word_line, "a character has only 8 bits: ", word, word_len, "");
    return (signed char)c;
}

/* 跳過空白與註解 */
static void skip_space(void) {
    for (;;) {
        while (at < end && (*at == ' ' || *at == '\t' || *at == '\r' || *at == '\n')) line += *at++ == '\n';
        if (end - at < 2 || at[0] != '/' || (at[1] != '/' && at[1] != '*')) return;
        if (at[1] == '/') {
            while (at < end && *at != '\n') at++;
        } else {
            int from = line;
            for (at += 2; end - at >= 2 && !(at[0] == '*' && at[1] == '/'); at++) line += *at == '\n';
            if (end - at < 2) fail(from, "the comment never ends", 0, 0, "");
            at += 2;
        }
    }
}

static void read_number(void) {
    int base = at[0] == '0' && end - at > 1 && (at[1] == 'x' || at[1] == 'X') ? 16 : 10, d;
    number = 0;
    if (base == 16) at += 2;
    while (at < end && (d = base == 16 ? hex_digit(*at) : is_digit(*at) ? *at - '0' : -1) >= 0) {
        at++;
        if (number > (0x7FFFFFFF - d) / base) fail(line, "the number is too big: ", word, (int)(at - word), "");
        number = number * base + d;
    }
    /* C 的 010 是 8：不認得，也不能默默當成 10 */
    if ((base == 10 && *word == '0' && at - word > 1) || at - word == 2 * (base == 16) || (at < end && is_letter(*at))) {
        fail(line, "a strange number: ", word, (int)(at - word) + (at < end && is_letter(*at)), "");
    }
    token = T_NUMBER;
}

static void next(void) {
    static const struct { char a, b; int token; } pairs[] = {
        { '=', '=', T_EQ }, { '!', '=', T_NE }, { '<', '=', T_LE }, { '>', '=', T_GE }, { '&', '&', T_AND }, { '|', '|', T_OR },
        { '<', '<', T_LEFT }, { '>', '>', T_RIGHT }, { '+', '+', T_PLUS }, { '-', '-', T_MINUS },
    };
    last_line = word_line;
    skip_space();
    word = at;
    word_line = line;
    if (at == end) {
        token = T_END;
    } else if (is_letter(*at)) {
        while (at < end && (is_letter(*at) || is_digit(*at))) at++;
        int len = (int)(at - word);
        token = T_NAME;
        for (unsigned i = 0; i < sizeof words / sizeof words[0]; i++) {
            if (same(word, len, words[i].word, strlen(words[i].word))) token = words[i].token;
        }
        if (token == T_UNKNOWN) fail(line, "this compiler does not know ", word, len, "");
        for (int i = 0; i < nconstants; i++) {
            if (same(word, len, constants[i].name, constants[i].len)) {
                token = T_NUMBER;
                number = constants[i].value;
            }
        }
    } else if (is_digit(*at)) {
        read_number();
    } else if (*at == '"' || *at == '\'') {
        char quote = *at++;
        for (; at < end && *at != quote && *at != '\n'; at++) {
            if (*at == '\\' && at + 1 < end && at[1] != '\n') at++;
        }
        if (at == end || *at != quote) fail(word_line, quote == '"' ? "the string never ends" : "the character never ends", 0, 0, "");
        at++;
        token = T_STRING;
        if (quote == '\'') {
            const char *s = word + 1;
            number = at - word > 2 ? letter(&s) : 0;
            if (s != at - 1 || at - word == 2) fail(line, "one character between two ' : ", word, (int)(at - word), "");
            token = T_NUMBER;
        }
    } else {
        token = (unsigned char)*at++;
        if (token < 33 || token > 126) fail(line, "a character that C does not use", 0, 0, "");
        for (unsigned i = 0; i < sizeof pairs / sizeof pairs[0]; i++) {
            if (at < end && *word == pairs[i].a && *at == pairs[i].b) {
                token = pairs[i].token;
                at++;
                break;
            }
        }
        if (at < end && *at == '=' && (token == T_LEFT || token == T_RIGHT || (token < 128 && (token == '+' || token == '-' || token == '*' || token == '/' ||
                                       token == '%' || token == '&' || token == '|' || token == '^')))) {
            token += T_SET;
            at++;
        }
    }
    word_len = (int)(at - word);
}

/* 這裡要是 t，不然就錯。行號用「前一個詞」的：少一個 ; 的時候，看到的已經是下一行了 */
static void expect(int t, const char *what) {
    if (token != t) {
        eputs(file);
        eputs(":");
        eputd(last_line);
        eputs(": expected ");
        eputs(what);
        if (token == T_END) eputs(", found the end of the file\n");
        else {
            eputs(", found '");
            write(2, word, word_len < 40 ? word_len : 40);
            eputs("'\n");
        }
        exit(1);
    }
    next();
}

/* ---------------------------------------------------------------- 型別：一個數字。指標是「指到的型別」加 4 */

enum { CHAR = 1, INT, VOID, POINTER = 4 };

static int size_of(int type) {
    if (type == VOID) fail(word_line, "a void has no size", 0, 0, "");
    return type == CHAR ? 1 : 4;
}

/* 給錯誤訊息用："char **" */
static const char *type_name(int type) {
    static char names[2][24];
    static int turn;
    char *s = names[turn ^= 1];
    const char *base = type % POINTER == CHAR ? "char" : type % POINTER == INT ? "int" : "void";
    int n = 0;
    while (base[n]) s[n] = base[n], n++;
    for (int i = 0; i < type / POINTER && n < 20; i++) {
        if (i == 0) s[n++] = ' ';
        s[n++] = '*';
    }
    s[n] = 0;
    return s;
}

static int is_type(int t) { return t == T_INT || t == T_CHAR || t == T_VOID; }

static int stars(int type) {
    for (; token == '*'; next()) {
        if (type >= 8 * POINTER) fail(word_line, "too many *", 0, 0, "");
        type += POINTER;
    }
    return type;
}

static int base_type(void) {
    int type = token == T_CHAR ? CHAR : token == T_INT ? INT : VOID;
    next();
    return type;
}

/* ---------------------------------------------------------------- 名字 */

#define PARAMS_MAX 10

struct function {
    const char *name;
    int len, type, params;
    int types[PARAMS_MAX];
    int address;                          /* 在 text 裡的位置；-1 = 只宣告過，還沒有寫 */
    int holes;                            /* 還不知道它在哪裡的呼叫（見 later）*/
    const char *file;                     /* 第一次呼叫它是在哪裡；line 是 0 = 沒有人呼叫 */
    int line;
};
struct variable {
    const char *name;
    int len, type;
    int count;                            /* 陣列有幾個；0 = 不是陣列 */
    int where;                            /* 區域變數：ebp 加多少。全域變數：位址 */
};
static struct function functions[256];
static struct variable locals[256], globals[256];
static int nfunctions, nlocals, nglobals;
static int block_start;                   /* 這一對大括號裡的變數從第幾個開始 */
static int frame, frame_most;             /* 區域變數現在、最多用到幾個 byte */
static int deep;

static struct function *find_function(const char *name, int len) {
    for (int i = 0; i < nfunctions; i++) if (same(functions[i].name, functions[i].len, name, len)) return &functions[i];
    return 0;
}

/* 從後面找：裡面那一層的同名變數蓋過外面的 */
static struct variable *find(struct variable *list, int from, int n, const char *name, int len) {
    for (int i = n - 1; i >= from; i--) if (same(list[i].name, list[i].len, name, len)) return &list[i];
    return 0;
}

static struct variable *find_variable(const char *name, int len) {
    struct variable *v = find(locals, 0, nlocals, name, len);
    return v ? v : find(globals, 0, nglobals, name, len);
}

static void add_variable(struct variable *list, int *n, struct variable v) {
    if (v.type == VOID) fail(word_line, "a variable cannot be void: ", v.name, v.len, "");
    if (*n == 256) fail(word_line, "too many variables", 0, 0, "");
    list[(*n)++] = v;
}

static void add_local(const char *name, int len, int type, int count, int where) {
    if (find(locals, block_start, nlocals, name, len)) fail(word_line, "there is already a variable ", name, len, " here");
    add_variable(locals, &nlocals, (struct variable){ name, len, type, count, where });
}

/* ---------------------------------------------------------------- 吐機器碼 */

/* code("89 c1")：兩個字一個 byte。寫成十六進位，才能和 objdump 印出來的對著看 */
static void code(const char *hex) {
    for (; *hex; hex++) {
        if (*hex == ' ') continue;
        int hi = *hex <= '9' ? *hex - '0' : *hex - 'a' + 10;
        hex++;
        put(&text, hi << 4 | (*hex <= '9' ? *hex - '0' : *hex - 'a' + 10));
    }
}

static void code4(const char *hex, int v) {
    code(hex);
    put4(&text, v);
}

static void fill(int where, int v) {
    for (int i = 0; i < 4; i++) text.at[where + i] = (char)(v >> (8 * i));
}

/* 往前跳：留一個洞，回傳洞在哪裡 */
static int hole(const char *jump) {
    code4(jump, 0);
    return text.len - 4;
}

/* 目的地就是現在這裡：回去把洞填好。距離從洞的後面算起 */
static void patch(int where) {
    fill(where, text.len - (where + 4));
}

/* 好幾個洞要填同一個目的地（break、還沒寫的函式）：串成一串，每個洞裡先放著上一個洞在哪裡，-1 是最後一個。
 * 回傳新的這一個，記著它就找得到全部 */
static int later(const char *jump, int before) {
    code4(jump, before);
    return text.len - 4;
}

static void patch_all(int where) {
    while (where >= 0) {
        unsigned before = 0;
        for (int i = 3; i >= 0; i--) before = before << 8 | (unsigned char)text.at[where + i];
        patch(where);
        where = (int)before;
    }
}

/* 往回跳：已經知道目的地 */
static void jump_back(const char *jump, int to) {
    code4(jump, 0);
    fill(text.len - 4, to - text.len);
}

/* ---------------------------------------------------------------- 常數：編譯的時候就算好，不吐程式 */

/* 字串的內容放進 strings，回傳它的位址。連在一起的兩個字串是同一個 */
static int string(void) {
    int where = STRING_AT + strings.len;
    for (; token == T_STRING; next()) {
        for (const char *s = word + 1; s < word + word_len - 1; ) put(&strings, letter(&s));
    }
    put(&strings, 0);
    return where;
}

/* sizeof 後面是一個型別，或一個變數；括號可有可無 */
static int size(void) {
    int in = 0, n;
    next();
    if (token == '(') {
        in = 1;
        next();
    }
    if (in && is_type(token)) {
        n = size_of(stars(base_type()));
    } else {
        struct variable *v = token == T_NAME ? find_variable(word, word_len) : 0;
        if (!v) fail(word_line, "sizeof needs a type or a variable, found ", word, word_len, "");
        n = size_of(v->type) * (v->count ? v->count : 1);
        next();
    }
    if (in) expect(')', "')'");
    return n;
}

/* 兩邊都要的運算。level 越大越先算。code 執行的時候：左邊在 eax、右邊在 ecx */
static const struct { int token, level; const char *code; } binaries[] = {
    { T_OR, 1, 0 }, { T_AND, 2, 0 },
    { '|',  3, "09 c8" }, { '^', 4, "31 c8" }, { '&', 5, "21 c8" },
    { T_EQ, 6, "39 c8 0f 94 c0 0f b6 c0" }, { T_NE, 6, "39 c8 0f 95 c0 0f b6 c0" },        /* cmp %ecx, %eax；set? %al；movzbl */
    { '<',  7, "39 c8 0f 9c c0 0f b6 c0" }, { '>',  7, "39 c8 0f 9f c0 0f b6 c0" },
    { T_LE, 7, "39 c8 0f 9e c0 0f b6 c0" }, { T_GE, 7, "39 c8 0f 9d c0 0f b6 c0" },
    { T_LEFT, 8, "d3 e0" }, { T_RIGHT, 8, "d3 f8" },                                         /* shl、sar %cl, %eax */
    { '+',  9, "01 c8" }, { '-', 9, "29 c8" },
    { '*', 10, "0f af c1" }, { '/', 10, "99 f7 f9" }, { '%', 10, "99 f7 f9 89 d0" },         /* cltd：把 eax 的正負號延伸到 edx，再 idiv */
};
#define NBINARIES ((int)(sizeof binaries / sizeof binaries[0]))
#define TIGHTEST 11

static int find_binary(int t) {
    int i = 0;
    while (i < NBINARIES && binaries[i].token != t) i++;
    return i;
}

/* [ ] 裡面、全域變數的初始值、#define 後面 */
static int constant(int level) {
    unsigned a = 0, b;
    int line_ = word_line, i;
    if (++deep > DEEP_MAX) fail(word_line, "too many ( or { inside each other", 0, 0, "");
    if (token == T_NUMBER) {
        a = (unsigned)number;
        next();
    } else if (token == T_SIZEOF) {
        a = (unsigned)size();
    } else if (token == '(') {
        next();
        a = (unsigned)constant(1);
        expect(')', "')'");
    } else if (token == '-' || token == '~' || token == '!') {
        int op = token;
        next();
        b = (unsigned)constant(TIGHTEST);
        a = op == '-' ? -b : op == '~' ? ~b : !b;
    } else {
        if (token == T_END) fail(last_line, "expected a constant, found the end of the file", 0, 0, "");
        fail(word_line, "expected a constant, found ", word, word_len, "");
    }
    while ((i = find_binary(token)) < NBINARIES && binaries[i].level >= level) {
        next();
        b = (unsigned)constant(binaries[i].level + 1);
        int x = (int)a, y = (int)b, t = binaries[i].token;
        if ((t == '/' || t == '%') && (y == 0 || (y == -1 && a == 0x80000000u))) fail(line_, "a constant divided by zero", 0, 0, "");
        a = t == '+' ? a + b : t == '-' ? a - b : t == '*' ? a * b : t == '/' ? (unsigned)(x / y) : t == '%' ? (unsigned)(x % y) :
            t == '|' ? a | b : t == '^' ? a ^ b : t == '&' ? a & b : t == T_LEFT ? a << (b & 31) : t == T_RIGHT ? (unsigned)(x >> (b & 31)) :
            (unsigned)(t == T_EQ ? x == y : t == T_NE ? x != y : t == '<' ? x < y : t == '>' ? x > y : t == T_LE ? x <= y : t == T_GE ? x >= y :
                       t == T_AND ? x && y : x || y);
    }
    deep--;
    return (int)a;
}

/* ---------------------------------------------------------------- 式子：結果在 eax */

static int type;                          /* 它的型別 */
static int is_address;                    /* eax 裡的是「東西在哪裡」，還沒有去拿。等到知道它不在 = 的左邊才拿 */
static int is_zero;                       /* 就是數字 0：可以當成「哪裡都不指」的指標 */

/* 真的要用它的值了。char 拿出來就延伸成 int */
static void value(void) {
    if (is_address) code(type == CHAR ? "0f be 00" : "8b 00");       /* movsbl (%eax), %eax；mov (%eax), %eax */
    if (type == CHAR) type = INT;
    is_address = 0;
}

/* eax 放到 ecx 指的地方 */
static void store(int to) {
    code(to == CHAR ? "0f be c0 88 01" : "89 01");       /* movsbl %al, %eax；mov %al, (%ecx) */
    type = to == CHAR ? INT : to;
    is_zero = 0;
}

static void wrong_type(int from, const char *what, int want, int got) {
    static char more[40];
    const char *s = type_name(got);
    int n = 0;
    for (const char *a = ", found "; *a; a++) more[n++] = *a;
    while (*s) more[n++] = *s++;
    more[n] = 0;
    s = type_name(want);
    fail(from, what, s, strlen(s), more);
}

/* 型別是 type 的值，可以放進型別是 to 的地方嗎。指標和整數不能互換：八成是少了 * 或 &。真的要換就寫轉型 */
static void fits(int to, int from) {
    if (to < POINTER && to != VOID && type < POINTER && type != VOID) return;
    if (to >= POINTER && (type == to || is_zero || (type >= POINTER && (to == POINTER + VOID || type == POINTER + VOID)))) return;
    wrong_type(from, "expected ", to, type);
}

static void need_number(int from, const char *op, int len) {
    if (type != INT) fail(from, type == VOID ? "a void function gives no value for " : "this needs numbers, not pointers: ", op, len, "");
}

/* 要拿來判斷真假：數字與指標都可以 */
static void need_value(void) {
    if (type == VOID) fail(last_line, "a void function gives no value", 0, 0, "");
}

static void assign(void);

static void expression(void) {
    assign();
    value();
}

/* 指標加 1 是走幾個 byte；數字就是 1 */
static int step(int of) {
    return of >= POINTER ? size_of(of - POINTER) : 1;
}

static void scale(int n) {
    if (n == 4) code("c1 e0 02");                        /* shl $2, %eax */
}

/* 名字後面有 (：呼叫。參數一個一個算好就推進去 */
static void call(const char *name, int len, int from) {
    struct function *f = find_function(name, len);
    int n = 0, builtin = same(name, len, "syscall", 7), most = builtin ? 4 : f ? f->params : 0;
    if (!f && !builtin) fail(from, "there is no function ", name, len, " (it has to be written or declared above)");
    next();
    while (token != ')') {
        int here = word_line;
        expression();
        if (builtin) need_value();
        else if (n < most) fits(f->types[n], here);
        code(!builtin && n < most && f->types[n] == CHAR ? "0f be c0 50" : "50");          /* push %eax */
        n++;
        if (token != ',') break;
        next();
        if (token == ')') fail(word_line, "expected an expression, found ", word, word_len, "");
    }
    expect(')', "',' or ')'");
    if (n != most) fail(from, "wrong number of arguments for ", name, len, "");
    is_address = is_zero = 0;
    if (builtin) {
        code("5a 59 5b 58 cd 80");                       /* pop %edx、%ecx、%ebx、%eax；int $0x80 */
        type = INT;
        return;
    }
    if (!f->line) {
        f->line = from;
        f->file = file;
    }
    if (f->address >= 0) jump_back("e8", f->address);    /* call */
    else                 f->holes = later("e8", f->holes);
    if (n) code4("81 c4", 4 * n);                        /* add $4n, %esp：參數用完了 */
    type = f->type == CHAR ? INT : f->type;
}

/* ++ 與 --。改的是記憶體；after = 1：給的是改之前的值 */
static void bump(int after) {
    int t = type, n = token == T_PLUS ? 1 : -1;
    if (!is_address) fail(word_line, "only a variable can be changed by ", n > 0 ? "++" : "--", 2, "");
    n *= step(t);
    if (after) {
        code("89 c1");                                   /* mov %eax, %ecx */
        value();
    }
    code(t == CHAR ? after ? "80 01" : "80 00" : after ? "81 01" : "81 00");               /* addb、addl $n, (%ecx) 或 (%eax) */
    if (t == CHAR) put(&text, n);
    else           put4(&text, n);
    value();
    is_zero = 0;
}

/* 後面跟著的 [ ]、++、-- */
static void after(void) {
    for (;;) {
        if (token == '[') {
            int of, from = word_line;
            value();
            of = type;
            if (of < POINTER) fail(from, "only an array or a pointer can have a ", word, word_len, "");
            code("50");                                  /* push %eax */
            next();
            expression();
            need_number(from, "[", 1);
            scale(size_of(of - POINTER));
            code("59 01 c8");                            /* pop %ecx；add %ecx, %eax */
            expect(']', "']'");
            type = of - POINTER;
            is_address = 1;
            is_zero = 0;
        } else if (token == T_PLUS || token == T_MINUS) {
            bump(1);
            next();
        } else {
            return;
        }
    }
}

static void unary(void) {
    int op = token, from = word_line, len = word_len;
    const char *name = word;
    if (++deep > DEEP_MAX) fail(word_line, "too many ( or { inside each other", 0, 0, "");
    is_address = is_zero = 0;
    if (op == T_NUMBER) {
        code4("b8", number);                             /* mov $number, %eax */
        type = INT;
        is_zero = number == 0;
        next();
    } else if (op == T_SIZEOF) {
        code4("b8", size());
        type = INT;
    } else if (op == T_STRING) {
        code4("b8", string());
        type = POINTER + CHAR;
        after();
    } else if (op == T_NAME) {
        next();
        if (token == '(') {
            call(name, len, from);
        } else {
            struct variable *v = find_variable(name, len);
            if (!v) fail(from, "there is no variable ", name, len, "");
            if (v->where < 0x10000) code4("8d 85", v->where);                              /* lea where(%ebp), %eax */
            else                    code4("b8", v->where);                                 /* mov $where, %eax */
            type = v->count ? v->type + POINTER : v->type;                                /* 陣列的名字就是第一個的位址，不用再去拿 */
            is_address = !v->count;
        }
        after();
    } else if (op == '(') {
        next();
        if (is_type(token)) {                            /* 轉型 */
            int to = stars(base_type());
            expect(')', "')'");
            unary();
            value();
            if (to != VOID) need_value();
            if (to == CHAR) code("0f be c0");            /* movsbl %al, %eax */
            type = to == CHAR ? INT : to;
            is_zero = 0;
        } else {
            assign();
            expect(')', "')'");
            after();
        }
    } else if (op == '-' || op == '~') {
        next();
        unary();
        value();
        need_number(from, name, len);
        code(op == '-' ? "f7 d8" : "f7 d0");             /* neg、not %eax */
        is_zero = 0;
    } else if (op == '!') {
        next();
        unary();
        value();
        need_value();
        code("85 c0 0f 94 c0 0f b6 c0");                 /* test %eax, %eax；sete %al；movzbl %al, %eax */
        type = INT;
        is_zero = 0;
    } else if (op == '*') {
        next();
        unary();
        value();
        if (type < POINTER) fail(from, "only a pointer can have a * in front, this is ", type_name(type), strlen(type_name(type)), "");
        type -= POINTER;
        size_of(type);                                   /* void * 不知道要拿多少 */
        is_address = 1;
        is_zero = 0;
    } else if (op == '&') {
        next();
        unary();
        if (!is_address) fail(from, "this has no address: only a variable can have a & in front", 0, 0, "");
        type += POINTER;
        is_address = 0;
    } else if (op == T_PLUS || op == T_MINUS) {
        next();
        unary();
        int t = token;
        token = op;                                      /* bump 看 token 是 ++ 還是 -- */
        bump(0);
        token = t;
    } else {
        if (op == T_END) fail(last_line, "expected an expression, found the end of the file", 0, 0, "");
        fail(from, "expected an expression, found ", name, len, "");
    }
    deep--;
}

/* 左邊在堆疊上、型別是 left，右邊在 eax、型別是 type：算第 i 種運算 */
static void apply(int i, int left, int left_zero, int from) {
    int t = binaries[i].token, right = type, pointers = (left >= POINTER) + (right >= POINTER);
    if (left == VOID || right == VOID) fail(from, "a void function gives no value", 0, 0, "");
    if (pointers && (t == '+' || t == '-')) {
        if (pointers == 2) {                             /* 兩個指標相減：中間有幾個 */
            if (t == '+' || left != right) wrong_type(from, t == '+' ? "two pointers cannot be added: " : "cannot subtract: ", left, right);
            code("89 c1 58 29 c8");
            if (step(left) == 4) code("c1 f8 02");       /* sar $2, %eax */
            type = INT;
        } else if (left >= POINTER) {
            scale(step(left));
            code("89 c1 58");
            code(binaries[i].code);
            type = left;
        } else {
            if (t == '-') wrong_type(from, "cannot subtract: ", left, right);
            code("89 c1 58");
            scale(step(right));                          /* 左邊才是數字：拿回來之後再放大 */
            code("01 c8");
        }
    } else {
        if (pointers && binaries[i].level != 6 && binaries[i].level != 7) fail(from, "this needs numbers, not pointers", 0, 0, "");
        if (pointers == 1 && !left_zero && !is_zero) wrong_type(from, "cannot compare ", left, right);
        if (pointers == 2 && left != right && left != POINTER + VOID && right != POINTER + VOID) wrong_type(from, "cannot compare ", left, right);
        code("89 c1 58");                                /* mov %eax, %ecx；pop %eax */
        code(binaries[i].code);
        type = INT;
    }
    is_zero = 0;
}

/* 讀一個「裡面的運算都至少有 level 那麼優先」的式子。同一級的從左邊開始算：迴圈每轉一次，左邊就是到目前為止的結果 */
static void binary(int level) {
    static int waiting;
    if (++waiting > CHAIN_MAX) fail(word_line, "the expression is too deep", 0, 0, "");
    unary();
    for (;;) {
        int i = find_binary(token), from = word_line, left, left_zero;
        if (i == NBINARIES || binaries[i].level < level) break;
        value();
        next();
        if (!binaries[i].code) {                         /* && 與 ||：左邊就決定了的話，右邊不能算 */
            need_value();
            code("85 c0");                               /* test %eax, %eax */
            int skip = hole(binaries[i].token == T_AND ? "0f 84" : "0f 85");               /* je、jne */
            binary(binaries[i].level + 1);
            value();
            need_value();
            patch(skip);
            code("85 c0 0f 95 c0 0f b6 c0");             /* 不是 0 就是 1 */
            type = INT;
            is_zero = 0;
            continue;
        }
        left = type;
        left_zero = is_zero;
        code("50");                                      /* push %eax */
        binary(binaries[i].level + 1);
        value();
        apply(i, left, left_zero, from);
    }
    waiting--;
}

/* a = b = 1：右邊先算，所以這裡是自己叫自己，不是迴圈 */
static void assign(void) {
    int op, to, left = 0, from;
    binary(1);
    op = token;
    from = word_line;
    if (op != '=' && op < T_SET) return;
    if (!is_address) fail(word_line, "only a variable can be on the left of ", word, word_len, "");
    to = type;
    code("50");                                          /* push %eax：左邊在哪裡 */
    if (op != '=') {                                     /* a += b：左邊現在的值也推進去 */
        value();
        left = type;
        code("50");
    }
    next();
    if (++deep > DEEP_MAX) fail(word_line, "too many ( or { inside each other", 0, 0, "");
    expression();
    deep--;
    if (op != '=') apply(find_binary(op - T_SET), left, 0, from);
    fits(to, from);
    code("59");                                          /* pop %ecx */
    store(to);
}

/* ---------------------------------------------------------------- 句子 */

static int returns;                                      /* 正在寫的函式回傳什麼型別 */
static int breaks, continue_to;                          /* 最裡面的迴圈：break 的洞串成一串；continue 跳回哪裡，-1 = 不在迴圈裡 */

static void block(int names);
static void statement(void);

/* 條件不成立就跳走。回傳洞 */
static int unless(void) {
    expression();
    need_value();
    code("85 c0");                                       /* test %eax, %eax */
    return hole("0f 84");                                /* je */
}

static int condition(void) {
    int no;
    next();
    expect('(', "'('");
    no = unless();
    expect(')', "')'");
    return no;
}

/* 迴圈的身體，跑完跳回 again；out 是條件不成立的洞（-1 = 沒有條件）*/
static void loop(int again, int out) {
    int outer_breaks = breaks, outer_continue = continue_to;
    breaks = -1;
    continue_to = again;
    statement();
    jump_back("e9", again);                              /* jmp */
    if (out >= 0) patch(out);
    patch_all(breaks);
    breaks = outer_breaks;
    continue_to = outer_continue;
}

/* int a, *b, c[10];  每個變數在 ebp 的下面，位子都是 4 的倍數 */
static void variables(void) {
    int base = base_type();
    for (;;) {
        int t = stars(base), count = 0, bytes, len = word_len;
        const char *name = word;
        if (token != T_NAME) expect(T_NAME, "a name");
        next();
        if (token == '(') fail(word_line, "a function cannot be inside another one: ", name, len, "");
        if (token == '[') {
            next();
            count = constant(1);
            if (count < 1 || count > FRAME_MAX) fail(word_line, "a strange size for the array ", name, len, count > 0 ? ": too big for the stack, make it global" : "");
            expect(']', "']'");
            if (token == '=') fail(word_line, "only a global array can start with values: ", name, len, "");
        }
        add_local(name, len, t, count, 0);
        bytes = count ? (count * size_of(t) + 3) & ~3 : 4;
        frame += bytes;
        if (frame > FRAME_MAX) fail(word_line, "the variables do not fit on the stack (64 KB); make ", name, len, " global");
        if (frame > frame_most) frame_most = frame;
        locals[nlocals - 1].where = -frame;
        if (token == '=') {
            int from = word_line;
            next();
            expression();
            fits(t, from);
            code4("89 85", locals[nlocals - 1].where);   /* mov %eax, where(%ebp) */
        }
        if (token != ',') break;
        next();
    }
    expect(';', "',' or ';'");
}

static void for_loop(void) {
    int n = nlocals, was = frame, outer = block_start, out = -1, again, body, change;
    next();
    expect('(', "'('");
    block_start = nlocals;                               /* for (int i = 0; …)：i 只在迴圈裡 */
    if (is_type(token)) {
        variables();
    } else {
        if (token != ';') expression();
        expect(';', "';'");
    }
    again = text.len;
    if (token != ';') out = unless();
    expect(';', "';'");
    body = hole("e9");                                   /* 第三格寫在前面，可是要最後做：先跳過它 */
    change = text.len;
    if (token != ')') expression();
    expect(')', "')'");
    jump_back("e9", again);
    patch(body);
    loop(change, out);
    nlocals = n;
    frame = was;
    block_start = outer;
}

static void statement(void) {
    if (++deep > DEEP_MAX) fail(word_line, "too many ( or { inside each other", 0, 0, "");
    if (token == '{') {
        block(nlocals);
    } else if (token == T_IF) {
        int no = condition();
        statement();
        if (token == T_ELSE) {
            int done = hole("e9");                       /* jmp */
            patch(no);
            next();
            statement();
            patch(done);
        } else {
            patch(no);
        }
    } else if (token == T_WHILE) {
        int again = text.len;
        loop(again, condition());
    } else if (token == T_FOR) {
        for_loop();
    } else if (token == T_BREAK || token == T_CONTINUE) {
        if (continue_to < 0) fail(word_line, "only inside a loop: ", word, word_len, "");
        if (token == T_BREAK) breaks = later("e9", breaks);
        else                  jump_back("e9", continue_to);
        next();
        expect(';', "';'");
    } else if (token == T_RETURN) {
        int from = word_line;
        next();
        if (token != ';') {
            expression();
            if (returns == VOID) fail(from, "a void function cannot return a value", 0, 0, "");
            fits(returns, from);
            if (returns == CHAR) code("0f be c0");
        } else if (returns != VOID) {
            fail(from, "this function has to return a value", 0, 0, "");
        }
        expect(';', "';'");
        code("c9 c3");                                   /* leave；ret */
    } else if (token == ';') {
        next();
    } else {
        expression();
        expect(';', "';'");
    }
    deep--;
}

/* names：不能和第幾個以後的同名。函式最外面那一層是 0，連參數也算 */
static void block(int names) {
    int outer = block_start, n = nlocals, was = frame;
    expect('{', "'{'");
    block_start = names;
    while (token != '}') {
        if (token == T_END) expect('}', "'}'");
        if (is_type(token)) variables();
        else                statement();
    }
    next();
    nlocals = n;                                         /* 出了大括號，裡面的變數就沒有了，位子給後面的用 */
    frame = was;
    block_start = outer;
}

/* ---------------------------------------------------------------- 大括號外面的：函式、全域變數、#define */

static int start_call;                                   /* 開頭那一段裡，call main 的洞 */

/* 型別與名字讀過了，現在看到的是 ( */
static void function(int returned, const char *name, int len, int from) {
    struct function *f, n = { name, len, returned, 0, { 0 }, -1, -1, 0, 0 };
    next();
    nlocals = block_start = frame = frame_most = 0;
    for (int first = 1; token != ')'; first = 0) {
        int t;
        if (!is_type(token)) expect(T_INT, "a type or ')'");
        t = base_type();
        if (first && t == VOID && token == ')') break;   /* f(void)：沒有參數 */
        t = stars(t);
        if (token != T_NAME) expect(T_NAME, "a name");
        const char *param = word;
        int param_len = word_len;
        next();
        if (token == '[') {                              /* char *argv[]：就是 char **argv */
            next();
            if (token != ']') constant(1);
            expect(']', "']'");
            t += POINTER;
        }
        if (n.params == PARAMS_MAX) fail(word_line, "too many parameters for ", name, len, "");
        add_local(param, param_len, t, 0, 0);
        n.types[n.params++] = t;
        if (token != ',') break;
        next();
        if (!is_type(token)) expect(T_INT, "a type");
    }
    for (int i = 0; i < n.params; i++) locals[i].where = 8 + 4 * (n.params - 1 - i);      /* [ebp] 是舊的 ebp、[ebp+4] 是返回位址，最後一個參數在 [ebp+8] */
    expect(')', "',' or ')'");

    if (same(name, len, "syscall", 7)) {                 /* 內建的：可以宣告（gcc 要），不能自己寫 */
        if (n.params != 4 || token != ';') fail(from, "the compiler already has ", name, len, ", with four parameters");
        next();
        return;
    }
    if (find(globals, 0, nglobals, name, len)) fail(from, "there is already a variable ", name, len, "");
    if (!(f = find_function(name, len))) {
        if (nfunctions == (int)(sizeof functions / sizeof functions[0])) fail(from, "too many functions", 0, 0, "");
        f = &functions[nfunctions++];
        *f = n;
    }
    int alike = f->params == n.params && f->type == returned;
    for (int i = 0; i < n.params; i++) alike &= f->types[i] == n.types[i];
    if (!alike) fail(from, "it was declared in a different way: ", name, len, "");
    if (token == ';') {
        next();
        return;
    }
    if (f->address >= 0) fail(from, "there are two functions ", name, len, "");
    if (same(name, len, "main", 4)) {
        if (returned != INT || (n.params != 0 && !(n.params == 2 && n.types[0] == INT && n.types[1] == 2 * POINTER + CHAR))) {
            fail(from, "main has to be int main() or int main(int argc, char **argv)", 0, 0, "");
        }
        patch(start_call);
    }
    f->address = text.len;
    patch_all(f->holes);                                 /* 前面已經呼叫過它的：一個一個填 */
    returns = returned;
    breaks = continue_to = -1;
    code("55 89 e5");                                    /* push %ebp；mov %esp, %ebp */
    int room = hole("81 ec");                            /* sub $?, %esp：看完整個函式才知道要多少 */
    block(0);
    fill(room, frame_most);
    code("31 c0 c9 c3");                                 /* 走到最後都沒有 return：回 0 */
}

/* 一個初始值，放進 data */
static void initial(int t) {
    int from = word_line;
    if (t >= POINTER && token == T_STRING) {
        if (t != POINTER + CHAR) wrong_type(from, "expected ", t, POINTER + CHAR);
        put4(&data, string());
        return;
    }
    int v = constant(1);
    if (t >= POINTER && v != 0) fail(from, "a global pointer can only start with 0 or a string", 0, 0, "");
    if (t == CHAR) put(&data, v);
    else           put4(&data, v);
}

/* 型別與名字讀過了。有初始值的放進 data，沒有的只記要多大 */
static void global(int t, const char *name, int len, int from) {
    int count = 0, open_ = 0, where;
    if (find(globals, 0, nglobals, name, len) || find_function(name, len)) fail(from, "there are two things called ", name, len, "");
    if (t == VOID) fail(from, "a variable cannot be void: ", name, len, "");
    if (token == '[') {
        next();
        if (token == ']') open_ = 1;                     /* int a[] = { 1, 2, 3 };  有幾個看後面 */
        else              count = constant(1);
        if (!open_ && (count < 1 || count > PART_MAX)) fail(from, "a strange size for the array ", name, len, "");
        expect(']', "']'");
        if (open_ && token != '=') fail(from, "how big is the array ", name, len, "?");
    }
    if (token != '=') {
        where = ZERO_AT + zero;
        zero += ((count ? count : 1) * size_of(t) + 3) & ~3;
        if (zero > 2 * PART_MAX) fail(from, "too many big arrays; ", name, len, " does not fit");
    } else {
        int start = data.len, n = 0;
        where = DATA_AT + start;
        next();
        if (!count && !open_) {
            initial(t);
        } else if (token == T_STRING && t == CHAR) {     /* char a[] = "abc"：字在 data 裡，可以改 */
            for (; token == T_STRING; next()) {
                for (const char *s = word + 1; s < word + word_len - 1; n++) put(&data, letter(&s));
            }
            if (open_) {
                put(&data, 0);
                n++;
            }
        } else {
            expect('{', "'{'");
            while (token != '}') {
                initial(t);
                n++;
                if (token != ',') break;
                next();
            }
            expect('}', "',' or '}'");
        }
        if (open_) count = n;
        if (count && n > count) fail(from, "more values than the array has room for: ", name, len, "");
        if (open_ && n == 0) fail(from, "how big is the array ", name, len, "?");
        for (int i = n * size_of(t); count && i < count * size_of(t); i++) put(&data, 0);
        while (data.len % 4) put(&data, 0);
    }
    add_variable(globals, &nglobals, (struct variable){ name, len, t, count, where });
}

/* #define 名字 數字 */
static void define(void) {
    int on = word_line, len;
    const char *name;
    next();
    if (token != T_NAME || word_line != on || !same(word, word_len, "define", 6)) {
        fail(on, "only #define; instead of #include, give cc all the files", 0, 0, "");
    }
    next();
    name = word;
    len = word_len;
    if (token != T_NAME || word_line != on) fail(on, "#define needs a new name, found ", word, word_line == on ? word_len : 0, "");
    if (at < end && *at == '(') fail(on, "#define can only give a name to a number: ", name, len, "");
    next();
    if (token == T_END || word_line != on) fail(on, "#define needs a number after ", name, len, "");
    int v = constant(1);
    if (token != T_END && word_line == on) fail(on, "#define can only give a name to a number: ", name, len, "");
    if (nconstants == (int)(sizeof constants / sizeof constants[0])) fail(on, "too many #define", 0, 0, "");
    constants[nconstants++] = (struct constant){ name, len, v };
}

static void outside(void) {
    if (token == '#') {
        define();
        return;
    }
    if (!is_type(token)) expect(T_INT, "a function or a variable");
    int base = base_type();
    for (int first = 1; ; first = 0) {
        int t = stars(base), len = word_len, from = word_line;
        const char *name = word;
        expect(T_NAME, "a name");
        if (token == '(' && first) {
            function(t, name, len, from);
            return;
        }
        global(t, name, len, from);
        if (token != ',') break;
        next();
    }
    expect(';', "',' or ';'");
}

/* ---------------------------------------------------------------- 產物：ELF 標頭、四個 program header、程式、字串、全域變數 */

#define HEADERS (52 + 4 * 32)

static int offset;                                       /* 下一段在檔案的哪裡 */

static void segment(struct part *h, int vaddr, int bytes, int memory, int flags) {
    const int fields[8] = { 1, offset, vaddr, vaddr, bytes, memory, flags, 4 };   /* PT_LOAD、檔案裡哪裡、放到哪裡、檔案裡多長、記憶體裡多長、權限、對齊 */
    for (int i = 0; i < 8; i++) put4(h, fields[i]);
    offset += bytes;
}

static int save(const char *name) {
    static struct part h;
    const int magic[4] = { 0x464C457F, 0x00010101, 0, 0 };                        /* 0x7F E L F；32 位元、低位在前 */
    for (int i = 0; i < 4; i++) put4(&h, magic[i]);
    put4(&h, 2 | 3 << 16);                               /* 執行檔、i386 */
    put4(&h, 1);
    put4(&h, TEXT_AT + HEADERS);                         /* 從這裡開始跑 */
    put4(&h, 52);                                        /* program header 在檔案的哪裡 */
    put4(&h, 0);                                         /* 沒有 section */
    put4(&h, 0);
    put4(&h, 52 | 32 << 16);
    put4(&h, 4);
    put4(&h, 0);
    while (text.len % 4) put(&text, 0x90);               /* nop：讓下一段在檔案裡也對齊 4 */
    while (strings.len % 4) put(&strings, 0);
    segment(&h, TEXT_AT, HEADERS + text.len, HEADERS + text.len, 5);              /* 讀、執行 */
    segment(&h, STRING_AT, strings.len, strings.len, 4);                          /* 只能讀 */
    segment(&h, DATA_AT, data.len, data.len, 6);                                  /* 讀、寫 */
    segment(&h, ZERO_AT, 0, zero, 6);                                             /* 檔案裡一個 byte 都沒有 */

    const struct part *all[4] = { &h, &text, &strings, &data };
    int fd = creat(name), r = fd < 0 ? fd : 0;
    for (int i = 0; i < 4 && r == 0; i++) {
        for (int done = 0, n; done < all[i]->len && r == 0; done += n) {
            n = write(fd, all[i]->at + done, all[i]->len - done < 4096 ? all[i]->len - done : 4096);
            if (n <= 0) r = n < 0 ? n : -ENOSPC;
        }
    }
    if (fd >= 0) close(fd);
    if (fd >= 0 && r != 0) unlink(name);                 /* 寫了一半的不能留著：看起來像編好了 */
    return r;
}

static int load(int fd) {
    int bytes = lseek(fd, 0, SEEK_END), got = 0, n = 0;
    char *s = bytes < 0 ? 0 : malloc((unsigned)bytes + 1);
    if (!s) return bytes < 0 ? bytes : -ENOMEM;
    lseek(fd, 0, SEEK_SET);
    while (got < bytes && (n = read(fd, s + got, bytes - got)) > 0) got += n;
    at = s;
    end = s + got;
    line = word_line = 1;
    return got == bytes ? 0 : -EIO;
}

static void fail_save(const char *name, int r) {
    file = name;
    fail(0, r == -ENOSPC ? "the disk is full" : r == -EBUSY ? "it is running or open, or it is one of the source files" : "cannot write it", 0, 0, "");
}

static void fail_load(int r) {
    fail(0, r == -ENOENT ? "no such file" : r == -ENOMEM ? "not enough memory" : r == -EMFILE ? "too many files" : "cannot read it", 0, 0, "");
}

int main(int argc, char **argv) {
    int r, fds[32];
    if (argc < 3) {
        eputs("usage: cc <file.c> ... <program.elf>\n");
        return 1;
    }
    const char *result = argv[argc - 1];
    int n = strlen(result);
    if (n > 2 && result[n - 2] == '.' && (result[n - 1] | 32) == 'c') {           /* 忘了寫產物的名字：不能把原始碼蓋掉 */
        file = result;
        fail(0, "the last name is the program to write, and this looks like a source file", 0, 0, "");
    }
    /* 原始檔全部打開，到最後都不關：開著的檔案不能刪也不能清空，所以「產物就是原始檔」不管名字怎麼寫，kernel 都會擋下來 */
    for (int i = 1; i < argc - 1; i++) {
        file = argv[i];
        if (i == 32) fail_load(-EMFILE);
        if ((fds[i] = open(file)) < 0) fail_load(fds[i]);
    }
    /* 上一次的產物先拿掉：這次編不出來的話，不能讓人跑到舊的 */
    if ((r = unlink(result)) < 0 && r != -ENOENT) fail_save(result, r);

    /* 程式從這裡開始跑：堆疊上是 argc、argv[0]、argv[1]…（kernel/elf.c 的 push_args） */
    code("58 89 e2 50 52");                              /* pop %eax；mov %esp, %edx；push %eax；push %edx */
    start_call = hole("e8");                             /* call main */
    code4("89 c3 b8", SYS_EXIT);                         /* mov %eax, %ebx；mov $SYS_EXIT, %eax */
    code("cd 80");                                       /* int $0x80 */

    for (int i = 1; i < argc - 1; i++) {                 /* 一個接一個，名字都看得到；行號各算各的 */
        file = argv[i];
        if ((r = load(fds[i])) != 0) fail_load(r);
        for (next(); token != T_END; ) outside();
    }
    struct function *main_function = find_function("main", 4);
    if (!main_function || main_function->address < 0) fail(0, "there is no function 'main'", 0, 0, "");
    for (int i = 0; i < nfunctions; i++) {
        if (functions[i].address < 0 && functions[i].line) {
            file = functions[i].file;
            fail(functions[i].line, "it is declared, but nobody wrote it: ", functions[i].name, functions[i].len, "");
        }
    }
    if ((r = save(result)) != 0) fail_save(result, r);
    return 0;
}
