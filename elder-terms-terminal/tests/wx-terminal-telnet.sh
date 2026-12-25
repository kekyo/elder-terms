#!/bin/bash
# A TELNET channel must retain its peer and input after a native frame move.
set -euo pipefail

binary=$1
wine_mode=false
[[ $binary == *.exe ]] && wine_mode=true
temp=$(mktemp -d)
export XDG_RUNTIME_DIR="$temp/runtime"
mkdir -m 700 "$XDG_RUNTIME_DIR"
export XDG_CONFIG_HOME="$temp/config"
source "$(dirname "$0")/wx-terminal-menu.sh"
server_pid=
terminal_pid=
cleanup() {
  if [[ -n ${gateway_pid:-} ]]; then kill -- "-$gateway_pid" 2>/dev/null || :; fi
  if [[ -n $terminal_pid ]]; then kill "$terminal_pid" 2>/dev/null || :; fi
  if [[ -n $server_pid ]]; then kill -- "-$server_pid" 2>/dev/null || :; fi
  rm -rf -- "$temp"
}
trap cleanup EXIT

cat > "$temp/server" <<SERVER
#!/bin/bash
printf '\033]2;telnet-ready\007'
echo \$\$ > "$temp/session-pid"
LC_ALL=C stdbuf -o0 tr -cd '\040-\176\r\n' | while IFS= read -r -d \$'\\r' line; do
  if [[ -n \$line ]]; then printf '%s\n' "\$line" >> "$temp/input"; fi
done
SERVER
chmod 700 "$temp/server"
setsid socat -d -d TCP-LISTEN:0,bind=127.0.0.1,reuseaddr,fork \
  "EXEC:$temp/server" 2> "$temp/server.log" &
server_pid=$!
port=
for _ in {1..200}; do
  port=$(sed -n 's/.*listening on AF=2 127\.0\.0\.1:\([0-9][0-9]*\).*/\1/p' "$temp/server.log" | head -1)
  [[ -n $port ]] && break
  kill -0 "$server_pid" 2>/dev/null || { cat "$temp/server.log" >&2; exit 1; }
  sleep 0.05
done
[[ -n $port ]]
cat > "$temp/telnet.ini" <<PROFILE
[general]
type=telnet
[telnet]
address=127.0.0.1
port=$port
terminal_type=xterm-256color
PROFILE

profile_path=$temp/telnet.ini
if $wine_mode; then profile_path=Z:$profile_path; fi
if [[ ${2:-} == --gateway ]]; then
  source "$(dirname "$0")/wx-terminal-ssh-gateway.sh"
  start_gateway "$temp/telnet.ini"
fi
arguments=(-c "$profile_path")
if [[ ${2:-} == --launcher ]]; then
  mkdir "$temp/connections"
  # The connection only works with the port inherited from this launcher's root.
  printf '[telnet]\nport=%s\n' "$port" >"$temp/global.ini"
  sed '/^port=/d' "$temp/telnet.ini" >"$temp/connections/peer.ini"
  arguments=(--launcher "$temp")
  if $wine_mode; then arguments=(--launcher "Z:$temp"); fi
fi
export NO_AT_BRIDGE=1
if $wine_mode; then
  extra=()
  if [[ -n ${gateway_pid:-} ]]; then extra+=("--test-ssh-known-hosts-file=Z:$temp/known_hosts"); fi
  wine "$binary" "${arguments[@]}" "${extra[@]}" > "$temp/terminal.out" 2> "$temp/terminal.err" &
else
  "$binary" "${arguments[@]}" > "$temp/terminal.out" 2> "$temp/terminal.err" &
fi
terminal_pid=$!
if [[ ${2:-} == --launcher ]]; then
  launcher=$(xdotool search --sync --onlyvisible --name '^peer - elder-terms$' | head -1)
  xdotool windowfocus --sync "$launcher"
  xdotool key F5
fi
window=
for _ in {1..300}; do
  window=$(xdotool search --onlyvisible --name '^telnet-ready$' 2>/dev/null | head -1 || :)
  [[ -n $window ]] && break
  if xdotool search --onlyvisible --name '^Disconnected - elder-terms$' >/dev/null; then
    cat "$temp/terminal.err" >&2
    exit 1
  fi
  kill -0 "$terminal_pid" 2>/dev/null || { cat "$temp/terminal.err" >&2; exit 1; }
  sleep 0.05
done
[[ -n $window ]]
xdotool windowfocus --sync "$window"
xdotool type --clearmodifiers before
xdotool key Return
for _ in {1..200}; do
  [[ -f $temp/input && $(cat "$temp/input") == before ]] && break
  sleep 0.05
done
[[ $(cat "$temp/input") == before ]]
if [[ -n ${gateway_pid:-} ]]; then grep -q "direct-tcpip" "$temp/gateway.log"; fi
session_pid=$(cat "$temp/session-pid")
coproc ORIGINAL { xprop -spy -id "$window" WM_NAME; }
original_pid=$ORIGINAL_PID
read -r _ <&"${ORIGINAL[0]}"
wx_terminal_application_action "$window" move
wait "$original_pid"
window=$(xdotool search --sync --onlyvisible --name '^telnet-ready$' | head -1)
xdotool windowfocus --sync "$window"
xdotool type --clearmodifiers after
xdotool key Return
for _ in {1..200}; do
  [[ -f $temp/input && $(wc -l < "$temp/input") == 2 ]] && break
  sleep 0.05
done
diff -u <(printf 'before\nafter\n') "$temp/input"
[[ $(cat "$temp/session-pid") == "$session_pid" ]]
if [[ -n ${launcher:-} ]]; then
  # The launcher stays visible while X11 is destroying the terminal frame.
  # Finish observing that frame before xdotool walks the window tree again.
  coproc CLOSING { timeout 12 xprop -spy -id "$window" WM_NAME; }
  closing_pid=$CLOSING_PID
  read -r _ <&"${CLOSING[0]}"
fi
xdotool key --clearmodifiers ctrl+shift+w
if [[ -n ${launcher:-} ]]; then
  wait "$closing_pid"
  [[ $(xdotool search --sync --onlyvisible --name '^peer - elder-terms$' | head -1) == "$launcher" ]]
  xdotool windowfocus --sync "$launcher"
  xdotool key ctrl+q
  ! grep -q '^port=' "$temp/connections/peer.ini"
fi
wait "$terminal_pid"
terminal_pid=
for _ in {1..200}; do
  kill -0 "$session_pid" 2>/dev/null || break
  sleep 0.05
done
! kill -0 "$session_pid" 2>/dev/null
