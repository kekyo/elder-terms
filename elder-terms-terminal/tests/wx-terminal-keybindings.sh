#!/bin/bash
# A profile chooses zoom keys, and unassigned function keys reach the PTY.
set -euo pipefail
scratch=$(mktemp -d)
app=
cleanup() {
  if [[ -n $app ]]; then kill "$app" 2>/dev/null || :; fi
  if [[ ${1:-0} != 0 ]]; then cat "$scratch/app.log" >&2; fi
  rm -rf -- "$scratch"
}
trap 'cleanup $?' EXIT
export NO_AT_BRIDGE=1 GDK_BACKEND=x11 GTK_THEME=Adwaita GDK_SCALE=1 GDK_DPI_SCALE=1
export XDG_CONFIG_HOME="$scratch/config" ELDER_KEY_OUT="$scratch"
mkdir -p "$XDG_CONFIG_HOME"
cat >"$scratch/peer" <<'PEER'
#!/bin/bash
stty raw -echo
printf '\033]2;keybinding-ready\007'
dd bs=1 count=10 of="$ELDER_KEY_OUT/keys" status=none
PEER
chmod +x "$scratch/peer"
cat >"$scratch/Key.ini" <<INI
[general]
type=local
auto_close=false
[local]
command_line=$scratch/peer
[terminal]
zoom_in_key=F8
zoom_out_key=
send_break_key=
INI
"$1" -c "$scratch/Key.ini" >"$scratch/app.log" 2>&1 & app=$!
window=$(timeout 8 xdotool search --sync --onlyvisible --name '^keybinding-ready$' | head -1)
xdotool windowfocus --sync "$window"
size() { xdotool getwindowgeometry --shell "$window" | awk -F= '/^WIDTH=/{w=$2}/^HEIGHT=/{print w,$2}'; }
read -r old_width old_height < <(size)
xdotool key F8
for attempt in {1..80}; do
  read -r width height < <(size)
  if (( width > old_width || height > old_height )); then break; fi
  if (( attempt == 80 )); then echo 'Configured zoom shortcut did not enlarge the terminal' >&2; exit 1; fi
  sleep .05
done
xdotool key F7
for attempt in {1..80}; do
  if [[ -f $scratch/keys && $(stat -c %s "$scratch/keys") -ge 5 ]]; then break; fi
  if (( attempt == 80 )); then echo 'Unassigned F7 did not reach the PTY' >&2; exit 1; fi
  sleep .05
done
xdotool key F6
for attempt in {1..80}; do
  if [[ -f $scratch/keys && $(stat -c %s "$scratch/keys") -ge 10 ]]; then break; fi
  if (( attempt == 80 )); then echo 'Unassigned F6 did not reach the PTY' >&2; exit 1; fi
  sleep .05
done
[[ $(od -An -tx1 "$scratch/keys" | tr -d ' \n') == 1b5b31387e1b5b31377e ]]
kill "$app"
wait "$app" || :
app=
