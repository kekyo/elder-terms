#!/bin/bash
# A peer's ZMODEM receive request starts a transfer without opening the modem dialog.
set -euo pipefail
binary=$(realpath "$1")
temp=$(mktemp -d)
terminal=
bridge=
cleanup() {
  local status=$?
  if ((status)); then
    cat "$temp/peer.log" "$temp/terminal.log" >&2 2>/dev/null || :
  fi
  if [[ -n $terminal ]]; then kill "$terminal" 2>/dev/null || :; fi
  if [[ -n $bridge ]]; then kill "$bridge" 2>/dev/null || :; fi
  rm -rf -- "$temp"
}
trap cleanup EXIT
export XDG_CONFIG_HOME="$temp/config" GSETTINGS_BACKEND=memory NO_AT_BRIDGE=1
mkdir -p "$temp/incoming" "$temp/remote" "$temp/home"
socat PTY,raw,echo=0,link="$temp/device" PTY,raw,echo=0,link="$temp/peer" &
bridge=$!
until [[ -c $temp/peer ]]; do kill -0 "$bridge"; sleep .05; done
exec 3<>"$temp/peer"
cat >"$temp/serial.ini" <<PROFILE
[general]
type=serial
[serial]
device=$temp/device
device_match_mode=path
baudrate=115200
bits=8
parity=n
stop_bit=1
flow_control=none
carrier_detect=ignore
[transfer]
base_path=$temp/incoming
zmodem_autostart=true
PROFILE
HOME="$temp/home" "$binary" -c "$temp/serial.ini" 2>"$temp/terminal.log" &
terminal=$!
window=$(timeout 15 xdotool search --sync --onlyvisible --name '^elder-terms$' |head -1)
xdotool windowfocus --sync "$window"
printf '\033]2;auto-zmodem-ready\007' >&3
timeout 15 xdotool search --sync --onlyvisible --name '^auto-zmodem-ready$' >/dev/null
printf 'automatic receive\n' >"$temp/remote/sample.txt"
cd "$temp/remote"
timeout 30 sz -b -q sample.txt <&3 >&3 2>"$temp/peer.log"
cmp sample.txt "$temp/incoming/sample.txt"
xdotool windowfocus --sync "$window"
xdotool key ctrl+shift+w
wait "$terminal"
terminal=
