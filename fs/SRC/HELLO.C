/* cc lib.c src/hello.c hello.elf */
int main(int argc, char **argv) {
    puts("hello from a program that was compiled here\n");
    for (int i = 1; i < argc; i++) {
        puts(argv[i]);
        putc('\n');
    }
    return 0;
}
