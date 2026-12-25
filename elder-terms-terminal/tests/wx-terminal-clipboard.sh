#!/bin/bash
# Read a line printed before the move through the native selection after it.
set -eu
temp=$(mktemp -d)
trap 'if [[ -n "${pid:-}" ]]; then kill "$pid" 2>/dev/null || :; fi; rm -rf -- "$temp"' EXIT
export SHELL="$temp/shell" OUTPUT="$temp/result" NO_AT_BRIDGE=1 LC_ALL=C.UTF-8
export GDK_BACKEND=x11 GTK_THEME=Adwaita GDK_SCALE=1 GDK_DPI_SCALE=1
export XDG_CONFIG_HOME="$temp/config"
source "$(dirname "$0")/wx-terminal-menu.sh"
cat > "$SHELL" <<'SHELL'
#!/bin/bash
set -eu
stty -icanon
stty size >> "$OUTPUT"
printf 'BEFOREMOVE\r\n\033]2;probe-clipboard\007'
read -r -N5 input
printf '\033]2;probe-pasted\007'
read -r end
[[ -z $end ]]
printf '%s\n' "$input" >> "$OUTPUT"
stty size >> "$OUTPUT"
printf '\033]2;probe-moved\007'
read -r -N10 input
printf '\033]2;probe-copied\007'
read -r end
[[ -z $end ]]
printf '%s\n' "$input" >> "$OUTPUT"
SHELL
chmod +x "$SHELL"
"$1" &
pid=$!
window=$(xdotool search --sync --onlyvisible --name '^probe-clipboard$' | head -1)
xdotool windowfocus --sync "$window"
coproc ORIGINAL { xprop -spy -id "$window" WM_NAME; }
original_pid=$ORIGINAL_PID
read -r _ <&"${ORIGINAL[0]}"
wx_terminal_application_action "$window" move
wait "$original_pid"
window=$(xdotool search --sync --onlyvisible --name '^probe-clipboard$' | head -1)
xdotool windowfocus --sync "$window"
xdotool windowsize --sync "$window" 990 675

coproc WRITER { "$2" "変換の確認"; }
read -r ready <&"${WRITER[0]}"
[[ "$ready" == READY ]]
# X11 transfers clipboard data asynchronously. Submit the line when the PTY
# has actually received the text, even during a pending native resize.
xdotool key --clearmodifiers ctrl+shift+v
timeout 6 xdotool search --sync --onlyvisible --name '^probe-pasted$' >/dev/null
xdotool key Return
window=$(xdotool search --sync --onlyvisible --name '^probe-moved$' | head -1)
xdotool mousemove --window "$window" 43 58 click --repeat 2 1
xdotool key --clearmodifiers ctrl+shift+c
[[ $("$3") == BEFOREMOVE ]]
xdotool key --clearmodifiers ctrl+shift+v
timeout 6 xdotool search --sync --onlyvisible --name '^probe-copied$' >/dev/null
xdotool key Return
wait "$pid"
pid=
mapfile -t lines < "$OUTPUT"
[[ ${#lines[@]} == 4 && ${lines[1]} == 変換の確認 && ${lines[3]} == BEFOREMOVE ]]
read -r rows cols <<< "${lines[0]}"
read -r new_rows new_cols <<< "${lines[2]}"
(( new_rows > rows && new_cols > cols ))
