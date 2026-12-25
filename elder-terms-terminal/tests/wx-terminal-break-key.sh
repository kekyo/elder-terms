#!/bin/bash
# A configured Telnet BREAK key must send IAC BRK instead of an F12 escape sequence.
set -euo pipefail
scratch=$(mktemp -d)
app=
server=
cleanup() {
  if [[ -n $app ]]; then kill "$app" 2>/dev/null || :; fi
  if [[ -n $server ]]; then kill -- "-$server" 2>/dev/null || :; fi
  if [[ ${1:-0} != 0 ]]; then cat "$scratch"/{app,server}.log >&2; fi
  rm -rf -- "$scratch"
}
trap 'cleanup $?' EXIT
export NO_AT_BRIDGE=1 GDK_BACKEND=x11 GTK_THEME=Adwaita
export XDG_CONFIG_HOME="$scratch/config" ELDER_BREAK_OUT="$scratch"
mkdir -p "$XDG_CONFIG_HOME"
cat >"$scratch/peer" <<'PEER'
#!/bin/bash
printf '\033]2;break-ready\007'
cat >"$ELDER_BREAK_OUT/input"
PEER
chmod +x "$scratch/peer"
setsid socat -d -d TCP-LISTEN:0,bind=127.0.0.1,reuseaddr,fork \
  "EXEC:$scratch/peer" 2>"$scratch/server.log" & server=$!
port=
for attempt in {1..200}; do
  port=$(sed -n 's/.*listening on AF=2 127\.0\.0\.1:\([0-9][0-9]*\).*/\1/p' "$scratch/server.log" | head -1)
  [[ -n $port ]] && break
  sleep .05
done
[[ -n $port ]]
cat >"$scratch/Break.ini" <<INI
[general]
type=telnet
auto_close=false
[telnet]
address=127.0.0.1
port=$port
[terminal]
send_break_key=F12
INI
"$1" -c "$scratch/Break.ini" >"$scratch/app.log" 2>&1 & app=$!
window=$(timeout 10 xdotool search --sync --onlyvisible --name '^break-ready$' | head -1)
xdotool windowfocus --sync "$window" key F12
for attempt in {1..100}; do
  if [[ -f $scratch/input ]] && od -An -v -tx1 "$scratch/input" | tr -d ' \n' | grep -q fff3; then break; fi
  if (( attempt == 100 )); then echo 'Configured BREAK key did not send IAC BRK' >&2; exit 1; fi
  sleep .05
done
kill "$app"
wait "$app" || :
app=
