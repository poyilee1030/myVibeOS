# setup: make
# timeout: 60
# ---
python3 - <<'PY'
p = 'user/args.c'
s = open(p).read()
old = "    return argv[argc] == 0 ? argc : -1;"
assert old in s
s = s.replace(old, """    static const char hex[] = "0123456789abcdef";      /* 實驗：從 argc 那一格往上，把堆疊一格一格印出來 */
    for (unsigned *w = (unsigned *)argv - 1; w < (unsigned *)argv + argc + 1; w++) {
        for (int k = 0; k < 2; k++) {
            unsigned v = k ? *w : (unsigned)w;
            for (int i = 28; i >= 0; i -= 4) write(1, &hex[(v >> i) & 15], 1);
            puts(k ? "\\n" : ": ");
        }
    }
""" + old)
open(p, 'w').write(s)
PY
make > /dev/null 2>&1
printf 'sleep 8\nsendkey a\nsendkey r\nsendkey g\nsendkey s\nsendkey spc\nsendkey o\nsendkey n\nsendkey e\nsendkey ret\n' > build/x.keys
echo 'args: argc = 2: [args] [one]' > build/x.expect
scripts/qemu-check.sh -t 14 -k build/x.keys -l build/x.log build/x.expect
tr -d '\r' < build/x.log | sed -n '/^vibeOS> args one/,$p' | head -n 6
git checkout user/args.c
