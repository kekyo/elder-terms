#!/bin/bash
# Move one of two live shells away and back while the peer checks DSR ordering.
set -euo pipefail
temp=$(mktemp -d)
export XDG_CONFIG_HOME="$temp/config"
source "$(dirname "$0")/wx-terminal-menu.sh"
pid=
capture=
cleanup() {
  if [[ -n $capture ]]; then kill -INT "$capture" 2>/dev/null || :; wait "$capture" || :; fi
  if [[ -n $pid ]]; then xdotool search --onlyvisible --name ".*" getwindowname %@ 2>/dev/null | tail -8 >&2 || :; cat "$temp/pids" "$temp/keys" 2>/dev/null || :; fi
  if [[ -n $pid ]]; then kill "$pid" 2>/dev/null || :; fi
  rm -rf "$temp"
}
trap cleanup EXIT
export OUT=$temp SHELL="$temp/peer" NO_AT_BRIDGE=1
cat >"$SHELL" <<'PEER'
#!/bin/bash
set -eu
if mkdir "$OUT/first" 2>/dev/null; then id=first; else id=second; fi
echo "$$" >>"$OUT/pids"
stty raw -echo
title() { printf '\033]2;%s\007' "$1"; }
title "$id"
while IFS= read -r -n1 c; do
  echo "$$ $id $c" >>"$OUT/keys"
  if [[ $c == s ]]; then
    title streaming
    for i in {1..180}; do
      col=$((2 + i % 40))
      printf '\033[2;1H%04d\033[3;%dH\033[6n' "$i" "$col"
      IFS= read -r -d R response
      [[ $response == $'\033[3;'"$col" ]] || { title mismatch; exit 1; }
      echo "$i $EPOCHREALTIME" >>"$OUT/replies"
      sleep 0.003
    done
    title checked
  else
    title "$id-$c"
  fi
done
PEER
chmod +x "$SHELL"
if [[ -n ${ELDER_WX_TAB_VIDEO:-} ]]; then
  ffmpeg -loglevel error -f x11grab -framerate 30 -i "$DISPLAY" -c:v libx264rgb -crf 0 -preset ultrafast -y "$ELDER_WX_TAB_VIDEO" &
  capture=$!
fi
"$1" &
pid=$!
find_frame() {
  timeout 8 bash -c 'until xdotool search --onlyvisible --name "^$1$" 2>/dev/null; do sleep 0.02; done' _ "$1" | head -1
}
focus_frame() { xdotool windowraise "$1" windowfocus --sync "$1"; }
original=$(find_frame first)
focus_frame "$original"
xdotool key a
[[ $(find_frame first-a) == "$original" ]]
xdotool key ctrl+shift+t
[[ $(find_frame second) == "$original" ]]
xdotool key b
find_frame second-b >/dev/null
xdotool key ctrl+Tab
find_frame first-a >/dev/null
xdotool key s
find_frame streaming >/dev/null
wx_terminal_application_action "$original" move
[[ $(find_frame second-b) == "$original" ]]
other=$(find_frame streaming)
[[ $other != "$original" ]]
focus_frame "$other"
coproc OLD_FRAME { timeout 6 xprop -spy -id "$other" WM_NAME; }
old_pid=$OLD_FRAME_PID
read -r _ <&"${OLD_FRAME[0]}"
wx_terminal_application_action "$other" move
wait "$old_pid"
[[ $(find_frame streaming) == "$original" ]]
find_frame checked >/dev/null
[[ $(wc -l <"$temp/replies") == 180 ]]
awk 'NR>1 {gap=($2-last)*1000; if (gap>max) max=gap} {last=$2}
  END {printf "180 cursor reports in order, maximum interval %.3f ms\n",max}' "$temp/replies"
focus_frame "$original"
xdotool key c
find_frame first-c >/dev/null
wx_terminal_application_action "$original" move
other=$(find_frame first-c)
focus_frame "$other"
xdotool key ctrl+shift+w
[[ $(find_frame second-b) == "$original" ]]
focus_frame "$original"
xdotool key d
find_frame second-d >/dev/null
readarray -t children <"$temp/pids"
[[ ${#children[@]} == 2 && ${children[0]} != "${children[1]}" ]]
diff -u <(printf '%s first a\n%s second b\n%s first s\n%s first c\n%s second d\n' \
  "${children[0]}" "${children[1]}" "${children[0]}" "${children[0]}" "${children[1]}") "$temp/keys"
xdotool key ctrl+shift+w
wait "$pid"
pid=
