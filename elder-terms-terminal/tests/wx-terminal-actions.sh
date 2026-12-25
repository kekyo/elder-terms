#!/bin/bash
# Check the effects of the settings passed from the launcher to a live PTY.
set -euo pipefail
temp=$(mktemp -d)
export XDG_RUNTIME_DIR="$temp/runtime"
mkdir -m 700 "$XDG_RUNTIME_DIR"
app=
cleanup() {
  if [[ -n $app ]]; then kill "$app" 2>/dev/null || :; fi
  cat "$temp/stderr" >&2
  rm -rf -- "$temp"
}
trap cleanup EXIT
export NO_AT_BRIDGE=1 OUT="$temp" GTK_THEME=Adwaita GDK_BACKEND=x11 GDK_SCALE=1 GDK_DPI_SCALE=1
mkdir "$temp/connections"
cat >"$temp/peer" <<'PEER'
#!/bin/bash
set -eu
stty raw -echo
stty size > "$OUT/grid"
printf 'CHALLENGE TEST\r\n'
read -r reply
printf '%s\n' "$reply" > "$OUT/reply"
printf '\033[2J\033[H\033]8;;probe://item/17\033\\Open the test item\033]8;;\033\\\033]2;profile-link\007'
read -r -n1 key
printf 'END-OF-LOG\r\n'
PEER
cat > "$temp/open" <<'ACTION'
#!/bin/bash
printf '%s\n' "$@" > "$OUT/action"
ACTION
chmod +x "$temp"/{peer,open}
cat > "$temp/theme.ini" <<'THEME'
[theme.readable]
name=Readable
[theme.readable.terminal]
width=69
height=21
font_size_dip=20
THEME
cat > "$temp/connections/Profile.ini" <<INI
[general]
type=local
theme=readable
indicator_color=#ff0000
indicator_off_color=#0000ff
[local]
command_line=$temp/peer
[terminal]
height=19
padding_dip=0
[log]
enabled=true
base_directory=$temp
file_name_format=output.log
mode=raw
[transfer]
text_send_follow_return_code=false
[macro.reply]
regex=^CHALLENGE (?<value>[A-Z]+)$
send=ACK \${value}\\n
[hyperlink]
enabled=true
[hyperlink.probe]
regex=^probe://item/(?<item>[0-9]+)$
command=$temp/open
arguments=--item;\${item};two words;
INI
"$1" --launcher "$temp" 2>"$temp/stderr" &
app=$!
find_window() {
  timeout 7 xdotool search --sync --onlyvisible --all --pid "$app" --name "^$1$" | head -1
}
launcher=$(find_window 'Profile - elder-terms')
xdotool windowfocus --sync "$launcher" key F5
terminal=$(find_window profile-link) || { echo 'No reply from the configured macro' >&2; exit 1; }
grep -qx 'ACK TEST' "$temp/reply"
diff -u <(echo "19 69") "$temp/grid"
eval "$(xdotool getwindowgeometry --shell "$terminal")"
(( HEIGHT > 19 * 20 && WIDTH > 69 * 10 ))
# A quiet logging connection shows two active and two inactive lamps.
export MAGICK_THREAD_LIMIT=1
if command -v import >/dev/null; then
  for attempt in {1..16}; do
    import -window "$terminal" -crop "152x46+$((WIDTH-152))+$((HEIGHT-46))" "$temp/lamps.png"
    if node "$(dirname "$0")/wx-terminal-colors.mts" "$temp/lamps.png"; then break; fi
    if (( attempt == 16 )); then
      echo 'The status lamps did not reflect the configured colors and logging state' >&2
      exit 1
    fi
  done
fi
xdotool windowfocus --sync "$terminal" mousemove --window "$terminal" 48 58
xdotool keydown ctrl click 1 keyup ctrl
for attempt in {1..80}; do
  if [[ -s $temp/action ]]; then break; fi
  sleep .03
done
diff -u <(printf '%s\n' --item 17 'two words') "$temp/action"
xdotool key q
xdotool windowfocus --sync "$launcher" key ctrl+q
wait "$app"
app=
grep -q 'CHALLENGE TEST' "$temp/output.log"
grep -q 'END-OF-LOG' "$temp/output.log"
