#!/bin/bash
# Normal EOF must follow the same auto-close policy for TELNET and a local PTY.
set -euo pipefail
dir=$(mktemp -d)
pid= server=
cleanup() {
  if [[ -n $pid ]]; then kill "$pid" 2>/dev/null || :; fi
  if [[ -n $server ]]; then kill -- "-$server" 2>/dev/null || :; fi
  cat "$dir/log" >&2
  rm -rf "$dir"
}
trap cleanup EXIT
export NO_AT_BRIDGE=1 GDK_BACKEND=x11 XDG_CONFIG_HOME="$dir"
cat >"$dir/peer" <<'PEER'
#!/bin/bash
echo started >>"$XDG_CONFIG_HOME/starts"
printf '\033]2;remote-EOF-%s\007KEEP THIS\r\n' "$(wc -l <"$XDG_CONFIG_HOME/starts")"
LC_ALL=C read -r -d $'\r' _ || :
PEER
chmod +x "$dir/peer"
setsid socat -d -d TCP-LISTEN:0,bind=127.0.0.1,reuseaddr,fork "EXEC:$dir/peer" 2>"$dir/listen" &
server=$!
for i in {1..100}; do
  port=$(sed -n 's/.*listening on AF=2 127\.0\.0\.1:\([0-9]*\).*/\1/p' "$dir/listen" | head -1)
  [[ -n $port ]] && break
  sleep .03
done
[[ -n $port ]]
for close in false true; do
  first=1
  if [[ $close == true ]]; then first=3; fi
  printf '[general]\ntype=telnet\nauto_close=%s\n[telnet]\naddress=127.0.0.1\nport=%d\n' "$close" "$port" >"$dir/Telnet.ini"
  "$1" -c "$dir/Telnet.ini" >>"$dir/log" 2>&1 &
  pid=$!
  window=$(timeout 6 xdotool search --sync --onlyvisible --all --pid "$pid" --name "^remote-EOF-$first$" | head -1)
  xdotool windowfocus --sync "$window" key Return
  if [[ $close == false ]]; then
    timeout 6 xdotool search --sync --onlyvisible --all --pid "$pid" --name 'Disconnected' >/dev/null
    xdotool windowfocus --sync "$window" key ctrl+shift+r
    # The old title also occurs in "Disconnected - ...". Wait until the
    # replacement peer has actually written to the new connection.
    timeout 6 xdotool search --sync --onlyvisible --all --pid "$pid" --name '^remote-EOF-2$' >/dev/null
    xdotool windowfocus --sync "$window" key ctrl+shift+w
  else
    timeout 6 tail --pid="$pid" -f /dev/null || { echo "auto_close=true did not close the window" >&2; exit 1; }
  fi
  wait "$pid"
  pid=
done
[[ $(wc -l <"$dir/starts") == 3 ]]
