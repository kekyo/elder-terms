#!/bin/bash
# Paste through the context menu, then change the grid through the title bar.
set -euo pipefail
temp=$(mktemp -d)
app=
cleanup() {
  if [[ -n $app ]]; then kill "$app" 2>/dev/null || :; fi
  cat "$temp/log" >&2
  rm -rf -- "$temp"
}
trap cleanup EXIT
export SHELL="$temp/peer" OUT="$temp" GTK_THEME=Adwaita GDK_BACKEND=x11 GDK_SCALE=1 GDK_DPI_SCALE=1
export XDG_CONFIG_HOME="$temp/config" GSETTINGS_BACKEND=memory NO_AT_BRIDGE=1
mkdir -p "$XDG_CONFIG_HOME/gtk-3.0"
printf '[Settings]\ngtk-decoration-layout=:minimize,maximize,close\n' >"$XDG_CONFIG_HOME/gtk-3.0/settings.ini"
cat >"$SHELL" <<'PEER'
#!/bin/bash
stty size >"$OUT/grid"
printf '\033]2;menu-start\007'
read -r text
printf '%s\n' "$text" >"$OUT/read"
printf '\033]2;menu-pasted\007'
read -r text
printf '%s\n' "$text" >>"$OUT/read"
stty size >>"$OUT/grid"
PEER
chmod +x "$SHELL"
"$1" >"$temp/log" 2>&1 &
app=$!
window=$(timeout 10 xdotool search --sync --onlyvisible --name '^menu-start$' |head -1)
xdotool windowfocus --sync "$window"
coproc WRITER { "$2" "right-click"; }
read -r ready <&"${WRITER[0]}"
[[ $ready == READY ]]
xdotool mousemove --window "$window" 140 160 click 3
xdotool key p Return
timeout 5 xdotool search --sync --onlyvisible --name '^menu-pasted$' >/dev/null
grep -qx 'right-click' "$temp/read"
eval "$(xdotool getwindowgeometry --shell "$window")"
xdotool mousemove --window "$window" "$((WIDTH-155))" 25 click 1
xdotool key c
xdotool type focused
xdotool key Return
wait "$app"
app=
diff -u <(printf 'right-click\nfocused\n') "$temp/read"
read -r rows cols <"$temp/grid"
read -r more same < <(tail -1 "$temp/grid")
(( more > rows && same == cols ))
