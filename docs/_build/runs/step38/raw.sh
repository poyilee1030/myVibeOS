# setup: make
# timeout: 30
# ---
python3 scripts/mkfat.py fs /tmp/x.img 512 | grep DOCS
od -A d -t x1z -j $(((9 + 37 - 2) * 512)) -N 128 /tmp/x.img                        # cluster 37：/DOCS 的前 4 項
od -A d -t x1z -j $(((9 + 51 - 2) * 512)) -N 64 /tmp/x.img                         # cluster 51：/DOCS/DEEP 的前 2 項
