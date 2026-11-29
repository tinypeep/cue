. /home/claude/e2e/env.sh
wid=$(xdotool search --onlyvisible --name "Cue" | tail -1)
xdotool windowactivate --sync $wid 2>/dev/null; xdotool windowfocus $wid; sleep 0.5; xdotool key $1
