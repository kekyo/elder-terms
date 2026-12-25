#!/usr/bin/env bash
# Verify the wx launcher connection list through its public desktop controls.
set -euo pipefail

: "${DISPLAY:?Run this test inside xvfb-run}"

binary=$(realpath "${1:?wx-terminal binary is required}")
scratch=$(mktemp -d)
export XDG_RUNTIME_DIR="$scratch/runtime"
mkdir -m 700 "$XDG_RUNTIME_DIR"
launcher_pid=
cleanup() {
  if [[ -n $launcher_pid ]]; then
    kill "$launcher_pid" 2>/dev/null || true
    wait "$launcher_pid" 2>/dev/null || true
  fi
  rm -rf "$scratch"
}
trap cleanup EXIT

wait_file() {
  local path=$1
  for ((attempt=0; attempt<80; attempt++)); do
    if [[ -f $path ]]; then return 0; fi
    sleep .1
  done
  echo "Missing profile: $path" >&2
  find "$scratch" -type f -print >&2
  xdotool search --onlyvisible --name . getwindowname %@ >&2 || true
  cat "$scratch/launcher.log" >&2
  return 1
}

wait_window() {
  local title=$1
  for ((attempt=0; attempt<80; attempt++)); do
    local id
    id=$(xdotool search --onlyvisible --name "$title" 2>/dev/null | head -1 || true)
    if [[ -n $id ]]; then printf '%s\n' "$id"; return 0; fi
    sleep .1
  done
  echo "Missing window: $title" >&2
  return 1
}

export LC_ALL=C.UTF-8 GDK_BACKEND=x11 NO_AT_BRIDGE=1
local_file="$scratch/connections/Local terminal.ini"
printf '[general]\nnew_window=Local terminal\n' >"$scratch/global.ini"
"$binary" --launcher "$scratch" >"$scratch/launcher.log" 2>&1 &
launcher_pid=$!
wait_file "$local_file"
window=$(wait_window 'elder-terms$')
xdotool windowfocus --sync "$window" mousemove --window "$window" 90 48 click 1 key F2
rename_window=$(wait_window 'Rename connection')
sleep .2
xdotool windowfocus --sync "$rename_window" key ctrl+a
xdotool type --clearmodifiers 'Renamed terminal'
xdotool key Return
renamed="$scratch/connections/Renamed terminal.ini"
wait_file "$renamed"
if [[ -e $local_file ]]; then
  echo 'Old profile remained after F2 rename' >&2
  exit 1
fi

wait_window '^Renamed terminal - elder-terms$' >/dev/null
grep -Fx 'new_window=Renamed terminal' "$scratch/global.ini"
# A clean editor must observe the external edit before duplicating the profile.
printf '\n[local]\nterminal_type=\n' >> "$renamed"
wait_window '^Invalid settings - elder-terms$' >/dev/null
sed -i 's/terminal_type=/terminal_type=vt100/' "$renamed"
wait_window '^Renamed terminal - elder-terms$' >/dev/null
xdotool windowfocus --sync "$window" mousemove --window "$window" 90 48 click 3
xdotool mousemove 130 125 click 1
copy="$scratch/connections/Renamed terminal (2).ini"
wait_file "$copy"
grep -Fx 'terminal_type=vt100' "$copy"
# Removing the selected row should select the remaining one.
rm "$copy"
wait_window '^Renamed terminal - elder-terms$' >/dev/null
xdotool windowfocus --sync "$window" key ctrl+3 ctrl+a
xdotool type vt220
wait_window '^\* Renamed terminal - elder-terms$' >/dev/null
sed -i 's/vt100/xterm/' "$renamed"
conflict=$(wait_window 'Connection changed outside elder-terms')
xdotool windowfocus --sync "$conflict" key Escape
xdotool windowfocus --sync "$window" key ctrl+s
overwrite=$(wait_window 'Overwrite externally changed connection')
xdotool windowfocus --sync "$overwrite" key Escape
grep -Fx 'terminal_type=xterm' "$renamed"
wait_window '^\* Renamed terminal - elder-terms$' >/dev/null
echo 'wx connection list desktop operations passed'
