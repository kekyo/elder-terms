#!/bin/bash
# The shared editor validates and saves all supported remote backends.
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
cat > "$temp/global.ini" <<'INI'
[ssh]
port=2200
[serial]
baudrate=9600
INI

wait_title() {
  local title=$1
  local window=
  for _ in {1..200}; do
    window=$(xdotool search --onlyvisible --all --pid "$pid" --name "^$title - elder-terms$" 2>/dev/null | head -1 || :)
    if [[ -n $window ]]; then printf '%s\n' "$window"; return 0; fi
    kill -0 "$pid" 2>/dev/null || return 1
    sleep 0.05
  done
  for id in $(xdotool search --onlyvisible --all --pid "$pid" 2>/dev/null || :); do
    xdotool getwindowname "$id" >&2 || :
  done
  return 1
}

"$binary" --launcher "$temp" > "$temp/out" 2> "$temp/err" &
pid=$!
window=$(wait_title 'New connection')
xdotool windowfocus --sync "$window"
xdotool key ctrl+1
xdotool type 'SSH-New'
xdotool key ctrl+4 Home Down Down Down
xdotool key ctrl+2
xdotool type old.example
xdotool key ctrl+3
xdotool key ctrl+a
xdotool type 70000
xdotool key ctrl+s
wait_title 'Invalid settings' >/dev/null
[[ ! -e $temp/connections/SSH-New.ini ]]
xdotool key ctrl+3 ctrl+a
xdotool type 2222
xdotool key ctrl+s
wait_title SSH-New >/dev/null
profile="$temp/connections/SSH-New.ini"
rg -q '^type=ssh$' "$profile"
rg -q '^address=old.example$' "$profile"
rg -q '^port=2222$' "$profile"
printf '\n[terminal]\nscrollback_lines=5432\n' >> "$profile"
xdotool key ctrl+2 ctrl+a
xdotool type new.example
xdotool key ctrl+s
wait_title SSH-New >/dev/null
rg -q '^address=new.example$' "$profile"
rg -q '^scrollback_lines=5432$' "$profile"
xdotool key ctrl+3 Tab space ctrl+s
wait_title SSH-New >/dev/null
if rg -q '^port=' "$profile"; then exit 1; fi
xdotool key ctrl+q
wait "$pid"
pid=

"$binary" --launcher "$temp" > "$temp/reopen.out" 2> "$temp/reopen.err" &
pid=$!
window=$(wait_title SSH-New)
xdotool windowfocus --sync "$window"
xdotool key ctrl+2 ctrl+a
xdotool type reopened.example
xdotool key ctrl+s
rg -q '^address=reopened.example$' "$temp/connections/SSH-New.ini"
rg -q '^scrollback_lines=5432$' "$temp/connections/SSH-New.ini"
xdotool key ctrl+q
wait "$pid"
pid=

for kind in Telnet Serial; do
  root="$temp/$kind"
  mkdir -p "$root/connections"
  cp "$temp/global.ini" "$root/global.ini"
  "$binary" --launcher "$root" > "$temp/$kind.out" 2> "$temp/$kind.err" &
  pid=$!
  window=$(wait_title 'New connection')
  xdotool windowfocus --sync "$window"
  xdotool key ctrl+1
  xdotool type "$kind-New"
  xdotool key ctrl+4 Home Down
  if [[ $kind == Telnet ]]; then
    xdotool key ctrl+2
    xdotool type telnet.example
  else
    xdotool key ctrl+4 Down ctrl+2
    xdotool type /dev/ttyUSB0
  fi
  xdotool key ctrl+s
  wait_title "$kind-New" >/dev/null
  profile="$root/connections/$kind-New.ini"
  rg -q "^type=${kind,,}$" "$profile"
  if [[ $kind == Telnet ]]; then
    rg -q '^address=telnet.example$' "$profile"
  else
    rg -q '^device=/dev/ttyUSB0$' "$profile"
    if rg -q '^baudrate=' "$profile"; then exit 1; fi
  fi
  printf '\n[terminal]\nscrollback_lines=6789\n' >> "$profile"
  xdotool key ctrl+q
  wait "$pid"
  pid=

  "$binary" --launcher "$root" > "$temp/$kind.reopen.out" 2> "$temp/$kind.reopen.err" &
  pid=$!
  window=$(wait_title "$kind-New")
  xdotool windowfocus --sync "$window"
  xdotool key ctrl+2 ctrl+a
  if [[ $kind == Telnet ]]; then
    xdotool type changed.example
  else
    xdotool type /dev/ttyUSB1
  fi
  xdotool key ctrl+s
  rg -q '^scrollback_lines=6789$' "$profile"
  if [[ $kind == Telnet ]]; then
    rg -q '^address=changed.example$' "$profile"
  else
    rg -q '^device=/dev/ttyUSB1$' "$profile"
  fi
  xdotool key ctrl+q
  wait "$pid"
  pid=
done

# Only the port is invalid. The unrelated history setting must be within
# its own allowed range (at least 1000 lines) and must survive the repair.
mkdir -p "$temp/invalid/connections"
profile="$temp/invalid/connections/Repair.ini"
for bad in 70000 wrong; do
  printf '[general]\ntype=ssh\n[ssh]\naddress=example.org\nport=%s\n[terminal]\nscrollback_lines=1777\n' "$bad" >"$profile"
  "$binary" --launcher "$temp/invalid" > "$temp/invalid.out" 2> "$temp/invalid.err" &
  pid=$!
  window=$(wait_title 'Invalid settings')
  xdotool windowfocus --sync "$window"
  xdotool key ctrl+s
  grep -q "^port=$bad$" "$profile"
  xdotool key ctrl+3 ctrl+a
  xdotool type 2200
  xdotool key ctrl+s
  wait_title Repair >/dev/null
  grep -q '^port=2200$' "$profile"
  grep -q '^scrollback_lines=1777$' "$profile"
  xdotool key ctrl+q
  wait "$pid"
  pid=
done
