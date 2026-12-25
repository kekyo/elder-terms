#!/bin/bash
# Use the same peer and samples as the GTK docking benchmark.
set -euo pipefail
if [[ ${1:-} != --inside ]]; then
  exec xvfb-run -a -s '-screen 0 1800x1000x24' dbus-run-session -- bash "$0" --inside "$@"
fi
binary=$2
mode=$3
scratch=$8
peer=$9
export XDG_CONFIG_HOME="$scratch/config" XDG_DATA_HOME="$scratch/data" GDK_BACKEND=x11
source "$(dirname "$0")/wx-terminal-menu.sh"
export GSETTINGS_BACKEND=memory
KWIN_COMPOSE=N kwin_x11 --replace >"$scratch/wm.log" 2>&1 &
wm=$!
app=
finish() {
  if [[ -n $app ]]; then kill "$app" 2>/dev/null || :; fi
  kill "$wm" 2>/dev/null || :
  wait 2>/dev/null || :
}
trap finish EXIT
gdbus wait --session --timeout=20 org.kde.KWin
profile="$scratch/Remote.ini"
args=(-c "$profile")
if [[ $mode == local ]]; then
  printf '[general]\ntype=local\n[local]\ncommand_line=%s\n' "$peer" >"$profile"
else
  printf '[general]\ntype=ssh\n[ssh]\naddress=127.0.0.1\nport=%s\nusername=%s\nidentity_file=%s\n' "$4" "$5" "$6" >"$profile"
  args+=("--test-ssh-known-hosts-file=$7")
fi
NO_AT_BRIDGE=1 GIO_USE_VFS=local DBUS_SESSION_BUS_ADDRESS=disabled: "$binary" "${args[@]}" >"$scratch/Remote.log" 2>&1 &
app=$!
peer_window() {
  local found
  # A detached frame can disappear while XQueryTree walks its children.
  for _ in {1..600}; do
    if found=$(xdotool search --onlyvisible --name "^peer-$1$" 2>/dev/null | head -1) &&
        [[ -n $found ]]; then echo "$found"; return; fi
    kill -0 "$app"
    sleep .05
  done
  return 1
}
benchmark() {
  xdotool windowactivate --sync "$1"
  xdotool type --clearmodifiers "bench-$2"
  xdotool key Return
  for _ in {1..600}; do
    if grep -q "\"phase\":\"$2\"" "$scratch/measurements.ndjson" 2>/dev/null; then return; fi
    kill -0 "$app"
    sleep .05
  done
  cat "$scratch/Remote.log" >&2
  return 1
}
await_peer() {
  for _ in {1..600}; do
    if [[ -s $scratch/ready && $(cat "$scratch/ready") != "$1" ]]; then return; fi
    kill -0 "$app"
    # The Linux SSH transport asks for the configured username.
    if [[ $mode == ssh ]]; then xdotool key Return; fi
    sleep .05
  done
  cat "$scratch/Remote.log" >&2
  return 1
}
if [[ $mode == ssh ]]; then
  xdotool windowactivate --sync "$(timeout 30 xdotool search --onlyvisible --sync --name '^elder-terms$' | head -1)"
fi
await_peer ''
original=$(peer_window '[0-9]+')
first=$(cat "$scratch/ready")
benchmark "$original" before
xdotool key ctrl+shift+t
await_peer "$first"
second=$(cat "$scratch/ready")
[[ $second != "$first" && $(peer_window "$second") == "$original" ]]
xdotool key ctrl+Tab
[[ $(peer_window "$first") == "$original" ]]
benchmark "$original" docked
wx_terminal_application_action "$original" move
other=
for _ in {1..600}; do
  other=$(peer_window "$first")
  [[ $other != "$original" ]] && break
  sleep .05
done
[[ -n $other && $other != "$original" ]]
[[ $(peer_window "$second") == "$original" ]]
benchmark "$other" undocked
coproc OLD_FRAME { timeout 15 xprop -spy -id "$other" WM_NAME; }
old_pid=$OLD_FRAME_PID
read -r _ <&"${OLD_FRAME[0]}"
wx_terminal_application_action "$other" move
wait "$old_pid"
[[ $(peer_window "$first") == "$original" ]]
xdotool windowactivate --sync "$original" key ctrl+shift+w
[[ $(peer_window "$second") == "$original" ]]
xdotool key ctrl+shift+w
wait "$app"
app=
