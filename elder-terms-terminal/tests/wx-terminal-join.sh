#!/bin/bash
# Combine sessions started independently and switch by clicking their left-hand rows.
set -euo pipefail
temp=$(mktemp -d)
export XDG_RUNTIME_DIR="$temp/runtime"
mkdir -m 700 "$XDG_RUNTIME_DIR"
pid=
cleanup() {
  if [[ -n $pid ]]; then kill "$pid" 2>/dev/null || :; fi
  cat "$temp/log" >&2
  rm -rf "$temp"
}
trap cleanup EXIT
export G_DEBUG=fatal-criticals NO_AT_BRIDGE=1 GDK_BACKEND=x11 GTK_THEME=Adwaita OUT="$temp" XDG_CONFIG_HOME="$temp"
mkdir "$temp/connections"
cat >"$temp/peer" <<'PEER'
#!/bin/bash
mkdir "$OUT/1" 2>/dev/null && n=1 || { mkdir "$OUT/2" && n=2 || exit 1; }
printf '\033]2;join-%s\007' "$n"
while read -r line; do
  echo "$line" >>"$OUT/$n/input"
  if [[ $line == done ]]; then exit 0; fi
done
PEER
chmod +x "$temp/peer"
printf '[general]\ntype=local\n[local]\ncommand_line=%s/peer\n' "$temp" >"$temp/connections/Local.ini"
"$1" --launcher "$temp" 2>"$temp/log" &
pid=$!
find_window() {
  timeout 6 xdotool search --sync --onlyvisible --all --pid "$pid" --name "^$1$" | head -1
}
launcher=$(find_window 'Local - elder-terms')
xdotool windowfocus --sync "$launcher" key F5
first=$(find_window join-1)
xdotool windowfocus --sync "$launcher" key F5
second=$(find_window join-2)
[[ $first != "$second" ]]
xdotool windowraise "$second" windowfocus --sync "$second"
width=$(xdotool getwindowgeometry --shell "$second" | sed -n 's/^WIDTH=//p')
xdotool mousemove --window "$second" "$((width-155))" 26 click 1
xdotool mousemove --window "$second" "$((width-100))" 150 click 1
chooser=$(find_window 'Move to window')
xdotool windowfocus --sync "$chooser" key Home Return
timeout 5 bash -c 'until [[ $(xdotool getwindowname "$1") == join-2 ]]; do sleep .05; done' _ "$first"
xdotool windowfocus --sync "$first" type together
xdotool key Return
xdotool mousemove --window "$first" 46 68 click 1
[[ $(find_window join-1) == "$first" ]]
xdotool type first
xdotool key Return
xdotool mousemove --window "$first" 46 101 click 1
[[ $(find_window join-2) == "$first" ]]
xdotool type done
xdotool key Return
find_window join-1
xdotool type done
xdotool key Return
xdotool windowfocus --sync "$launcher" key ctrl+q
wait "$pid"
pid=
diff -u <(printf 'first\ndone\n') "$temp/1/input"
diff -u <(printf 'together\ndone\n') "$temp/2/input"
