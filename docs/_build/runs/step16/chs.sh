# timeout: 90
# ---
sed -i 's/^#define KERNEL_SECTORS   128 /#define KERNEL_SECTORS   62  /' kernel/layout.h
grep -q 'KERNEL_SECTORS   62' kernel/layout.h || { echo 'sed 沒有改到 layout.h'; exit 1; }
make 2>&1 | grep -A1 '^ERROR'
git checkout kernel/layout.h
