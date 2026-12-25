#!/bin/bash
# Check the PTY's actual grid and the visible bell before/after a compact view.
set -euo pipefail
temp=$(mktemp -d)
pid=
capture=
cleanup() {
  if [[ -n $capture ]]; then kill -INT "$capture" 2>/dev/null || :; wait "$capture" || :; fi
  if [[ -n $pid ]]; then cat "$temp/grid" "$temp/log" 2>/dev/null || :; kill "$pid" 2>/dev/null || :; fi
  rm -rf -- "$temp"
}
trap cleanup EXIT
export SHELL="$temp/shell" OUT="$temp" GTK_THEME=Adwaita GDK_BACKEND=x11 GDK_SCALE=1 GDK_DPI_SCALE=1 GDK_GL=disable
export XDG_CONFIG_HOME="$temp/config"
source "$(dirname "$0")/wx-terminal-menu.sh"
cat > "$SHELL" <<'PEER'
#!/bin/bash
set -eu
stty raw -echo
stty size > "$OUT/initial"
printf '\033]2;probe-normal\007'
while IFS= read -r -n1 key; do
  case "$key" in
    b) printf '\007' ;;
    g) stty size >> "$OUT/grid" ;;
    q) exit ;;
  esac
done
PEER
chmod +x "$SHELL"
"$1" >"$temp/log" 2>&1 &
pid=$!
window=$(xdotool search --onlyvisible --sync --name '^probe-normal$' | head -1)
xdotool windowfocus --sync "$window"
if command -v ffmpeg >/dev/null; then
  video=${ELDER_WX_COMPACT_VIDEO:-$temp/header.mkv}
  ffmpeg -loglevel error -f x11grab -framerate 30 -video_size 920x630 -draw_mouse 0 \
    -i "$DISPLAY" -c:v ffv1 -progress "$temp/record" -y "$video" &
  capture=$!
  until grep -q '^frame=' "$temp/record" 2>/dev/null; do kill -0 "$capture"; sleep .03; done
fi
grid() {
  local count=0 rows columns
  if [[ -f $temp/grid ]]; then count=$(wc -l < "$temp/grid"); fi
  for _ in {1..80}; do
    xdotool key g
    if [[ -f $temp/grid ]] && (( $(wc -l < "$temp/grid") > count )); then
      read -r rows columns < <(tail -1 "$temp/grid")
      if (( $1 )); then echo "$rows $columns"; return; fi
    fi
    sleep .02
  done
  echo "Grid did not satisfy $1" >&2
  return 1
}
xdotool key b
timeout 4 xdotool search --onlyvisible --sync --name '^\[BEL\] probe-normal$' >/dev/null
timeout 4 xdotool search --onlyvisible --sync --name '^probe-normal$' >/dev/null
initial=$(grid 'rows > 0 && columns > 0')
diff -u "$temp/initial" <(echo "$initial")
xdotool windowsize --sync "$window" 900 600
normal=$(grid 'columns > 120 && rows > 24')
read -r original_rows original_columns <<< "$normal"
wx_terminal_application_action "$window" compact normal
compact=$(grid 'rows > original_rows && columns == original_columns')
xdotool key b
timeout 4 xdotool search --onlyvisible --sync --name '^\[BEL\] probe-normal$' >/dev/null
timeout 4 xdotool search --onlyvisible --sync --name '^probe-normal$' >/dev/null
wx_terminal_application_action "$window" compact compact
restored=$(grid 'rows == original_rows && columns == original_columns')
echo "Terminal grid normal $normal, compact $compact, restored $restored"
if [[ -n $capture ]]; then
  # Wait for the final frame rather than assuming one paint per key press.
  xdotool key b
  timeout 4 xdotool search --onlyvisible --sync --name '^\[BEL\] probe-normal$' >/dev/null
  timeout 4 xdotool search --onlyvisible --sync --name '^probe-normal$' >/dev/null
  kill -INT "$capture"
  wait "$capture" || [[ $? == 255 ]]
  capture=
  node "$(dirname "$0")/wx-terminal-caption.mts" "$video"
fi
xdotool key q
wait "$pid"
pid=
