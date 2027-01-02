int calls(int value, int print) {
    if (print) {
        putn(value);
        space();
    }
    return value;
}

int sub3(int a, int b, int c) {
    return a - b - c;
}

int nothing() {
}

int main(void) {
    int a = 1, b, c;
    b = c = 7;
    {
        int a = 2;
        {
            int a = 3, d = 4;
            putn(a + d);
            space();
        }
        int e = 5;
        putn(a + e);
        space();
        a = 9;
    }
    putn(a);
    putn(b);
    putn(c);
    newline();
    if (calls(0, 1) && calls(1, 1)) putn(111);
    if (calls(1, 1) && calls(2, 1)) putn(222);
    if (calls(0, 1) || calls(3, 1)) putn(333);
    if (calls(4, 1) || calls(5, 1)) putn(444);
    newline();
    putn(calls(5, 0) && calls(6, 0));
    putn(0 || 0);
    putn(0 || 9);
    putn(!5);
    putn(!0);
    putn(!!7);
    newline();
    putn(sub3(10, 3, 2));
    space();
    putn(20 - 5 - 3);
    space();
    putn(100 / 5 / 2);
    space();
    putn(2 + 3 * 4 - 10 / 3 % 2);
    space();
    putn((2 + 3) * (4 - 10) / 3);
    newline();
    putn(-7 / 2);
    space();
    putn(-7 % 2);
    space();
    putn(7 / -2);
    space();
    putn(7 % -2);
    space();
    putn(- - 3);
    space();
    putn(-2147483647 - 1);
    newline();
    if (a == 1) if (b == 8) putn(1); else putn(2);
    while (a < 5) a = a + 1;
    putn(a);
    if (a < 5) ; else if (a == 5) putn(55); else putn(66);
    newline();
    syscall(1, 1, "tab\there, a quote \", a backslash \\, " "two in one\n", 47);
    return 300;
}
