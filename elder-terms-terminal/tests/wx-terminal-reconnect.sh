#!/bin/bash
# A finished local process must retain scrollback until closed or reconnected.
set -euo pipefail
export NO_AT_BRIDGE=1 GDK_BACKEND=x11 XDG_CONFIG_HOME=$(mktemp -d)
dir=$XDG_CONFIG_HOME
pid=
trap 'if [[ -n $pid ]]; then kill "$pid" 2>/dev/null || :; fi; cat "$dir/log" >&2; rm -rf "$dir"' EXIT
cat > "$dir/peer" <<'PEER'
#!/bin/bash
if [[ -f $XDG_CONFIG_HOME/first ]]; then
  printf '\033]2;reconnected-peer\007'
  read -r reply
  echo "$reply" >"$XDG_CONFIG_HOME/reply"
else
  touch "$XDG_CONFIG_HOME/first"
  printf '\033[48;2;23;197;64m%50s\033[0m\r\n' 'RETAIN ME'
  exit 37
fi
PEER
chmod +x "$dir/peer"
cat >"$dir/Saved.ini" <<INI
[general]
type=local
auto_close=false
[local]
command_line=$dir/peer
INI
"$1" -c "$dir/Saved.ini" >"$dir/log" 2>&1 &
pid=$!
window=$(timeout 6 xdotool search --sync --onlyvisible --all --pid "$pid" --name 'Disconnected' | head -1) ||
  { echo 'Window or disconnected status missing' >&2; exit 1; }
for pass in {1..30}; do
  import -window "$window" "$dir/display.png"
  count=$(convert "$dir/display.png" -format %c histogram:info:- |
      awk 'tolower($0) ~ /#17c540/ {sum += $1} END {print sum+0}')
  if ((count > 1000)); then break; fi
  sleep .05
done
if [[ -n ${ELDER_WX_PAUSED_IMAGE:-} ]]; then cp "$dir/display.png" "$ELDER_WX_PAUSED_IMAGE"; fi
if ((count <= 1000)); then echo 'Terminal history disappeared' >&2; exit 1; fi
xdotool windowfocus --sync "$window" key ctrl+shift+r
active=$(timeout 6 xdotool search --sync --onlyvisible --all --pid "$pid" --name 'reconnected-peer' | head -1)
[[ $window == "$active" ]]
xdotool windowfocus --sync "$active" type 'second-session'
xdotool key Return
timeout 6 xdotool search --sync --onlyvisible --all --pid "$pid" --name 'Disconnected' >/dev/null
grep -Fx 'second-session' "$dir/reply"
xdotool windowfocus --sync "$window" key ctrl+shift+w
wait "$pid"
pid=
