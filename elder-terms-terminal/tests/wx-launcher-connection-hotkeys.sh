#!/bin/bash
# Saved connection shortcuts launch the selected profile and follow an edit.
set -eu
binary=$1
temp=$(mktemp -d)
app=
cleanup() {
  if [[ -n $app ]]; then kill "$app" 2>/dev/null || true; wait "$app" 2>/dev/null || true; fi
  rm -rf -- "$temp"
}
trap cleanup EXIT
export XDG_RUNTIME_DIR="$temp/runtime"
mkdir -m 700 "$XDG_RUNTIME_DIR" "$temp/connections"
cat > "$temp/global.ini" <<'INI'
[general]
open_application=ctrl+alt+t
INI
cat > "$temp/peer" <<'PEER'
#!/bin/bash
printf 'opened\n' >> "${0%/*}/launches"
printf '\033]2;connection-hotkey-opened\007'
read -r line
PEER
chmod +x "$temp/peer"
printf '[general]\nname=Shortcut\ntype=local\nopen_connection=ctrl+alt+y\n[local]\ncommand_line=%s/peer\n' "$temp" > "$temp/connections/Shortcut.ini"
"$binary" --launcher "$temp" > "$temp/launcher.log" 2>&1 &
app=$!
launcher=$(timeout 15 xdotool search --sync --onlyvisible --all --pid "$app" --name ' - elder-terms$' | head -1)
xdotool key ctrl+alt+y
if ! timeout 8 xdotool search --sync --onlyvisible --name '^connection-hotkey-opened$' >/dev/null; then
  cat "$temp/launcher.log" >&2
  echo 'Saved connection global shortcut did not open its profile' >&2
  exit 1
fi
close_session() {
  local frame
  frame=$(timeout 5 xdotool search --sync --onlyvisible --name '^connection-hotkey-opened$' | head -1)
  # With no window manager, windowclose destroys the X surface directly.
  xdotool windowfocus --sync "$frame" key ctrl+shift+w
  timeout 5 bash -c 'while xdotool search --onlyvisible --name "^connection-hotkey-opened$" >/dev/null; do sleep .05; done'
}
close_session
sed -i 's/open_connection=ctrl+alt+y/open_connection=ctrl+alt+u/' "$temp/connections/Shortcut.ini"
xdotool windowfocus --sync "$launcher"
xdotool key ctrl+r
sleep 0.4
xdotool key ctrl+alt+y
sleep 0.5
[[ $(wc -l < "$temp/launches") == 1 ]] || {
  echo 'Old shortcut remained registered after reload' >&2
  exit 1
}
xdotool key ctrl+alt+u
for attempt in {1..40}; do
  if [[ $(wc -l < "$temp/launches") == 2 ]]; then break; fi
  sleep 0.1
done
if [[ $(wc -l < "$temp/launches") != 2 ]]; then
  cat "$temp/launcher.log" >&2
  echo 'Updated shortcut was not registered after reload' >&2
  exit 1
fi
close_session
cat > "$temp/peer-new" <<'PEER'
#!/bin/bash
printf 'opened\n' >> "${0%/*}/new-launches"
printf '\033]2;new-connection-hotkey-opened\007'
read -r line
PEER
chmod +x "$temp/peer-new"
printf '[general]\nname=Fresh\ntype=local\nopen_connection=ctrl+alt+i\n[local]\ncommand_line=%s/peer-new\n' "$temp" > "$temp/connections/Fresh.ini"
printf '[general]\nname=Zed\ntype=local\nopen_connection=ctrl+alt+u\n[local]\ncommand_line=%s/peer-new\n' "$temp" > "$temp/connections/Zed.ini"
xdotool windowfocus --sync "$launcher"
xdotool key ctrl+r
sleep 0.4
xdotool key ctrl+alt+u
for attempt in {1..40}; do
  if [[ $(wc -l < "$temp/launches") == 3 ]]; then break; fi
  sleep 0.1
done
[[ $(wc -l < "$temp/launches") == 3 && ! -e "$temp/new-launches" ]] || {
  cat "$temp/launcher.log" >&2
  echo 'Duplicate shortcut did not retain the first connection' >&2
  exit 1
}
xdotool key ctrl+alt+i
for attempt in {1..40}; do
  if [[ -e "$temp/new-launches" ]]; then exit 0; fi
  sleep 0.1
done
cat "$temp/launcher.log" >&2
echo 'Newly saved connection shortcut was not registered' >&2
exit 1
