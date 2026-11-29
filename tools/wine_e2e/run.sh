# run.sh : starts Cue (home) with --log, in the clean environment
. /home/claude/e2e/env.sh
cd $CUE && env -i HOME=/root PATH=/usr/bin:/bin LANG=C.UTF-8 WINEDEBUG=-all DISPLAY=:99 XDG_RUNTIME_DIR=/run/user/0 $W Cue.exe --log "$@" >/dev/null 2>&1 &
