# cycles.sh <label> [n] [film] : Cue at home; then n times: open the film, 15 s, back home; RSS of the main process each time
. /home/claude/e2e/env.sh
lbl=$1; n=${2:-4}; film=${3:-Filme Longo}
mainpid() { best=; bm=0; for p in $(pgrep -f 'Cue.exe'); do c=$(tr '\0' ' ' < /proc/$p/cmdline 2>/dev/null); case "$c" in *--thumb-host*|*--sub-sync*|*--sound-print*) continue;; esac; m=$(awk '/VmRSS/{print $2}' /proc/$p/status 2>/dev/null); [ "${m:-0}" -gt "$bm" ] && { bm=$m; best=$p; }; done; echo $best; }
rss() { p=$(mainpid); awk '/VmRSS/{print int($2/1024)}' /proc/$p/status; }
bash /home/claude/e2e/run.sh; sleep 12
out="$lbl home=$(rss)"
for i in $(seq 1 $n); do
  bash /home/claude/e2e/open.sh "$film"; sleep 15
  bash /home/claude/e2e/press.sh Escape; sleep 0.5; bash /home/claude/e2e/press.sh Escape; sleep 8
  out="$out c$i=$(rss)"
done
bash /home/claude/e2e/press.sh alt+F4; xdotool keyup Alt_L; sleep 5
echo "$out (MB)"
