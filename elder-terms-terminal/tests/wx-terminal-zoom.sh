#!/bin/bash
# Ctrl+wheel and Ctrl+minus must change the font while preserving the PTY grid.
set -euo pipefail
temp=$(mktemp -d)
pid=
cleanup() {
  if [[ -n $pid ]]; then kill "$pid" 2>/dev/null || :; fi
  cat "$temp/log" >&2
  rm -rf -- "$temp"
}
trap cleanup EXIT
export SHELL="$temp/peer" OUT="$temp" GDK_BACKEND=x11 GTK_THEME=Adwaita GDK_SCALE=1 GDK_DPI_SCALE=1
cat >"$SHELL" <<'PEER'
#!/bin/bash
stty raw -echo
stty size >"$OUT/initial"
printf '\033]2;zoom-ready\007'
while IFS= read -r -n1 ch; do
  stty size >>"$OUT/grid"
  printf '%s' "$ch" >>"$OUT/keys"
  if [[ $ch == q ]]; then break; fi
done
PEER
chmod +x "$SHELL"
"$1" >"$temp/log" 2>&1 &
pid=$!
window=$(timeout 10 xdotool search --sync --onlyvisible --name '^zoom-ready$'|head -1)
xdotool windowfocus --sync "$window" mousemove --window "$window" 225 210
size() { xdotool getwindowgeometry --shell "$window" | awk -F= '/^WIDTH=/{w=$2}/^HEIGHT=/{print w,$2}'; }
read -r width height < <(size)
wait_size() {
  local w h
  for _ in {1..150}; do
    read -r w h < <(size)
    if (( $1 )); then echo "$width $height to $w $h"; return; fi
    sleep .03
  done
  echo "Zoom did not satisfy $1 ($width $height to $w $h)" >&2
  exit 1
}
xdotool keydown Control_L click 4 keyup Control_L
wait_size 'w > width || h > height'
xdotool key a ctrl+minus
# The initial window can contain a partial cell. Zoom settles on whole cells.
wait_size 'w <= width && h <= height'
xdotool key q
wait "$pid"
pid=
[[ $(cat "$temp/keys") == aq ]]
diff -u <(cat "$temp/initial" "$temp/initial") "$temp/grid"
