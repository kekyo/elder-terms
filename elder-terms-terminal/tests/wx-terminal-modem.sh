#!/bin/bash
# Run a real lrzsz peer on the opposite side of a private serial link.
set -euo pipefail
binary=$(realpath "$1")
temp=$(mktemp -d)
terminal=
bridge=
peer=
prefix=
cleanup() {
  local status=$?
  if ((status)); then
    xdotool search --onlyvisible --name '.*' getwindowname %@ 2>/dev/null |tail -7 >&2 || :
    tail -c 420 "$temp/peer.log" >&2 || :
    tail -c 420 "$temp/terminal.log" >&2 || :
  fi
  if [[ -n $peer ]]; then kill "$peer" 2>/dev/null || :; fi
  if [[ -n $terminal ]]; then kill "$terminal" 2>/dev/null || :; fi
  if [[ -n $bridge ]]; then kill "$bridge" 2>/dev/null || :; fi
  if [[ $prefix == Z: ]]; then wineserver -k || :; wineserver -w || :; fi
  rm -rf "$temp"
}
trap cleanup EXIT
socat PTY,raw,echo=0,link="$temp/device" PTY,raw,echo=0,link="$temp/peer" &
bridge=$!
until [[ -c $temp/peer ]]; do kill -0 "$bridge"; sleep .05; done
exec 3<>"$temp/peer"
mkdir "$temp/files" "$temp/home" "$temp/remote"
device=$temp/device
launch=(env "HOME=$temp/home" NO_AT_BRIDGE=1 "$binary")
if [[ $binary == *.exe ]]; then
  export WINEPREFIX="$temp/wine" WINEARCH=win64 WINEDEBUG=-all
  prefix=Z:
  wineboot --init
  wineserver -w
  wine reg add 'HKLM\Software\Wine\Ports' /v COM77 /t REG_SZ /d "$temp/device" /f
  wineserver -w
  device=COM77
  launch=(wine "$binary")
fi
cat > "$temp/serial.ini" <<PROFILE
[general]
type=serial
[serial]
device=$device
device_match_mode=path
baudrate=115200
bits=8
parity=n
stop_bit=1
flow_control=none
carrier_detect=ignore
PROFILE
"${launch[@]}" -c "$prefix$temp/serial.ini" 2>"$temp/terminal.log" &
terminal=$!
focus_window() {
  local window
  echo "Waiting for $1"
  window=$(timeout "${2:-15}" bash -c 'until xdotool search --onlyvisible --name "^$1$" 2>/dev/null; do sleep 0.05; done' _ "$1" |head -1)
  xdotool windowfocus --sync "$window"
}
focus_window elder-terms
printf '\033]2;modem-ready\007' >&3
focus_window modem-ready
# XMODEM does not communicate the file length, so use whole blocks.
head -c 16384 /dev/urandom >"$temp/files/sample.bin"
open_transfer() {
  local i
  xdotool key ctrl+shift+m
  focus_window 'Modem transfer'
  xdotool type --clearmodifiers "$prefix$1"
  xdotool key Tab Home
  for ((i=0; i<$2; ++i)); do xdotool key Down; done
  xdotool key Tab Tab space
  if [[ ${4:-wait} == wait ]]; then focus_window "${3:-Transferring}"; fi
}
check_input() {
  xdotool key Escape
  printf '\033]2;ready-%s\007' "$1" >&3
  focus_window "ready-$1"
  xdotool type --clearmodifiers "resumed$1"
  xdotool key Return
  # A canceled ZMODEM handshake can leave a CR-terminated header on this wire.
  while IFS= read -r -t 10 -d $'\r' response <&3; do
    if [[ $response == *"resumed$1" ]]; then return; fi
  done
  return 1
}
cd "$temp/remote"
for i in 0 1 2; do
  protocol=(x y z)
  receiver=(rx rb rz)
  sender=(sx sb sz)
  echo "Checking ${protocol[$i]}modem"
  open_transfer "$temp/files/sample.bin" "$i" Transferring no-wait
  args=()
  if [[ $i == 0 ]]; then args=(sample.bin); fi
  "${receiver[$i]}" -b -q "${args[@]}" <&3 >&3 2>"$temp/peer.log" &
  peer=$!
  focus_window 'Transfer complete' 40
  wait "$peer"
  peer=
  cmp sample.bin "$temp/files/sample.bin"
  check_input "sent$i"
  mkdir "$temp/incoming$i"
  open_transfer "$temp/incoming$i" "$((3+i))" Transferring no-wait
  "${sender[$i]}" -b -q sample.bin <&3 >&3 2>"$temp/peer.log" &
  peer=$!
  focus_window 'Transfer complete' 40
  wait "$peer"
  peer=
  target=sample.bin
  if [[ $i == 0 ]]; then target=received.bin; fi
  cmp sample.bin "$temp/incoming$i/$target"
  check_input "received$i"
  if [[ $i == 0 ]]; then
    printf 'do not overwrite' > "$temp/existing"
    cp "$temp/existing" "$temp/incoming$i/$target"
    open_transfer "$temp/incoming$i" 3 'Transfer failed'
    cmp "$temp/existing" "$temp/incoming$i/$target"
    check_input collision
  fi
  rm sample.bin
  open_transfer "$temp/files/sample.bin" "$i"
  xdotool key Escape
  focus_window 'Transfer canceled'
  check_input "canceled$i"
done
xdotool key ctrl+shift+w
wait "$terminal"
terminal=
