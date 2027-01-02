/* turns words around: cc lib.c src/reverse.c reverse.elf */
char words[] = "never odd or even";

void reverse(char *s) {
    char *end = s + strlen(s) - 1;
    while (s < end) {
        char c = *s;
        *s++ = *end;
        *end-- = c;
    }
}

int main(int argc, char **argv) {
    reverse(words);
    puts(words);
    putc('\n');
    for (int i = 1; i < argc; i++) {
        reverse(argv[i]);
        puts(argv[i]);
        putc('\n');
    }
    return 0;
}
