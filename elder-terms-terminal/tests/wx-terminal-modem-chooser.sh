#!/bin/bash
# Choose a batch in the native file picker and send both files with YMODEM.
set -euo pipefail
binary=$(realpath "$1")
temp=$(mktemp -d)
terminal=
bridge=
sender=
peer=
cleanup() {
  local status=$?
  if ((status)); then
    xdotool search --onlyvisible --name '.*' getwindowname %@ 2>/dev/null |tail -8 >&2 || :
    cat "$temp/peer.log" "$temp/terminal.log" >&2 2>/dev/null || :
  fi
  if [[ -n $sender ]]; then kill "$sender" 2>/dev/null || :; fi
  if [[ -n $peer ]]; then kill "$peer" 2>/dev/null || :; fi
  if [[ -n $terminal ]]; then kill "$terminal" 2>/dev/null || :; fi
  if [[ -n $bridge ]]; then kill "$bridge" 2>/dev/null || :; fi
  rm -rf -- "$temp"
}
trap cleanup EXIT
export XDG_CONFIG_HOME="$temp/config" GSETTINGS_BACKEND=memory NO_AT_BRIDGE=1
mkdir -p "$temp/source" "$temp/remote" "$temp/home"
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
base_path=$temp/source
PROFILE
head -c 1024 /dev/urandom >"$temp/source/first.bin"
head -c 2048 /dev/urandom >"$temp/source/second.bin"
HOME="$temp/home" "$binary" -c "$temp/serial.ini" 2>"$temp/terminal.log" &
terminal=$!
window=$(timeout 15 xdotool search --sync --onlyvisible --name '^elder-terms$' |head -1)
xdotool windowfocus --sync "$window"
printf '\033]2;batch-ready\007' >&3
window=$(timeout 15 xdotool search --sync --onlyvisible --name '^batch-ready$' |head -1)
xdotool windowfocus --sync "$window"
if [[ ${2:-} == --drop ]]; then
  "$3" "$temp/source/first.bin" "$temp/source/second.bin" >"$temp/source.log" 2>&1 &
  sender=$!
  source_window=$(timeout 6 xdotool search --sync --onlyvisible --name '^Drag a text file$'|head -1)
  xdotool windowmove "$source_window" 870 150
  xdotool mousemove --window "$source_window" 120 80 mousedown 1
  for step in {1..22}; do
    xdotool mousemove "$((990-step*31))" 230
    sleep .025
  done
  xdotool mouseup 1
  # The source supplies the file asynchronously. Wait for the destination
  # menu to take the keyboard before choosing the send method.
  timeout 5 bash -c '
    while :; do
      for id in $(xdotool search --onlyvisible --pid "$1"); do
        if xprop -id "$id" _NET_WM_WINDOW_TYPE 2>/dev/null | grep -q POPUP_MENU; then exit 0; fi
      done
      sleep .05
    done
  ' _ "$terminal"
  xdotool key End Up Return
  timeout 6 xdotool search --sync --onlyvisible --name '^Transferring$' >/dev/null
else
  if [[ ${2:-} == --menu ]]; then
    width=$(xdotool getwindowgeometry --shell "$window"|sed -n 's/^WIDTH=//p')
    xdotool mousemove --window "$window" "$((width-195))" 26 click 1
    xdotool key Home Down Down Return
  else
    xdotool key ctrl+shift+m
    dialog=$(timeout 15 xdotool search --sync --onlyvisible --name '^Modem transfer$' |head -1)
    xdotool windowfocus --sync "$dialog"
    xdotool key Tab Down Tab space
  fi
  chooser=$(timeout 10 xdotool search --sync --onlyvisible --name '^Select files to send$' |head -1)
  xdotool windowfocus --sync "$chooser"
  xdotool key ctrl+a
  xdotool key alt+o
  timeout 10 bash -c 'while xdotool search --onlyvisible --name "^Select files to send$" >/dev/null 2>&1; do sleep .05; done'
  if [[ ${2:-} != --menu ]]; then
    xdotool windowfocus --sync "$dialog"
    xdotool mousemove --window "$dialog" 315 205 click 1
  fi
fi
cd "$temp/remote"
rb -b -q <&3 >&3 2>"$temp/peer.log" &
peer=$!
timeout 15 xdotool search --sync --onlyvisible --name '^Transfer complete$' >/dev/null
wait "$peer"
peer=
cmp first.bin "$temp/source/first.bin"
cmp second.bin "$temp/source/second.bin"
xdotool key Escape
xdotool windowfocus --sync "$window"
xdotool key ctrl+shift+w
wait "$terminal"
terminal=
