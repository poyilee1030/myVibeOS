/* three children, each counts a little: cc lib.c src/fork.c myfork.elf */
int shared = 5;

int main() {
    int pids[3], code, sum = 0;
    for (int i = 0; i < 3; i++) {
        pids[i] = fork();
        if (pids[i] == 0) {
            for (int k = 0; k < 1000 * (i + 1); k++) shared++;
            exit(shared / 100);
        }
        if (pids[i] < 0) {
            puts("cannot fork\n");
            return 1;
        }
    }
    for (int i = 0; i < 3; i++) {
        wait(pids[i], &code);
        puts("child ");
        putd(i);
        puts(" says ");
        putd(code);
        putc('\n');
        sum += code;
    }
    puts("my own is still ");
    putd(shared);
    putc('\n');
    return sum;
}
