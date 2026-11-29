# home_shot.sh "Z:\path\film.mp4" [seconds] : opens a film for a few seconds, closes Cue, opens the
# home for 12 s, closes it, and prints the home's picture lines of the cue.log (1.4.2, section 42:
# "home picture ready", "home picture dark at 0s, trying 8s"). Then: ls "$APPD/thumbs".
. /home/claude/e2e/env.sh
close() { for w in $(xdotool search --name "Cue" 2>/dev/null); do xdotool key --window $w alt+F4 2>/dev/null; done; sleep 4; xdotool keyup Alt_L; }
bash /home/claude/e2e/go.sh "$1"; sleep ${2:-8}; close
bash /home/claude/e2e/go.sh; sleep 12; close
n=$(grep -n 'start 1.4.2' "$APPD/cue.log" | tail -1 | cut -d: -f1); sed -n "$n,\$p" "$APPD/cue.log" | grep -i "picture\|thumb\|helper"
