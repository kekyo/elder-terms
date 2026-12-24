#!/bin/bash
# Exercise the actual Win32 COM API with two isolated pseudo-terminals.
set -eu
binary=$1
temp=$(mktemp -d)
export WINEPREFIX="$temp/wine" WINEARCH=win64 WINEDEBUG=-all
cleanup() {
  if [[ -n ${pid:-} ]]; then
    kill "$pid" 2>/dev/null || :
    wineserver -k || :
  fi
  if [[ -n ${bridge:-} ]]; then kill "$bridge" 2>/dev/null || :; fi
  if [[ -d $WINEPREFIX ]]; then wineserver -w || :; fi
  rm -rf -- "$temp"
}
trap cleanup EXIT
attach() {
  socat PTY,raw,echo=0,link="$temp/device" PTY,raw,echo=0,link="$temp/peer" &
  bridge=$!
  until [[ -c $temp/peer ]]; do kill -0 "$bridge"; sleep .05; done
  exec 3<>"$temp/peer"
}
attach
wineboot --init
wineserver -w
wine reg add 'HKLM\Software\Wine\Ports' /v COM77 /t REG_SZ /d "$temp/device" /f
wineserver -w
if [[ $# -gt 1 ]]; then ELDER_TERMS_TEST_COM_PORT=COM77 wine "$2"; fi
if [[ $# -gt 2 ]]; then ELDER_TERMS_TEST_COM_PORT=COM77 wine "$3"; fi
cat > "$temp/serial.ini" <<'PROFILE'
[general]
type=serial
[serial]
device=COM77
baudrate=115200
bits=8
parity=n
stop_bit=1
flow_control=none
PROFILE
wine "$binary" -c "Z:$temp/serial.ini" &
pid=$!
wait_title() {
  for _ in {1..200}; do
    if window=$(xdotool search --onlyvisible --name "^$1$" 2>/dev/null); then
      xdotool windowfocus --sync "$window"
      return
    fi
    kill -0 "$pid"
    sleep .05
  done
  exit 1
}
wait_title elder-terms
for stage in before after reconnected; do
  printf '\033]2;serial-%s\007' "$stage" >&3
  wait_title "serial-$stage"
  xdotool type "$stage"
  xdotool key Return
  IFS= read -r -t 10 -d $'\r' input <&3
  [[ $input == "$stage" ]]
  if [[ $stage == before ]]; then
    coproc ORIGINAL { xprop -spy -id "$window" WM_NAME; }
    original_pid=$ORIGINAL_PID
    read -r _ <&"${ORIGINAL[0]}"
    xdotool key F6
    wait "$original_pid"
    wait_title serial-before
  elif [[ $stage == after ]]; then
    exec 3>&-
    kill "$bridge"
    wait "$bridge" || :
    bridge=
    wait_title 'Disconnected - elder-terms'
    attach
    xdotool key ctrl+shift+r
    wait_title elder-terms
  fi
done
xdotool key ctrl+shift+w
wait "$pid"
pid=
