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
if [[ ${3:-} == --ja ]]; then
  mkdir -p "$temp/elder-terms"
  printf '[general]\nui_language=ja\n' >"$temp/elder-terms/global.ini"
fi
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
coproc OBSERVER { "$2" --observe; }
snapshot() {
  echo "$1" >&"${OBSERVER[1]}"
  while read -r -t 5 line <&"${OBSERVER[0]}"; do
    if [[ $line == END ]]; then return 0; fi
    printf '%s\n' "$line"
  done
  return 1
}
xdotool windowfocus --sync "$window"
width=$(xdotool getwindowgeometry --shell "$window"|sed -n 's/^WIDTH=//p')
# With no clipboard owner and no link under the pointer, Paste must be
# insensitive and Copy Link should not be offered.
xdotool mousemove --window "$window" 230 122 click 3
snapshot sensitivity >"$temp/context"
if [[ ${3:-} == --ja ]]; then
  cat "$temp/context"
  grep -q 'コピー' "$temp/context"
  grep -q '貼り付け' "$temp/context"
  grep -q 'BREAKを送信' "$temp/context"
  xdotool key Escape
  xdotool mousemove --window "$window" "$((width-195))" 26 click 1
  snapshot labels >"$temp/transfer"
  grep -Fx 'テキスト（送信）' "$temp/transfer"
  grep -Fx 'ログ記録' "$temp/transfer"
  xdotool key Escape
  xdotool mousemove --window "$window" "$((width-155))" 26 click 1
  snapshot labels >"$temp/application"
  grep -Fx '設定' "$temp/application"
  grep -Fx 'elder-termsについて' "$temp/application"
  exit 0
fi
grep -E '[[:space:]](Copy|Paste|Copy Link)$' "$temp/context"
grep -qx $'disabled\tPaste' "$temp/context"
if grep -q $'\tCopy Link$' "$temp/context"; then exit 1; fi
xdotool key Escape
xdotool mousemove --window "$window" "$((width-195))" 26 click 1
snapshot labels >"$temp/transfer"
grep -Fx 'Text (Send)' "$temp/transfer"
grep -Fx 'Log recording' "$temp/transfer"
xdotool key Escape
xdotool mousemove --window "$window" "$((width-155))" 26 click 1
xdotool key End Up Return
timeout 5 xdotool search --onlyvisible --sync --name '^About elder-terms$'
snapshot labels >"$temp/labels"
cat "$temp/labels"
grep -F 'Workspace' "$temp/labels"
grep -F 'local terminal' "$temp/labels"
grep -E 'Version [0-9]+\.' "$temp/labels"
grep -E '(Cairo|OpenGL( ES)?) / X11' "$temp/labels"
xdotool key Return
xdotool windowfocus --sync "$window" key ctrl+shift+t
# Only the hovered row offers its close button. Closing it must leave
# the second session alive and focused for the next keyboard command.
xdotool mousemove --window "$window" 38 68
for attempt in {1..30}; do
  snapshot positions >"$temp/rows"
  if grep -Eq '^[0-9]+ [0-9]+ ×$' "$temp/rows"; then break; fi
  sleep .05
done
cat "$temp/rows"
[[ $(grep -Ec '^[0-9]+ [0-9]+ ×$' "$temp/rows") == 1 ]]
read -r x y _ < <(grep -E '^[0-9]+ [0-9]+ ×$' "$temp/rows")
xdotool mousemove --sync "$x" "$y" click 1
xdotool key ctrl+shift+w
wait "$pid"
pid=
