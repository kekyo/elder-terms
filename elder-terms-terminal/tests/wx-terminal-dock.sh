#!/bin/bash
# Join two processes under KWin and check the original peers still receive input.
set -euo pipefail
if [[ ${1:-} != --inside ]]; then
  exec xvfb-run -a -s '-screen 0 1800x1000x24' dbus-run-session -- bash "$0" --inside "$@"
fi
binary=$(realpath "$2")
temp=$(mktemp -d)
pids=()
server=
remote=false
if [[ ${3:-} == --telnet || ${3:-} == --reject ]]; then remote=true; fi
finish() {
  local status=$?
  if [[ -n $server ]]; then kill -- "-$server" 2>/dev/null || :; fi
  if ((${#pids[@]})); then kill "${pids[@]}" 2>/dev/null || :; fi
  if ((status)); then
    cat "$temp"/*.err >&2 || :
    xdotool search --onlyvisible --name '.*' getwindowname %@ >&2 || :
  fi
  rm -rf "$temp"
}
trap finish EXIT
export XDG_CONFIG_HOME="$temp/config" XDG_DATA_HOME="$temp/data" OUT="$temp"
export GIO_USE_VFS=local GDK_BACKEND=x11 GSETTINGS_BACKEND=memory NO_AT_BRIDGE=1 GTK_THEME=Adwaita
KWIN_COMPOSE=N kwin_x11 --replace >"$temp/wm.log" 2>&1 & pids+=($!)
gdbus wait --session --timeout=20 org.kde.KWin
timeout 10 bash -c 'until xprop -root _NET_SUPPORTED |grep -q _NET_WM_MOVERESIZE; do sleep .05; done'
cat >"$temp/peer" <<'SCRIPT'
#!/bin/bash
mkdir "$OUT/$1" || exit 1
printf '\033]2;dock-%s\007' "$1"
while read -r line; do
  echo "$line" >>"$OUT/$1/input"
  if [[ $line == done ]]; then exit; fi
done
SCRIPT
chmod +x "$temp/peer"
window() { timeout 6 xdotool search --sync --onlyvisible --name "^dock-$1$" |head -1; }
names=(alpha beta)
if [[ ${3:-} == --tab ]]; then names+=(gamma); fi
if $remote; then
  # Keep the TELNET peer alive across the move. The original process still
  # owns the socket even after it has destroyed its last visible terminal.
  mkdir -p "$temp/beta" "$XDG_CONFIG_HOME/elder-terms"
  printf '[theme.red]\nname=Red\n' >"$XDG_CONFIG_HOME/elder-terms/theme.ini"
  cat >"$temp/remote" <<'SCRIPT'
#!/bin/bash
mkdir "$OUT/connected" || exit 1
printf '\033]2;dock-beta\007'
LC_ALL=C stdbuf -o0 tr -cd '\040-\176\r' | while IFS= read -r -d $'\r' line; do
  if [[ -n $line ]]; then echo "$line" >>"$OUT/beta/input"; fi
done
SCRIPT
  chmod +x "$temp/remote"
  setsid socat -d -d TCP-LISTEN:0,bind=127.0.0.1,reuseaddr,fork \
    "EXEC:$temp/remote" 2>"$temp/server.err" &
  server=$!
  timeout 6 bash -c 'until grep -q "listening on" "$OUT/server.err"; do sleep .05; done'
  port=$(sed -n 's/.*listening on AF=2 127\.0\.0\.1:\([0-9][0-9]*\).*/\1/p' "$temp/server.err")
  printf '[general]\ntype=telnet\ntheme=red\n[telnet]\naddress=127.0.0.1\nport=%s\n' "$port" >"$temp/beta.ini"
fi
for name in "${names[@]}"; do
  if ! $remote || [[ $name != beta ]]; then
    printf '[general]\ntype=local\n[local]\ncommand_line=%s/peer %s\n' "$temp" "$name" >"$temp/$name.ini"
  fi
  "$binary" -c "$temp/$name.ini" 2>"$temp/$name.err" & pids+=($!)
  window "$name"
done
alpha=$(window alpha)
beta=$(window beta)
xdotool windowmove "$alpha" 40 100 windowmove "$beta" 950 100
if [[ ${3:-} == --tab ]]; then
  gamma=$(window gamma)
  xdotool windowmove "$gamma" 950 100
fi
xdotool windowactivate --sync "$beta" type before
xdotool key Return
timeout 5 bash -c 'until grep -qx before "$OUT/beta/input" 2>/dev/null; do sleep .05; done'
if [[ ${3:-} == --reject ]]; then
  # The destination cannot import a profile if its theme disappeared.
  rm "$XDG_CONFIG_HOME/elder-terms/theme.ini"
fi
xdotool mousemove --window "$beta" 125 24 mousedown 1
for step in {1..20}; do
  xdotool mousemove "$((1075-40*step))" "$((124+6*step))"
  sleep .025
done
sleep .4
xdotool mouseup 1
if [[ ${3:-} == --reject ]]; then
  timeout 6 bash -c 'until grep -q "Terminal window move was not accepted" "$OUT/alpha.err"; do sleep .05; done'
  [[ $(window beta) == "$beta" && $(window alpha) == "$alpha" ]]
  xdotool windowactivate --sync "$beta" type continued
  xdotool key Return
  timeout 5 bash -c 'until grep -qx continued "$OUT/beta/input"; do sleep .05; done'
  xdotool key ctrl+shift+w
  xdotool windowactivate --sync "$alpha" type done
  xdotool key Return
  wait "${pids[1]}"
  wait "${pids[2]}"
  exit 0
fi
timeout 7 bash -c 'until [[ $(xdotool getwindowname "$1") == dock-beta ]]; do sleep .05; done' _ "$alpha"
xdotool windowactivate --sync "$alpha" type continued
xdotool key Return ctrl+Tab
[[ $(window alpha) == "$alpha" ]]
if [[ ${3:-} == --tab ]]; then
  # Approach the first row, then cross GTK's drag threshold within it.
  # A single jump from the terminal to outside the row may be coalesced.
  for offset in {10..0}; do
    xdotool mousemove --window "$alpha" "$((42+offset*6))" 68
    sleep .025
  done
  xdotool mousedown 1
  for step in {1..8}; do
    xdotool mousemove_relative --sync 4 0
    sleep .025
  done
  for step in {1..22}; do
    xdotool mousemove "$((82+48*step))" "$((168+4*step))"
    sleep .025
  done
  xdotool mouseup 1
  timeout 7 bash -c 'until [[ $(xdotool getwindowname "$1") == dock-alpha ]]; do sleep .05; done' _ "$gamma"
  xdotool windowactivate --sync "$gamma" type done
  xdotool key Return
  [[ $(window gamma) == "$gamma" ]]
  xdotool type done
  xdotool key Return
else
  xdotool type done
  xdotool key Return
fi
[[ $(window beta) == "$alpha" ]]
xdotool windowactivate --sync "$alpha" type done
xdotool key Return
timeout 5 bash -c 'until grep -qx done "$OUT/beta/input"; do sleep .05; done'
if $remote; then xdotool key ctrl+shift+w; fi
diff -u <(printf 'before\ncontinued\ndone\n') "$temp/beta/input"
diff -u <(printf 'done\n') "$temp/alpha/input"
# The process that owned the original PTY stays until its child is reaped.
wait "${pids[1]}"
wait "${pids[2]}"
if [[ ${3:-} == --tab ]]; then wait "${pids[3]}"; fi
