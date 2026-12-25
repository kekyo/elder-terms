#!/bin/bash
# Inspect the live session identity and the actual renderer in About.
set -euo pipefail
temp=$(mktemp -d)
pid=
cleanup() {
  if [[ -n $pid ]]; then kill "$pid" 2>/dev/null || :; fi
  cat "$temp/log" >&2
  rm -rf "$temp"
}
trap cleanup EXIT
unset NO_AT_BRIDGE AT_SPI_BUS_ADDRESS
export XDG_CONFIG_HOME="$temp" GDK_BACKEND=x11 GTK_THEME=Adwaita LC_ALL=C.UTF-8
cat >"$temp/Workspace.ini" <<INI
[general]
type=local
name=Workspace
[local]
command_line=/bin/cat
INI
"$1" -c "$temp/Workspace.ini" >"$temp/log" 2>&1 &
pid=$!
window=$(timeout 8 xdotool search --sync --onlyvisible --all --pid "$pid" --name '^elder-terms$' |head -1)
xdotool windowfocus --sync "$window"
width=$(xdotool getwindowgeometry --shell "$window"|sed -n 's/^WIDTH=//p')
xdotool mousemove --window "$window" "$((width-155))" 26 click 1
xdotool key End Up Return
timeout 5 xdotool search --onlyvisible --sync --name '^About elder-terms$'
"$2" | tee "$temp/labels"
grep -F 'Workspace' "$temp/labels"
grep -F 'local terminal' "$temp/labels"
grep -E 'Version [0-9]+\.' "$temp/labels"
grep -E '(Cairo|OpenGL( ES)?) / X11' "$temp/labels"
