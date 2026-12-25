#!/bin/bash
# All three paste gestures must honor the configured return sequence on the wire.
set -euo pipefail
dir=$(mktemp -d)
pid=
trap 'if [[ -n $pid ]]; then kill "$pid" 2>/dev/null || :; fi; cat "$dir/log" >&2; rm -rf "$dir"' EXIT
export NO_AT_BRIDGE=1 GDK_BACKEND=x11 XDG_CONFIG_HOME="$dir" LC_ALL=C.UTF-8
cat >"$dir/peer" <<'PEER'
#!/bin/bash
set -eu
stty raw -echo
for i in 1 2 3; do
  printf '\033]2;ready-%d\007' "$i"
  dd bs=1 count=4 status=none >>"$XDG_CONFIG_HOME/input"
done
printf '\033]2;ready-4\007'
dd bs=1 count=1 status=none >>"$XDG_CONFIG_HOME/input"
PEER
chmod +x "$dir/peer"
cat >"$dir/session.ini" <<INI
[general]
type=local
[local]
command_line=$dir/peer
[terminal]
return_code=crlf
[transfer]
text_send_follow_return_code=true
text_send_bytes_per_second=80
INI
"$1" -c "$dir/session.ini" >"$dir/log" 2>&1 &
pid=$!
ready() {
  window=$(timeout 5 xdotool search --sync --onlyvisible --all --pid "$pid" --name "^ready-$1$" | head -1)
  xdotool windowfocus --sync "$window"
}
ready 1
coproc WRITER { "$2" $'a\nb'; }
read -r _ <&"${WRITER[0]}"
xdotool key shift+Insert
ready 2
xdotool key ctrl+shift+v
ready 3
writer_pid=$WRITER_PID
echo q >&"${WRITER[1]}"
wait "$writer_pid"
coproc PRIMARY { "$2" --primary $'x\ny'; }
read -r _ <&"${PRIMARY[0]}"
xdotool mousemove --window "$window" 160 125 click 2
ready 4
xdotool key q
wait "$pid"
pid=
cmp <(printf 'a\r\nba\r\nbx\r\nyq') "$dir/input"
