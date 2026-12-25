#!/bin/bash
# Serial traffic survives a menu move and reconnects after pseudo-terminal loss.
set -euo pipefail

binary=$1
helper=$2
temp=$(mktemp -d)
export XDG_CONFIG_HOME="$temp/config"
source "$(dirname "$0")/wx-terminal-menu.sh"
terminal_pid=
peer_pid=
cleanup() {
  if [[ -n $terminal_pid ]]; then kill "$terminal_pid" 2>/dev/null || :; fi
  if [[ -n $peer_pid ]]; then kill "$peer_pid" 2>/dev/null || :; fi
  exec 3>&- 2>/dev/null || :
  rm -rf -- "$temp"
}
trap cleanup EXIT

mkfifo "$temp/peer-input"
exec 3<> "$temp/peer-input"
"$helper" < "$temp/peer-input" > "$temp/peer-output" 2> "$temp/peer-error" &
peer_pid=$!
device=
for _ in {1..200}; do
  device=$(sed -n 's/^READY //p' "$temp/peer-output" | head -1)
  [[ -n $device ]] && break
  kill -0 "$peer_pid" 2>/dev/null || { cat "$temp/peer-error" >&2; exit 1; }
  sleep 0.05
done
[[ -n $device ]]
ln -s "$device" "$temp/port"
device=$temp/port
cat > "$temp/serial.ini" <<PROFILE
[general]
type=serial
[terminal]
return_code=lf
[serial]
device=$device
device_match_mode=path
baudrate=9600
bits=8
parity=n
stop_bit=1
flow_control=none
carrier_detect=ignore
PROFILE

export NO_AT_BRIDGE=1
"$binary" -c "$temp/serial.ini" > "$temp/terminal.out" 2> "$temp/terminal.err" &
terminal_pid=$!
window=
for _ in {1..200}; do
  window=$(xdotool search --onlyvisible --name '^elder-terms$' 2>/dev/null | head -1 || :)
  [[ -n $window ]] && break
  kill -0 "$terminal_pid" 2>/dev/null || { cat "$temp/terminal.err" >&2; exit 1; }
  sleep 0.05
done
[[ -n $window ]]
xdotool windowfocus --sync "$window"
for _ in {1..200}; do
  printf 'TX \033]2;serial-ready\007\n' >&3
  window=$(xdotool search --onlyvisible --name '^serial-ready$' 2>/dev/null | head -1 || :)
  [[ -n $window ]] && break
  kill -0 "$terminal_pid" 2>/dev/null || { cat "$temp/terminal.err" >&2; exit 1; }
  sleep 0.05
done
[[ -n $window ]]
xdotool windowfocus --sync "$window"
xdotool type --clearmodifiers before
xdotool key Return
for _ in {1..200}; do
  sed -n 's/^RX //p' "$temp/peer-output" | xxd -r -p > "$temp/received"
  rg -a -F -q before "$temp/received" && break
  sleep 0.05
done
rg -a -F -q before "$temp/received"
coproc ORIGINAL { xprop -spy -id "$window" WM_NAME; }
original_pid=$ORIGINAL_PID
read -r _ <&"${ORIGINAL[0]}"
wx_terminal_application_action "$window" move
wait "$original_pid"
window=$(xdotool search --sync --onlyvisible --name '^serial-ready$' | head -1)
xdotool windowfocus --sync "$window"
printf 'TX \033]2;serial-moved\007\n' >&3
window=$(xdotool search --sync --onlyvisible --name '^serial-moved$' | head -1)
xdotool windowfocus --sync "$window"
xdotool type --clearmodifiers after
xdotool key Return
for _ in {1..200}; do
  sed -n 's/^RX //p' "$temp/peer-output" | xxd -r -p > "$temp/received"
  rg -a -F -q after "$temp/received" && break
  sleep 0.05
done
rg -a -F -q after "$temp/received"
printf 'QUIT\n' >&3
wait "$peer_pid"
peer_pid=
rm "$temp/port"
mkfifo "$temp/peer-input2"
exec 4<> "$temp/peer-input2"
"$helper" < "$temp/peer-input2" > "$temp/peer-output2" 2> "$temp/peer-error2" &
peer_pid=$!
device2=
for _ in {1..200}; do
  device2=$(sed -n 's/^READY //p' "$temp/peer-output2" | head -1)
  [[ -n $device2 ]] && break
  sleep 0.05
done
[[ -n $device2 ]]
ln -s "$device2" "$temp/port"
for _ in {1..200}; do
  printf 'TX \033]2;serial-recovered\007\n' >&4
  window=$(xdotool search --onlyvisible --name '^serial-recovered$' 2>/dev/null | head -1 || :)
  [[ -n $window ]] && break
  sleep 0.05
done
[[ -n $window ]]
xdotool windowfocus --sync "$window"
xdotool type --clearmodifiers recovered
xdotool key Return
for _ in {1..200}; do
  sed -n 's/^RX //p' "$temp/peer-output2" | xxd -r -p > "$temp/received2"
  rg -a -F -q recovered "$temp/received2" && break
  sleep 0.05
done
rg -a -F -q recovered "$temp/received2"
xdotool key --clearmodifiers ctrl+shift+w
wait "$terminal_pid"
terminal_pid=
printf 'QUIT\n' >&4
wait "$peer_pid"
peer_pid=
