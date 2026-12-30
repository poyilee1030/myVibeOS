# setup: make
# timeout: 90
# ---
python3 - <<'PY'
import struct, sys
sys.path.insert(0, 'scripts')
import fsck
img = bytearray(open('build/os.img', 'rb').read())
log, _ = fsck.log_area(img)
body = b'THIS LINE CAME FROM THE JOURNAL\n'.ljust(512, b'.')
rest = struct.pack('<16I', 1, 25, *[0] * 14).ljust(504, b'\0')          # 一個磁區，要寫到磁區 25：NOTES.TXT 的開頭
img[log * 512:(log + 2) * 512] = struct.pack('<2I', fsck.MAGIC, fsck.fnv(rest + body)) + rest + body
open('build/os.img', 'wb').write(img)
PY
key() { for k in "$@"; do echo "sendkey $k"; done; printf 'sendkey ret\nwaitfor vibeOS> \n'; }
{ printf 'waitfor vibeOS> \n'; key c a t spc n o t e s dot t x t; echo quit; } > build/x.keys
scripts/qemu-check.sh -n none -t 60 -k build/x.keys -l build/x.log tests/slow-disk.expect > /dev/null
tr -d '\r' < build/x.log | grep -a -m1 "^journal:"
tr -d '\r' < build/x.log | grep -a -A1 "^vibeOS> cat" | cut -c1-60
scripts/qemu-check.sh -r -n none -t 60 -k build/x.keys -l build/x.log tests/slow-disk.expect > /dev/null     # 同一顆硬碟再開一次
tr -d '\r' < build/x.log | grep -a -m1 "^journal:"
