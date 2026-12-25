#!/bin/bash
# Edit and reconnect the live service, retaining the profile's inherited theme.
set -euo pipefail
temp=$(mktemp -d)
pid= server=
cleanup() {
  if [[ -n $pid ]]; then kill "$pid" 2>/dev/null || :; fi
  if [[ -n $server ]]; then kill "$server" 2>/dev/null || :; fi
  cat "$temp/log" >&2
  rm -rf "$temp"
}
trap cleanup EXIT
mkdir -p "$temp/elder-terms/connections" "$temp/local"
export NO_AT_BRIDGE=1 GDK_BACKEND=x11 GTK_THEME=Adwaita XDG_CONFIG_HOME="$temp" LC_ALL=C.UTF-8
coproc WEB { exec node --input-type=module -e '
import {createServer} from "node:http";
const server = createServer((req,res) => {
  console.log(req.url);
  res.writeHead(200, {"Content-Type":req.url === "/" ? "text/html" : "text/plain"});
  res.end(req.url === "/" ? "<a href=\"file.txt\">Download</a>" :
    req.url === "/file.txt" ? "<a href=\"item.txt\">Item</a>" : "item body");
});
server.listen(0, "127.0.0.1", () => console.log(server.address().port));
'; }
server=$WEB_PID
read -r port <&"${WEB[0]}"
profile="$temp/elder-terms/connections/File.ini"
printf '[theme.red]\nname=Red\n[theme.red.general]\nexterior_background=#7726ac\nshow_border=true\nborder_width=10\n' >"$temp/elder-terms/theme.ini"
printf '[general]\ntype=http\ntheme=red\n[http]\nbase_url=http://127.0.0.1:%s/\nlocal_directory=%s/local\n' "$port" "$temp" >"$profile"
"$1" -c "$profile" >"$temp/log" 2>&1 &
pid=$!
window() { timeout 6 xdotool search --onlyvisible --sync --all --pid "$pid" --name "$1" | head -1; }
browser=$(window '^HTTP - elder-terms$')
read -r -t 4 request <&"${WEB[0]}"
[[ $request == / ]]
xdotool windowfocus --sync "$browser" key ctrl+comma
editor=$(window 'Connection settings')
xdotool windowfocus --sync "$editor" key ctrl+i
picker=$(window '^Choose icon$')
xdotool windowfocus --sync "$picker" type material:action/home
xdotool key Return
window '^\* Connection settings' >/dev/null
xdotool windowfocus --sync "$editor" key alt+a
read -r -t 5 request <&"${WEB[0]}"
[[ $request == / && $(window '^HTTP - elder-terms$') == "$browser" ]]
! grep '^icon=' "$profile"
xdotool windowfocus --sync "$editor" key ctrl+s
read -r -t 5 request <&"${WEB[0]}"
grep -Fx 'icon=material:action/home' "$profile"
xdotool windowraise "$browser" windowfocus --sync "$browser"
window '^HTTP - elder-terms$' >/dev/null
for n in {1..20}; do
  import -window "$browser" "$temp/frame.png"
  header=$(convert "$temp/frame.png" -gravity North -crop x45+0+0 -format %c histogram:info:- |
    awk 'tolower($0) ~ /#7726ac/ {sum += $1} END {print sum+0}')
  if ((header > 8000)); then break; fi
  sleep .05
done
if [[ -n ${ELDER_WX_FRAME_IMAGE:-} ]]; then cp "$temp/frame.png" "$ELDER_WX_FRAME_IMAGE"; fi
((header > 8000))
# Only the two ten-pixel borders should use the title bar colour at mid-height.
sides=$(convert "$temp/frame.png" -gravity Center -crop x1+0+0 -format %c histogram:info:- |
  awk 'tolower($0) ~ /#7726ac/ {sum += $1} END {print sum+0}')
((sides == 20))
xdotool key ctrl+2 Home shift+F10 e
window '^/file.txt - HTTP$' >/dev/null
xdotool key ctrl+2 Home shift+F10 f
window '^Downloaded - HTTP$' >/dev/null
grep -Fx 'item body' "$temp/local/item.txt"
xdotool key ctrl+w
wait "$pid"
pid=
