#!/bin/bash
# Send a local file through the terminal's text transfer menu.
set -euo pipefail
binary=$(realpath "$1")
temp=$(mktemp -d)
app=
cleanup() {
  local status=$?
  if ((status)); then
    xdotool search --onlyvisible --name '.*' getwindowname %@ 2>/dev/null |tail -8 >&2 || :
    cat "$temp/log" >&2 || :
  fi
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
width=$(xdotool getwindowgeometry --shell "$window" |sed -n 's/^WIDTH=//p')
xdotool mousemove --window "$window" "$((width-195))" 26 click 1
xdotool key Home Return
chooser=$(timeout 10 xdotool search --sync --onlyvisible --name '^Select text file$' |head -1)
xdotool windowfocus --sync "$chooser"
xdotool key ctrl+l
xdotool type --clearmodifiers "$temp/source.txt"
xdotool key Return
timeout 15 xdotool search --sync --onlyvisible --name '^text-file-sent$' >/dev/null
grep -qx 'local-text-file' "$temp/result"
xdotool windowfocus --sync "$window"
xdotool key ctrl+shift+w
wait "$app"
app=
