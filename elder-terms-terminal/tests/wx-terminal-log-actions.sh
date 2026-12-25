#!/bin/bash
# Toggle logging without reconnecting and surface a failing macro command.
set -euo pipefail
dir=$(mktemp -d)
pid=
trap 'if [[ -n $pid ]]; then kill "$pid" 2>/dev/null || :; fi; cat "$dir/log" >&2; rm -rf "$dir"' EXIT
export NO_AT_BRIDGE=1 GDK_BACKEND=x11 GTK_THEME=Adwaita XDG_CONFIG_HOME="$dir" LC_ALL=C.UTF-8
mkdir -p "$dir/gtk-3.0"
printf '[Settings]\ngtk-decoration-layout=:minimize,maximize,close\n' >"$dir/gtk-3.0/settings.ini"
cat >"$dir/peer" <<'PEER'
#!/bin/bash
stty raw -echo
printf '\033]2;log-peer\007'
while IFS= read -r -n1 key; do
  case "$key" in
    a) printf 'DURING-LOG\r\n\033]2;logged-peer\007' ;;
    b) printf 'AFTER-LOG\r\nFAILCOMMAND\r\n' ;;
    q) exit ;;
  esac
done
PEER
chmod +x "$dir/peer"
cat >"$dir/Saved.ini" <<INI
[general]
type=local
[local]
command_line=$dir/peer
[log]
enabled=false
base_directory=$dir
file_name_format=output.log
mode=raw
[macro.test]
regex=^FAILCOMMAND$
command=elder-terms-command-that-does-not-exist
INI
"$1" -c "$dir/Saved.ini" >"$dir/log" 2>&1 &
pid=$!
find_window() { timeout 6 xdotool search --sync --onlyvisible --all --pid "$pid" --name "$1" | head -1; }
window=$(find_window 'log-peer')
eval "$(xdotool getwindowgeometry --shell "$window")"
toggle() {
  xdotool windowfocus --sync "$window" mousemove --window "$window" "$((WIDTH-155))" 25 click 1
  xdotool key l
}
toggle
xdotool key a
find_window 'logged-peer' >/dev/null
toggle
xdotool key b
dialog=$(find_window 'Macro command failed')
xdotool windowfocus --sync "$dialog" key Return
xdotool windowfocus --sync "$window" key q
wait "$pid"
pid=
grep -q DURING-LOG "$dir/output.log"
! grep -q AFTER-LOG "$dir/output.log"
grep -qx enabled=false "$dir/Saved.ini"
