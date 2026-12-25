#!/bin/bash
# The shared launcher opens each saved transport without rewriting its profile.
set -euo pipefail

binary=$1
temp=$(mktemp -d)
export XDG_RUNTIME_DIR="$temp/runtime"
mkdir -m 700 "$XDG_RUNTIME_DIR"
pid=
cleanup() {
  if [[ -n $pid ]]; then kill "$pid" 2>/dev/null || :; fi
  rm -rf -- "$temp"
}
trap cleanup EXIT
export NO_AT_BRIDGE=1 GDK_BACKEND=x11
mkdir "$temp/connections"

cat > "$temp/connections/SSH.ini" <<'INI'
[general]
type=ssh
[ssh]
address=127.0.0.1
port=1
username=probe
INI
cat > "$temp/connections/Telnet.ini" <<'INI'
[general]
type=telnet
[telnet]
address=127.0.0.1
port=1
INI
cat > "$temp/connections/Serial.ini" <<INI
[general]
type=serial
[serial]
device=$temp/missing-device
baudrate=9600
bits=8
parity=n
stop_bit=1
flow_control=none
carrier_detect=ignore
INI

wait_window() {
  local title=$1
  local window=
  for _ in {1..200}; do
    window=$(xdotool search --onlyvisible --all --pid "$pid" --name "^($title)$" 2>/dev/null | head -1 || :)
    if [[ -n $window ]]; then printf '%s\n' "$window"; return 0; fi
    kill -0 "$pid" 2>/dev/null || return 1
    sleep 0.05
  done
  for id in $(xdotool search --onlyvisible --all --pid "$pid" 2>/dev/null || :); do
    xdotool getwindowname "$id" >&2 || :
  done
  return 1
}

for kind in SSH Telnet Serial; do
  profile="$temp/connections/$kind.ini"
  mkdir "$temp/$kind-root"
  mkdir -p "$temp/$kind-root/connections"
  cp "$profile" "$temp/$kind-root/connections/$kind.ini"
  "$binary" --launcher "$temp/$kind-root" > "$temp/$kind.out" 2> "$temp/$kind.err" &
  pid=$!
  window=$(wait_window "$kind - elder-terms") || { cat "$temp/$kind.err" >&2; exit 1; }
  xdotool windowfocus --sync "$window"
  xdotool key F5
  terminal=$(wait_window 'elder-terms|Disconnected - elder-terms') || {
    cat "$temp/$kind.err" >&2; exit 1;
  }
  if ! xdotool search --onlyvisible --all --pid "$pid" --name "^$kind - elder-terms$" | grep -qx "$window"; then
    echo "Opening $kind hid or replaced the launcher" >&2
    exit 1
  fi
  xdotool windowfocus --sync "$terminal"
  xdotool key ctrl+shift+w
  timeout 6 bash -c 'while xprop -id "$1" WM_NAME >/dev/null 2>&1; do sleep .05; done' _ "$terminal"
  [[ $(wait_window "$kind - elder-terms") == "$window" ]]
  cmp "$profile" "$temp/$kind-root/connections/$kind.ini"
  xdotool windowfocus --sync "$window"
  xdotool key ctrl+q
  wait "$pid"
  pid=
done
