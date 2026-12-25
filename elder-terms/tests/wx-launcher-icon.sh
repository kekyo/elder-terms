#!/bin/bash
# Search and accept a built-in icon by keyboard. Escape must leave it intact.
set -euo pipefail
root=$(mktemp -d)
export XDG_RUNTIME_DIR="$root/runtime"
mkdir -m 700 "$XDG_RUNTIME_DIR"
pid=
trap 'if [[ -n $pid ]]; then kill "$pid" 2>/dev/null || :; fi; cat "$root/log" >&2; rm -rf "$root"' EXIT
mkdir "$root/connections"
export LC_ALL=C.UTF-8 GDK_BACKEND=x11 NO_AT_BRIDGE=1
convert -size 32x32 xc:'#18f271' "$root/lime.png"
printf '[general]\ntype=local\nicon=file:%s/lime.png\n' "$root" >"$root/connections/Desktop.ini"
"$1" --launcher "$root" >"$root/log" 2>&1 &
pid=$!
find_window() {
  timeout 6 xdotool search --sync --onlyvisible --all --pid "$pid" --name "^$1$" | head -1
}
launcher=$(find_window 'Desktop - elder-terms')
# A file icon must be visible in both the selected row and the editor preview.
for ((n=0; n<25; n++)); do
  import -window "$launcher" "$root/launcher.png"
  pixels=$(convert "$root/launcher.png" -format '%c' histogram:info:- |
      awk 'tolower($0) ~ /#18f271/ {sum += $1} END {print sum+0}')
  if ((pixels >= 950)); then break; fi
  sleep .08
done
if ((pixels < 950)); then echo "Missing list or editor icon ($pixels pixels)" >&2; exit 1; fi
xdotool windowfocus --sync "$launcher" key ctrl+i
picker=$(find_window 'Choose icon')
xdotool windowfocus --sync "$picker" type 'material:white:action/home'
xdotool key Return
find_window '\* Desktop - elder-terms' >/dev/null
xdotool windowfocus --sync "$launcher" key ctrl+i
picker=$(find_window 'Choose icon')
xdotool windowfocus --sync "$picker" type heart
xdotool key Escape
xdotool windowfocus --sync "$launcher" key ctrl+s
find_window 'Desktop - elder-terms' >/dev/null
grep -Fx 'icon=material:white:action/home' "$root/connections/Desktop.ini"
xdotool key ctrl+q
wait "$pid"
pid=
