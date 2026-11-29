# go.sh "file" : opens a file with Cue --log (clean env)
. /home/claude/e2e/env.sh
cd $CUE && env -i HOME=/root PATH=/usr/bin:/bin LANG=C.UTF-8 WINEDEBUG=-all DISPLAY=:99 XDG_RUNTIME_DIR=/run/user/0 PULSE_SERVER=unix:/run/user/0/pulse/native $W Cue.exe --log "$@" >/dev/null 2>&1 &
