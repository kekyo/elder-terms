#!/bin/bash
# Record the status row of a real, quiet PTY during one round-trip.
set -euo pipefail
temp=$(mktemp -d)
export XDG_CONFIG_HOME="$temp/config"
app=
capture=
cleanup() {
  if [[ -n $capture ]]; then kill -INT "$capture" 2>/dev/null || :; wait "$capture" || :; fi
  if [[ -n $app ]]; then kill "$app" 2>/dev/null || :; fi
  cat "$temp/log" >&2
  rm -rf -- "$temp"
}
trap cleanup EXIT
export SHELL="$temp/shell" GTK_THEME=Adwaita GDK_BACKEND=x11 GDK_SCALE=1 GDK_DPI_SCALE=1
cat > "$SHELL" <<'PEER'
#!/bin/bash
stty raw -echo
printf '\033]2;lights-ready\007'
read -r -n1 key
printf '\033]2;lights-replied\007'
read -r -n1 key
PEER
chmod +x "$SHELL"
"$1" > "$temp/log" 2>&1 &
app=$!
window=$(timeout 8 xdotool search --onlyvisible --sync --name '^lights-ready$' | head -1)
xdotool windowfocus --sync "$window"
eval "$(xdotool getwindowgeometry --shell "$window")"
video=${ELDER_WX_INDICATOR_VIDEO:-$temp/lamps.mkv}
ffmpeg -loglevel error -f x11grab -framerate 40 -video_size 180x54 -draw_mouse 0 \
  -i "$DISPLAY+$((X+WIDTH-180)),$((Y+HEIGHT-54))" -c:v ffv1 -progress "$temp/record" -y "$video" &
capture=$!
until grep -q '^frame=' "$temp/record" 2>/dev/null; do kill -0 "$capture"; sleep .03; done
xdotool key s
timeout 5 xdotool search --onlyvisible --sync --name '^lights-replied$' >/dev/null
until grep -Eq '^frame=[4-9][0-9]|^frame=[0-9]{3}' "$temp/record"; do kill -0 "$capture"; sleep .03; done
kill -INT "$capture"
wait "$capture" || [[ $? == 255 ]]
capture=
xdotool key q
wait "$app"
app=
node "$(dirname "$0")/wx-terminal-indicators.mts" "$video"
