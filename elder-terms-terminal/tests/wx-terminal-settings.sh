#!/bin/bash
# Apply, cancel and save from the same running shell without restarting the PTY.
set -euo pipefail
dir=$(mktemp -d)
pid=
trap 'if [[ -n $pid ]]; then kill "$pid" 2>/dev/null || :; fi; cat "$dir/log" >&2; rm -rf "$dir"' EXIT
export NO_AT_BRIDGE=1 GDK_BACKEND=x11 XDG_CONFIG_HOME="$dir" LC_ALL=C.UTF-8
cat >"$dir/peer" <<'PEER'
#!/bin/bash
echo started >>"$XDG_CONFIG_HOME/starts"
printf '\033]2;settings-peer\007'
read -r reply
echo "$reply" >"$XDG_CONFIG_HOME/input"
PEER
chmod +x "$dir/peer"
printf '[general]\ntype=local\n[local]\ncommand_line=%s/peer\n' "$dir" >"$dir/live.ini"
"$1" -c "$dir/live.ini" >"$dir/log" 2>&1 &
pid=$!
find_window() { timeout 5 xdotool search --sync --onlyvisible --all --pid "$pid" --name "$1" | head -1; }
terminal=$(find_window settings-peer)
icon() { xprop -id "$terminal" -f _NET_WM_ICON 32c _NET_WM_ICON | cksum; }
open_settings() {
  xdotool windowfocus --sync "$terminal" key ctrl+comma
  editor=$(find_window 'Connection settings')
}
choose_icon() {
  xdotool windowfocus --sync "$editor" key ctrl+i
  picker=$(find_window '^Choose icon$')
  xdotool windowfocus --sync "$picker" type "$1"
  xdotool key Return
  find_window '^\* Connection settings' >/dev/null
}
original=$(icon)
open_settings
choose_icon material:white:action/home
xdotool windowfocus --sync "$editor" key alt+a
for n in {1..50}; do [[ $(icon) != "$original" ]] && break; sleep .05; done
applied=$(icon)
[[ $applied != "$original" ]]
! grep '^icon=' "$dir/live.ini"
choose_icon material:action/home
xdotool windowfocus --sync "$editor" key Escape
open_settings
[[ $(icon) == "$applied" ]]
xdotool windowfocus --sync "$editor" key ctrl+s
for n in {1..50}; do grep -q '^icon=' "$dir/live.ini" && break; sleep .05; done
grep -Fx 'icon=material:white:action/home' "$dir/live.ini"
xdotool windowfocus --sync "$terminal" type alive
xdotool key Return
wait "$pid"
pid=
grep -Fx alive "$dir/input"
[[ $(wc -l < "$dir/starts") == 1 ]]
