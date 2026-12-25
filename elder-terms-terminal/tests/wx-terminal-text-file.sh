#!/bin/bash
# Send a local file through the terminal's text transfer menu.
set -euo pipefail
binary=$(realpath "$1")
temp=$(mktemp -d)
app=
sender=
cleanup() {
  local status=$?
  if ((status)); then
    xdotool search --onlyvisible --name '.*' getwindowname %@ 2>/dev/null |tail -8 >&2 || :
    cat "$temp/log" >&2 || :
  fi
  if [[ -n $sender ]]; then kill "$sender" 2>/dev/null || :; fi
  if [[ -n $app ]]; then kill "$app" 2>/dev/null || :; fi
  rm -rf -- "$temp"
}
trap cleanup EXIT
export XDG_CONFIG_HOME="$temp/config" GSETTINGS_BACKEND=memory NO_AT_BRIDGE=1
export SHELL="$temp/shell" OUTPUT="$temp/result"
cat > "$SHELL" <<'SHELL'
#!/bin/bash
printf '\033]2;text-file-ready\007'
read -r text
printf '%s\n' "$text" > "$OUTPUT"
printf '\033]2;text-file-sent\007'
read -r text || :
SHELL
chmod +x "$SHELL"
printf 'local-text-file\n' > "$temp/source.txt"
"$binary" >"$temp/log" 2>&1 &
app=$!
window=$(timeout 15 xdotool search --sync --onlyvisible --name '^text-file-ready$' |head -1)
xdotool windowfocus --sync "$window"
if [[ -n ${2:-} ]]; then
  "$2" "$temp/source.txt" >"$temp/source.log" 2>&1 &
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
  ' _ "$app"
  xdotool key Home Return
else
  width=$(xdotool getwindowgeometry --shell "$window" |sed -n 's/^WIDTH=//p')
  xdotool mousemove --window "$window" "$((width-195))" 26 click 1
  xdotool key Home Return
  chooser=$(timeout 10 xdotool search --sync --onlyvisible --name '^Select text file$' |head -1)
  xdotool windowfocus --sync "$chooser"
  xdotool key ctrl+l
  xdotool type --clearmodifiers "$temp/source.txt"
  xdotool key Return
fi
timeout 15 xdotool search --sync --onlyvisible --name '^text-file-sent$' >/dev/null
cmp "$temp/source.txt" "$temp/result"
xdotool windowfocus --sync "$window"
xdotool key ctrl+shift+w
wait "$app"
app=
