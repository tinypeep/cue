# shot.sh out.png [scale] : the Xvfb screen
ffmpeg -v error -y -f x11grab -video_size 3840x2160 -i :99 -frames:v 1 -vf scale=${2:-960}:-1 "$1"
