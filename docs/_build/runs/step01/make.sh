# ---
make
ls -l build/ | awk 'NR>1 {print $5, $9}'
