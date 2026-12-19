# setup: make
# timeout: 60
# start: 需要 tmux；它只是代替你的手在終端機裡打字
# ---
tmux kill-session -t vibeos 2>/dev/null
tmux new-session -d -s vibeos -x 90 -y 30 'make run-curses'
sleep 4
tmux send-keys -t vibeos 'Hi there' Enter
sleep 1
tmux capture-pane -t vibeos -p | grep -a -A1 '^ *> '
tmux send-keys -t vibeos Escape 2
sleep 0.5
tmux send-keys -t vibeos quit Enter
