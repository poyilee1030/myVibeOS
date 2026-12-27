# 給其他腳本 source：找出 setup.sh 建的 Python（Linux 在 venv/bin，Windows 在 venv/Scripts）。要先 cd 到 engine/
PY=../venv/bin/python; [ -x $PY ] || PY=../venv/Scripts/python.exe
[ -x $PY ] || { echo "找不到 venv：先在工作目錄跑 bash engine/setup.sh" >&2; exit 1; }
export PYTHONUTF8=1
