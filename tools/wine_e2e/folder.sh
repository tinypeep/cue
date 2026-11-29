# folder.sh <label> : Cue opened with a 2000-file folder on the home: when the window paints, when
# the folder is read (cue.log), the CPU of the first 20 s and of the next 30 s at rest, memory
. /home/claude/e2e/env.sh
lbl=$1
mainpid() { best=; bm=0; for p in $(pgrep -f 'Cue.exe'); do c=$(tr '\0' ' ' < /proc/$p/cmdline 2>/dev/null); case "$c" in *--thumb-host*|*--sub-sync*|*--sound-print*) continue;; esac; m=$(awk '/VmRSS/{print $2}' /proc/$p/status 2>/dev/null); [ "${m:-0}" -gt "$bm" ] && { bm=$m; best=$p; }; done; echo $best; }
allcpu() { t=0; for p in $(pgrep -f 'Cue.exe'); do s=$(awk '{print $14+$15}' /proc/$p/stat 2>/dev/null); t=$((t+${s:-0})); done; echo $t; }
bash /home/claude/e2e/run.sh
sleep 20; c1=$(allcpu)
sleep 30; c2=$(allcpu)
r=$(awk '/VmRSS/{print int($2/1024)}' /proc/$(mainpid)/status)
bash /home/claude/e2e/shot.sh /tmp/folder-$lbl.png
bash /home/claude/e2e/press.sh alt+F4; xdotool keyup Alt_L; sleep 5
echo "$lbl first20s_ticks=$c1 rest30s_ticks=$((c2-c1)) rss=${r}MB"
grep -a "first paint\|home folder read\|home picture\|thumb" "$APPD/cue.log" | cut -c22- | head -12
