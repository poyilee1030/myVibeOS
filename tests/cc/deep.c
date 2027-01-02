int ack(int m, int n) {
    if (m == 0) return n + 1;
    if (n == 0) return ack(m - 1, 1);
    return ack(m - 1, ack(m, n - 1));
}

int hanoi(int n, int from, int to, int spare) {
    int moves = 0;
    if (n == 0) return 0;
    moves = hanoi(n - 1, from, spare, to);
    if (n == 1 && from + to + spare == 6) moves = moves + 1; else moves = moves + 1;
    return moves + hanoi(n - 1, spare, to, from);
}

int gcd(int a, int b) {
    while (b) {
        int t = a % b;
        a = b;
        b = t;
    }
    return a;
}

int collatz(int n) {
    int steps = 0;
    while (n != 1) {
        if (n % 2) n = 3 * n + 1;
        else n = n / 2;
        steps = steps + 1;
    }
    return steps;
}

int main() {
    putn(ack(2, 9));
    space();
    putn(hanoi(10, 1, 2, 3));
    space();
    putn(gcd(1071, 462));
    space();
    putn(collatz(27));
    newline();
    return gcd(48, 18);
}
