# setup: make
# timeout: 200
# ---
sed -i 's/room() > owed + 1/room() > 1/' kernel/input.c
git diff --stat kernel/ | tail -1
make > /dev/null 2>&1
echo 'init: started' > build/x.expect
scripts/qemu-check.sh -t 60 -n none -k tests/until-init.keys -l build/x.log build/x.expect > /dev/null
tr -d '\r' < build/x.log | grep '^\[test\] input: 1000' | tr ';' '\n'
git checkout -q kernel/
