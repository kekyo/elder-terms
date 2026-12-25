#!/bin/bash
# A saved connection should identify both the native window and the terminal frame.
set -euo pipefail
dir=$(mktemp -d)
pid=
trap 'if [[ -n $pid ]]; then kill "$pid" 2>/dev/null || :; fi; cat "$dir/log" >&2; rm -rf "$dir"' EXIT
export NO_AT_BRIDGE=1 GDK_BACKEND=x11 GTK_THEME=Adwaita GDK_SCALE=1 GDK_DPI_SCALE=1 XDG_CONFIG_HOME="$dir"
cat > "$dir/peer" <<'PEER'
#!/bin/bash
printf '\033]2;frame-probe\007'
read -r _
PEER
chmod +x "$dir/peer"
convert -size 32x32 xc:'#11e984' "$dir/icon.png"
cat > "$dir/Frame.ini" <<INI
[general]
type=local
exterior_background=#7726ac
show_border=true
border_width=13
icon=file:$dir/icon.png
receive_effect=disabled
[local]
command_line=$dir/peer
INI
"$1" -c "$dir/Frame.ini" > "$dir/log" 2>&1 &
pid=$!
window=$(timeout 8 xdotool search --sync --onlyvisible --name '^frame-probe$' | head -1)
for n in {1..30}; do
  import -window "$window" "$dir/frame.png"
  header=$(convert "$dir/frame.png" -gravity North -crop x45+0+0 -format %c histogram:info:- |
    awk 'tolower($0) ~ /#7726ac/ {sum += $1} END {print sum+0}')
  sides=$(convert "$dir/frame.png" -gravity Center -crop x1+0+0 -format %c histogram:info:- |
    awk 'tolower($0) ~ /#7726ac/ {sum += $1} END {print sum+0}')
  icon=$(convert "$dir/frame.png" -gravity North -crop x45+0+0 -format %c histogram:info:- |
    awk 'tolower($0) ~ /#11e984/ {sum += $1} END {print sum+0}')
  if ((icon == 576 && header > 8000 && sides == 26)) && xprop -id "$window" -f _NET_WM_ICON 32c _NET_WM_ICON | grep '16, 16, 4279363972,' >/dev/null; then break; fi
  sleep .05
done
if [[ -n ${ELDER_WX_FRAME_IMAGE:-} ]]; then cp "$dir/frame.png" "$ELDER_WX_FRAME_IMAGE"; fi
echo "Header pixels $header, left and right border pixels $sides"
((icon == 576 && header > 8000 && sides == 26))
xprop -id "$window" -f _NET_WM_ICON 32c _NET_WM_ICON | grep '16, 16, 4279363972,' >/dev/null
xdotool windowfocus --sync "$window" key Return
wait "$pid"
pid=
