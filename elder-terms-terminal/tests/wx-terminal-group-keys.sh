#!/bin/bash
# Reorder three live tabs, detach one and check the original PTYs still receive input.
set -euo pipefail
temp=$(mktemp -d)
pid=
cleanup() {
  if [[ -n $pid ]]; then kill "$pid" 2>/dev/null || :; fi
  cat "$temp/log" >&2
  rm -rf "$temp"
}
trap cleanup EXIT
export XDG_CONFIG_HOME="$temp" OUT="$temp" NO_AT_BRIDGE=1 GTK_THEME=Adwaita GDK_BACKEND=x11
cat >"$temp/peer" <<'PEER'
#!/bin/bash
for n in 1 2 3 4; do mkdir "$OUT/$n" 2>/dev/null && break; done
printf '\033]2;group-%s\007' "$n"
while read -r line; do echo "$line" >>"$OUT/$n/input"; done
PEER
chmod +x "$temp/peer"
cat >"$temp/Session.ini" <<INI
[general]
type=local
[local]
command_line=$temp/peer
[terminal]
move_tab_up_key=F3
move_tab_down_key=F4
previous_tab_key=F8
next_tab_key=F9
undock_key=F10
INI
if [[ ${2:-} == --locked ]]; then
  echo docking_enabled=false >>"$temp/Session.ini"
fi
"$1" -c "$temp/Session.ini" >"$temp/log" 2>&1 &
pid=$!
find_tab() { timeout 5 xdotool search --onlyvisible --sync --all --pid "$pid" --name "^group-$1$" |head -1; }
frame=$(find_tab 1)
if [[ ${2:-} == --locked ]]; then
  source "$(dirname "$0")/wx-terminal-menu.sh"
  wx_terminal_application_action "$frame" compact
  xdotool key ctrl+comma
  editor=$(timeout 6 xdotool search --sync --onlyvisible --name 'Connection settings' |head -1)
  xdotool windowfocus --sync "$editor" key ctrl+s
  timeout 5 bash -c 'until grep -qx compact_mode=true "$OUT/Session.ini"; do sleep .05; done'
  xdotool windowfocus --sync "$frame" key ctrl+shift+t
  other=$(find_tab 2)
  [[ $other != "$frame" && $(find_tab 1) == "$frame" ]]
  xdotool windowfocus --sync "$other" key ctrl+shift+w
  xdotool windowfocus --sync "$frame" key ctrl+shift+w
  wait "$pid"
  pid=
  exit 0
fi
xdotool windowfocus --sync "$frame" key ctrl+shift+t
[[ $(find_tab 2) == "$frame" ]]
xdotool key ctrl+shift+t
[[ $(find_tab 3) == "$frame" ]]
xdotool key F8
[[ $(find_tab 2) == "$frame" ]]
xdotool key F3 F9
[[ $(find_tab 1) == "$frame" ]]
xdotool key F4 F8
[[ $(find_tab 3) == "$frame" ]]
xdotool key F10
[[ $(find_tab 2) == "$frame" ]]
other=$(find_tab 3)
[[ $other != "$frame" ]]
xdotool windowfocus --sync "$other" type detached
xdotool key Return
timeout 5 bash -c 'until grep -qx detached "$OUT/3/input" 2>/dev/null; do sleep .05; done'
xdotool key ctrl+shift+w
xdotool windowfocus --sync "$frame" key F8
[[ $(find_tab 1) == "$frame" ]]
xdotool type grouped
xdotool key Return
timeout 5 bash -c 'until grep -qx grouped "$OUT/1/input" 2>/dev/null; do sleep .05; done'
xdotool key ctrl+shift+w
find_tab 2 >/dev/null
xdotool key ctrl+shift+w
wait "$pid"
pid=
