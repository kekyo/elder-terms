#!/bin/bash
# An opaque terminal must not expose the desktop through its status bar.
set -euo pipefail
temp=$(mktemp -d)
app= weston=
cleanup() {
  if [[ -n $app ]]; then kill "$app" 2>/dev/null || :; fi
  if [[ -n $weston ]]; then kill "$weston" 2>/dev/null || :; fi
  if [[ -z $app ]]; then tail -5 "$temp/log" >&2; fi
  rm -rf "$temp"
}
trap cleanup EXIT
export NO_AT_BRIDGE=1 XDG_RUNTIME_DIR="$temp" XDG_CONFIG_HOME="$temp/config" GDK_SCALE=1
export DBUS_SESSION_BUS_ADDRESS="unix:path=$temp/no-bus" GTK_USE_PORTAL=0 GTK_THEME=Adwaita
cat >"$temp/weston.ini" <<CONFIG
[shell]
panel-position=none
locking=false
background-image=
background-color=0xff11e984
CONFIG
weston --backend=x11 --renderer=pixman --config="$temp/weston.ini" --socket=opaque \
  --width=1280 --height=810 --idle-time=0 >"$temp/log" 2>&1 &
weston=$!
for n in {1..100}; do
  kill -0 "$weston"
  output=$(xwininfo -root -tree | awk '/Weston Compositor/{print $1; exit}')
  [[ -n $output && -S $temp/opaque ]] && break
  sleep .05
done
[[ -n $output ]]
xdotool windowfocus --sync "$output" mousemove --window "$output" 15 15
printf '[general]\ntype=local\n[terminal]\nbackground_mode=opaque\n[local]\ncommand_line=/bin/cat\n' >"$temp/opaque.ini"
GDK_BACKEND=wayland GDK_GL=disable WAYLAND_DISPLAY=opaque "$1" -c "$temp/opaque.ini" >"$temp/client" 2>&1 &
app=$!
for n in {1..60}; do
  import -window "$output" "$temp/view.png"
  read -r width height x y < <(convert "$temp/view.png" -fuzz 5% -fill white +opaque '#101010' -trim -format '%w %h %X %Y\n' info: 2>/dev/null)
  if ((width > 350 && height > 150 && height < 700)); then break; fi
  sleep .05
done
if [[ -n ${2:-} ]]; then cp "$temp/view.png" "$2"; fi
((width > 350 && height > 150 && height < 700))
# Weston can still be fading in. Compare channel differences instead of exact pixels.
convert "$temp/view.png" -crop "80x4+$((x+width/2))+$((y+height+7))" -format '%[fx:mean.g-mean.r]\n' info: |
  awk '{ print "Status bar green excess:",$1; exit ($1 > .12) }'
