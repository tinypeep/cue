# sync.sh <label> [film] : a film with its subtitle beside it, `a` (the sync asked for); how long the
# helper takes (cue.log) and its CPU (the --sub-sync process, sampled each 0.2 s until it ends)
. /home/claude/e2e/env.sh
lbl=$1; film=${2:-Filme A}
L=$(wc -l < "$APPD/cue.log" 2>/dev/null || echo 0)
bash /home/claude/e2e/open.sh "$film"; sleep 10
bash /home/claude/e2e/press.sh a
peak=0; last=0; t0=$(date +%s.%N); seen=0
for i in $(seq 1 600); do
  p=$(pgrep -f -- '--sub-sync' | head -1)
  if [ -n "$p" ]; then seen=1; v=$(awk '{print $14+$15}' /proc/$p/stat 2>/dev/null); [ -n "$v" ] && last=$v; r=$(awk '/VmRSS/{print int($2/1024)}' /proc/$p/status 2>/dev/null); [ "${r:-0}" -gt "$peak" ] && peak=$r
  elif [ $seen = 1 ]; then break; fi
  sleep 0.2
done
t1=$(date +%s.%N)
sleep 2; bash /home/claude/e2e/press.sh alt+F4; xdotool keyup Alt_L; sleep 5
echo "$lbl helper_cpu_ticks=$last helper_peak_rss=${peak}MB wall=$(echo "$t1 - $t0" | bc)s"
tail -n +$L "$APPD/cue.log" | grep -a "sub sync" | cut -c22- | head -8
