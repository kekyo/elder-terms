#!/bin/bash
# Verify the X11 shortcut both without a tray and with a private XEmbed host.
set -eu

binary=$1
temp=$(mktemp -d)
app=
other=
cleanup() {
  if [[ -n $app ]]; then kill "$app" 2>/dev/null || true; fi
  if [[ -n $other ]]; then kill "$other" 2>/dev/null || true; fi
  if [[ -n $app ]]; then wait "$app" 2>/dev/null || true; fi
  if [[ -n $other ]]; then wait "$other" 2>/dev/null || true; fi
  rm -rf -- "$temp"
}
trap cleanup EXIT

cat > "$temp/global.ini" <<'INI'
[general]
startup_mode=tray
open_application=ctrl+alt+t
INI
"$binary" --launcher "$temp" > "$temp/launcher.log" 2>&1 &
app=$!
xmessage -name elder-terms-desktop-probe other > "$temp/other.log" 2>&1 &
other=$!
launcher=$(timeout 15 xdotool search --sync --onlyvisible --name 'New connection - elder-terms' | head -1)
other_window=$(timeout 15 xdotool search --sync --onlyvisible --name elder-terms-desktop-probe | head -1)
xdotool windowfocus --sync "$other_window"
[[ $(xdotool getwindowfocus) == "$other_window" ]]
xdotool key ctrl+alt+t

for attempt in {1..50}; do
  if [[ $(xdotool getwindowfocus) == "$launcher" ]]; then break; fi
  sleep 0.1
done
if [[ $(xdotool getwindowfocus) != "$launcher" ]]; then
  cat "$temp/launcher.log" >&2
  echo 'X11 launcher hotkey did not focus the launcher' >&2
  exit 1
fi
xdotool key ctrl+q
wait "$app"
app=
if ! command -v stalonetray >/dev/null; then exit 0; fi
kill "$other"
wait "$other" || :
stalonetray --config /dev/null --geometry 1x1+1000+0 --icon-size 32 > "$temp/tray.log" 2>&1 &
other=$!
tray=$(timeout 5 xdotool search --sync --onlyvisible --name '^stalonetray$' | head -1)
"$binary" --launcher "$temp" >> "$temp/launcher.log" 2>&1 &
app=$!
timeout 5 xdotool search --sync --onlyvisible --all --pid "$app" --name '^wx-terminal$' >/dev/null
if xdotool search --onlyvisible --name 'New connection - elder-terms'; then
  echo 'Tray startup unexpectedly showed the launcher' >&2
  exit 1
fi
xdotool mousemove --window "$tray" 16 16 click 1
launcher=$(timeout 5 xdotool search --sync --onlyvisible --name 'New connection - elder-terms' | head -1)
xdotool windowfocus --sync "$launcher" key ctrl+q
wait "$app"
app=
