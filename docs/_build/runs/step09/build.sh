# setup: make
# timeout: 120
# ---
sed -i 's/ --param=min-pagesize=0//' Makefile
make -B build/pmm.o 2>&1 | grep -m2 "warning"
git checkout Makefile
sed -i 's/^STAGE2_SECTORS = 32$/STAGE2_SECTORS = 16/' Makefile
make -B 2>&1 | grep -A1 "^ERROR"
git checkout Makefile
