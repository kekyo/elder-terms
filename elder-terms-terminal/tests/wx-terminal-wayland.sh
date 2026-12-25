#!/bin/bash
# Run on an isolated Xvfb. The two Weston outputs are adjacent X11 windows.
set -eu
temp=$(mktemp -d)
cleanup() {
  local result=$?
  for pid in "${app:-}" "${weston:-}"; do
    if [[ -n $pid ]]; then kill "$pid" 2>/dev/null || :; wait "$pid" || :; fi
  done
  if ((result)) && [[ ${KEEP_WAYLAND_TEST_LOGS:-0} == 1 ]]; then
    echo "Wayland test logs: $temp" >&2
  else
    rm -rf -- "$temp"
  fi
}
trap cleanup EXIT
export XDG_RUNTIME_DIR="$temp" XDG_CONFIG_HOME="$temp/config" XDG_DATA_HOME="$temp/data"
export GIO_USE_VFS=local GSETTINGS_BACKEND=memory NO_AT_BRIDGE=1
export DBUS_SESSION_BUS_ADDRESS="unix:path=$temp/no-bus" GTK_USE_PORTAL=0
cat > "$temp/weston.ini" <<'CONFIG'
[shell]
panel-position=none
locking=false
[output]
name=X1
mode=1280x810
scale=1
[output]
name=X2
mode=980x700
scale=2
CONFIG
weston --backend=x11 --renderer=pixman --config="$temp/weston.ini" \
  --socket=probe --output-count=2 --idle-time=0 > "$temp/log" 2>&1 &
weston=$!
until grep -q 'Output .*X2.*enabled' "$temp/log"; do
  kill -0 "$weston" || { cat "$temp/log"; exit 1; }
  sleep .05
done
left=$(xwininfo -root -tree | awk '/Weston Compositor - X1/{print $1}')
right=$(xwininfo -root -tree | awk '/Weston Compositor - X2/{print $1}')
xdotool windowmove "$left" 0 0 windowmove "$right" 1280 0 mousemove 300 280 click 1
export SHELL="$temp/shell" OUTPUT="$temp/input"
cat > "$SHELL" <<'SHELL'
#!/bin/bash
printf '\033]2;wayland-ready\007'
while read -r line; do printf '%s %s\n' "$$" "$line" >> "$OUTPUT"; done
SHELL
chmod +x "$SHELL"
WAYLAND_DEBUG=client WAYLAND_DISPLAY=probe GDK_BACKEND=wayland GDK_GL=disable \
  "$1" 2>"$temp/events" &
app=$!

await_event() {
  until grep -Eq "$1" "$temp/events"; do
    kill -0 "$app" || { tail -20 "$temp/events"; exit 1; }
    sleep .05
  done
}

send_line() {
  xdotool type "$1"
  xdotool key Return
  for _ in {1..100}; do
    if [[ -f $OUTPUT ]] && grep -q " $1$" "$OUTPUT"; then return; fi
    kill -0 "$app"
    sleep .1
  done
  echo "Terminal input did not reach the Wayland frame: $1" >&2
  return 1
}

drag() {
  xdotool mousemove "$1" "$2" keydown Super_L mousedown 1
  for x in $(seq "$1" 30 "$3"); do
    xdotool mousemove "$x" "$2"
    sleep .012
  done
  xdotool mouseup 1 keyup Super_L
}

await_event 'wl_keyboard@.*enter'
await_event 'set_title\("wayland-ready"\)'
surface=$(sed -nE 's/.*get_xdg_surface\(.*(wl_surface@[0-9]+)\).*/\1/p' "$temp/events" | head -1)
[[ -n $surface ]]
await_event "$surface.set_buffer_scale\(1\)"
send_line before
# The X11 pointer grab ends at the first output's edge. Grab the part of
# the frame that is now on the second output and finish moving it there.
drag 390 320 2250
await_event "$surface.set_buffer_scale\(2\)"
drag 1610 410 2170
await_event "$surface.leave\(wl_output"
send_line scaled
# The frame was dragged to the second Weston output. Open its visible menu.
xdotool mousemove 2280 285 click 1
xdotool key Down Down Return
until [[ $(grep -c 'get_toplevel(' "$temp/events") -ge 2 ]]; do
  kill -0 "$app"
  sleep .05
done
next=$(sed -nE 's/.*get_xdg_surface\(.*(wl_surface@[0-9]+)\).*/\1/p' "$temp/events" | tail -1)
await_event "wl_keyboard@.*enter.*$next,"
send_line moved
xdotool key ctrl+shift+w
wait "$app"
app=
[[ $(cut -d' ' -f1 "$OUTPUT" | sort -u | wc -l) == 1 ]]
diff -u <(printf 'before\nscaled\nmoved\n') <(cut -d' ' -f2 "$OUTPUT")
