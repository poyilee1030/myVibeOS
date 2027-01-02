/* lib.c - what most programs need, in the language that cc knows.
   Put it first:  cc lib.c hi.c hi.elf
   syscall() is the only thing that the compiler itself provides. */

int syscall(int n, int a, int b, int c);

#define O_CREATE 1
#define O_TRUNC 2
#define O_APPEND 4

/* ---- files and processes: one system call each; a negative number is an error */

void exit(int code) { syscall(0, code, 0, 0); }
int write(int fd, char *buf, int n) { return syscall(1, fd, (int)buf, n); }
int getpid() { return syscall(2, 0, 0, 0); }
int open(char *name) { return syscall(4, (int)name, 0, 0); }
int creat(char *name) { return syscall(4, (int)name, O_CREATE | O_TRUNC, 0); }
int append(char *name) { return syscall(4, (int)name, O_CREATE | O_APPEND, 0); }
int read(int fd, char *buf, int n) { return syscall(5, fd, (int)buf, n); }
int close(int fd) { return syscall(6, fd, 0, 0); }
int wait(int pid, int *code) { return syscall(8, pid, (int)code, 0); }
int unlink(char *name) { return syscall(13, (int)name, 0, 0); }
int sleep(int ms) { return syscall(15, ms, 0, 0); }
int fork() { return syscall(16, 0, 0, 0); }
int sbrk(int n) { return syscall(14, n, 0, 0); }

/* ---- strings */

int strlen(char *s) {
    int n = 0;
    while (s[n]) n++;
    return n;
}

int strcmp(char *a, char *b) {
    while (*a && *a == *b) {
        a++;
        b++;
    }
    return (*a & 255) - (*b & 255);
}

int atoi(char *s) {
    int n = 0, minus = *s == '-';
    if (minus) s++;
    while (*s >= '0' && *s <= '9') n = n * 10 + *s++ - '0';
    if (minus) return -n;
    return n;
}

/* ---- printing */

void puts(char *s) { write(1, s, strlen(s)); }
void putc(char c) { write(1, &c, 1); }

void putd(int n) {
    char digits[12];
    int i = 12, minus = n < 0;
    while (i == 12 || n != 0) {
        int d = n % 10;
        if (d < 0) d = -d;
        i--;
        digits[i] = '0' + d;
        n /= 10;
    }
    if (minus) digits[--i] = '-';
    write(1, digits + i, 12 - i);
}

/* ---- the keyboard: one key, or -1 when there is no more; the arrows come as 27 '[' 'A' and so on */

int getc() {
    char c;
    if (read(0, &c, 1) != 1) return -1;
    return c & 255;
}

/* one line without the newline; shows what is typed. returns its length */
int getline(char *line, int size) {
    int n = 0, c;
    while ((c = getc()) >= 0 && c != '\n') {
        if (c == '\b') {
            if (n > 0) {
                n--;
                puts("\b \b");
            }
        } else if (c >= ' ' && n < size - 1) {
            line[n++] = c;
            putc(c);
        }
    }
    putc('\n');
    line[n] = 0;
    return n;
}

/* ---- memory that is never given back, and numbers that look random */

void *alloc(int n) {
    int at = sbrk((n + 3) / 4 * 4);
    if (at < 0) return 0;
    return (void *)at;
}

int seed;

int random(int below) {
    seed = seed * 1103515245 + 12345;
    return (seed >> 16 & 0x7FFF) % below;
}
