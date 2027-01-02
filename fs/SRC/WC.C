/* lines, words and bytes of a file: cc lib.c src/wc.c mywc.elf */
char buf[512];

int count(int fd) {
    int lines = 0, words = 0, bytes = 0, in_word = 0, n;
    while ((n = read(fd, buf, sizeof buf)) > 0) {
        bytes += n;
        for (int i = 0; i < n; i++) {
            char c = buf[i];
            int space = c == ' ' || (c >= '\t' && c <= '\r');
            lines += c == '\n';
            words += !space && !in_word;
            in_word = !space;
        }
    }
    putd(lines);
    putc(' ');
    putd(words);
    putc(' ');
    putd(bytes);
    return n;
}

int main(int argc, char **argv) {
    if (argc != 2) {
        puts("usage: mywc <file>\n");
        return 1;
    }
    int fd = open(argv[1]);
    if (fd < 0) {
        puts("mywc: no such file\n");
        return 1;
    }
    int n = count(fd);
    putc(' ');
    puts(argv[1]);
    putc('\n');
    return n < 0;
}
