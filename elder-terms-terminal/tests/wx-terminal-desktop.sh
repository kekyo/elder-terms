#!/bin/bash
# Verify the X11 shortcut both without a tray and with a private XEmbed host.
set -eu

binary=$1
temp=$(mktemp -d)
export XDG_RUNTIME_DIR="$temp/runtime"
mkdir -m 700 "$XDG_RUNTIME_DIR"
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
launcher=$(timeout 15 xdotool search --sync --onlyvisible --all --pid "$app" --name ' - elder-terms$' | head -1)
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
  echo "Expected focus $launcher; actual $(xdotool getwindowfocus) ($(xdotool getwindowfocus getwindowname))" >&2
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
if xdotool search --onlyvisible --all --pid "$app" --name ' - elder-terms$'; then
  echo 'Tray startup unexpectedly showed the launcher' >&2
  exit 1
fi
xdotool mousemove --window "$tray" 16 16 click 1
launcher=$(timeout 5 xdotool search --sync --onlyvisible --all --pid "$app" --name ' - elder-terms$' | head -1)
# Build the tray list on demand, including profiles saved by another process.
mkdir -p "$temp/connections"
cat > "$temp/tray-shell" <<'PEER'
#!/bin/bash
printf '\033]2;tray-session\007'
read -r line
printf "\033]2;tray-%s\007" "$line"
read -r line
PEER
chmod +x "$temp/tray-shell"
printf '[general]\ntype=local\n[local]\ncommand_line=%s/tray-shell\n' "$temp" > "$temp/connections/Tray.ini"
tray_select() {
  xdotool mousemove --window "$tray" 16 16 click 3
  xdotool key Home "$@"
}
tray_select Down Right Return
terminal=$(timeout 5 xdotool search --sync --onlyvisible --name '^tray-session$' | head -1)
if [[ -z $terminal ]]; then
  echo 'The tray could not start a saved local connection' >&2
  cat "$temp/launcher.log" >&2
  exit 1
fi
xdotool windowfocus --sync "$launcher"
tray_select Down Down Right Return
for attempt in {1..50}; do
  if [[ $(xdotool getwindowfocus) == "$terminal" ]]; then break; fi
  sleep .05
done
[[ $(xdotool getwindowfocus) == "$terminal" ]]
xdotool type focused
xdotool key Return
timeout 5 xdotool search --sync --onlyvisible --name "^tray-focused$" >/dev/null
xdotool key Return
tray_select Down Down Down Return
settings=$(timeout 5 xdotool search --sync --onlyvisible --name "^Application settings$" | head -1)
xdotool windowfocus --sync "$settings"
xdotool key Escape
timeout 5 bash -c 'while xdotool search --onlyvisible --name "^Application settings$" >/dev/null; do sleep .03; done'
tray_select Down Down Down Down Return
about=$(timeout 5 xdotool search --sync --onlyvisible --name "^About elder-terms$" | head -1)
xdotool windowfocus --sync "$about" key Return
timeout 5 bash -c 'while xdotool search --onlyvisible --name "^About elder-terms$" >/dev/null; do sleep .03; done'
tray_select End Return
wait "$app"
app=
