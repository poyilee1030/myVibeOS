/* guess a number from 1 to 100: cc lib.c src/guess.c guess.elf */
int main() {
    char line[16];
    int tries = 0, n = 0;
    seed = getpid();
    int secret = random(100) + 1;
    puts("I am thinking of a number from 1 to 100.\n");
    while (n != secret) {
        puts("your guess? ");
        if (getline(line, sizeof line) == 0) return 0;
        n = atoi(line);
        tries++;
        if (n < secret) puts("higher\n");
        if (n > secret) puts("lower\n");
    }
    puts("yes, in ");
    putd(tries);
    puts(" tries\n");
    return 0;
}
