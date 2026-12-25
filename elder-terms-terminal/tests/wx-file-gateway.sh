#!/bin/bash
# A single loopback HTTP endpoint is reachable through the test SSH gateway.
set -euo pipefail
temp=$(mktemp -d)
pid= server= gateway_pid=
cleanup() {
  if [[ -n $pid ]]; then kill "$pid" 2>/dev/null || :; fi
  if [[ -n $server ]]; then kill "$server" 2>/dev/null || :; fi
  if [[ -n $gateway_pid ]]; then kill -- "-$gateway_pid" 2>/dev/null || :; fi
  cat "$temp/log" >&2
  rm -rf "$temp"
}
trap cleanup EXIT
mkdir "$temp/local"
export NO_AT_BRIDGE=1 GDK_BACKEND=x11 XDG_CONFIG_HOME="$temp" LC_ALL=C.UTF-8
coproc WEB { exec node --input-type=module -e '
import {createServer} from "node:http";
const server = createServer((req,res) => {
  res.writeHead(200, {"Content-Type": req.url === "/" ? "text/html" : "text/plain"});
  res.end(req.url === "/" ? "<a href=\"file.txt\">Download</a>" : "gateway-file");
});
server.listen(0, "127.0.0.1", () => console.log(server.address().port));
'; }
server=$WEB_PID
read -r port <&"${WEB[0]}"
printf '[general]\ntype=http\n[http]\nbase_url=http://127.0.0.1:%s/\nlocal_directory=%s/local\n' "$port" "$temp" >"$temp/http.ini"
source "$(dirname "$0")/wx-terminal-ssh-gateway.sh"
start_gateway "$temp/http.ini"
sed -i 's|identity_file=Z:|identity_file=|' "$temp/http.ini"
"$1" -c "$temp/http.ini" "--test-ssh-known-hosts-file=$temp/known_hosts" >"$temp/log" 2>&1 &
pid=$!
for i in {1..100}; do
  browser=$(xdotool search --onlyvisible --name '^HTTP - elder-terms$' 2>/dev/null | head -1 || :)
  [[ -n $browser ]] && break
  prompt=$(xdotool search --onlyvisible --all --pid "$pid" --name 'SSH|[Uu]ser' 2>/dev/null | head -1 || :)
  if [[ -n $prompt ]]; then xdotool windowfocus --sync "$prompt" key Return; fi
  sleep .06
done
[[ -n $browser ]]
grep -q direct-tcpip "$temp/gateway.log"
xdotool windowfocus --sync "$browser" key ctrl+2 Home ctrl+d
timeout 8 xdotool search --onlyvisible --sync --name '^Downloaded - HTTP$' >/dev/null
grep -qx gateway-file "$temp/local/file.txt"
xdotool key ctrl+w
wait "$pid"
pid=
