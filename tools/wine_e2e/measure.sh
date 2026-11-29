# measure.sh <label> [film] : Cue at home (4K 175%), then a film paused and playing; CPU over 30 s and memory
. /home/claude/e2e/env.sh
lbl=$1; film=${2:-Filme A}
mainpid() { best=; bm=0; for p in $(pgrep -f 'Cue.exe'); do c=$(tr '\0' ' ' < /proc/$p/cmdline 2>/dev/null); case "$c" in *--thumb-host*|*--sub-sync*|*--sound-print*) continue;; esac; m=$(awk '/VmRSS/{print $2}' /proc/$p/status 2>/dev/null); [ "${m:-0}" -gt "$bm" ] && { bm=$m; best=$p; }; done; echo $best; }
allcpu() { t=0; for p in $(pgrep -f 'Cue.exe'); do s=$(awk '{print $14+$15}' /proc/$p/stat 2>/dev/null); t=$((t+${s:-0})); done; echo $t; }
win() { t=$(allcpu); sleep $1; echo $(( $(allcpu) - t )); }
rss() { p=$(mainpid); awk '/VmRSS/{print $2}' /proc/$p/status; }
L=$(wc -l < "$APPD/cue.log" 2>/dev/null || echo 0)
(cd $CUE && $W Cue.exe --log >/dev/null 2>&1 &)
sleep 12
wid=$(xdotool search --onlyvisible --name "Cue" | tail -1); xdotool windowactivate --sync $wid; xdotool mousemove 10 10
sleep 3
home=$(win 30); homerss=$(rss)
bash /home/claude/e2e/open.sh "$film"; sleep 6
wid=$(xdotool search --onlyvisible --name "Cue" | tail -1); xdotool windowactivate --sync $wid; xdotool mousemove 10 10; sleep 4
play=$(win 20); playrss=$(rss)
xdotool key space; sleep 4
paused=$(win 20); pausedrss=$(rss)
xdotool key Escape; sleep 0.5; xdotool key Escape; sleep 4
home2=$(win 20); home2rss=$(rss)
xdotool key alt+F4; xdotool keyup Alt_L; sleep 5
echo "$lbl home_idle_ticks30=$home rss=$homerss play_ticks20=$play rss=$playrss paused_ticks20=$paused rss=$pausedrss home_after_film_ticks20=$home2 rss=$home2rss"
tail -n +$L "$APPD/cue.log" | grep -v "preview worker" | cut -c22- | grep -m8 -i "start 1\|first paint\|window\b\|home shown\|engine ready\|dll" 
