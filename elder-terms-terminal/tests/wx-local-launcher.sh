#!/bin/bash
# Exercise both notebook pages with the keyboard at a narrow window size.
set -eu
temp=$(mktemp -d)
export XDG_RUNTIME_DIR="$temp/runtime"
mkdir -m 700 "$XDG_RUNTIME_DIR"
trap 'if [[ -n "${pid:-}" ]]; then kill "$pid" 2>/dev/null || :; fi; rm -rf -- "$temp"' EXIT
export SHELL=/bin/false OUTPUT="$temp/result" NO_AT_BRIDGE=1 GDK_BACKEND=x11
export LC_ALL=C.UTF-8
mkdir "$temp/connections"
profile="$temp/connections/Local.ini"
cat > "$temp/global.ini" <<'INI'
[local]
terminal_type=vt100
INI
cat > "$temp/report" <<'SHELL'
#!/bin/bash
printf '%s\n' "$TERM" "$@" >> "$OUTPUT"
SHELL
chmod +x "$temp/report"

wait_title() {
  xdotool search --sync --onlyvisible --all --pid "$pid" --name "^$1 - elder-terms$" | head -1
}

"$1" --launcher "$temp" &
pid=$!
window=$(wait_title 'New connection')
xdotool windowfocus --sync "$window"
xdotool windowsize --sync "$window" 560 370
xdotool key ctrl+n ctrl+1
xdotool type Local
xdotool key ctrl+2
xdotool type "'bad"
xdotool key ctrl+s
wait_title 'Invalid settings'
[[ ! -e $profile ]]
xdotool key ctrl+2 ctrl+a
xdotool type "$temp/report first"
xdotool key ctrl+s
wait_title Local
grep -Fx "command_line=$temp/report first" "$profile"
if grep -q '^terminal_type=' "$profile"; then exit 1; fi
xdotool key ctrl+q
wait "$pid"
pid=

printf '\n[terminal]\nscrollback_lines=5432\n' >> "$profile"
"$1" --launcher "$temp" &
pid=$!
window=$(wait_title Local)
xdotool windowfocus --sync "$window"
xdotool key F5
while [[ ! -s $OUTPUT ]]; do
  kill -0 "$pid"
  sleep 0.05
done
wait_title Local
diff -u <(printf 'vt100\nfirst\n') "$OUTPUT"
xdotool windowfocus --sync "$window"
xdotool key ctrl+3 ctrl+a
xdotool type vt220
xdotool key ctrl+s
wait_title Local
grep -Fx 'terminal_type=vt220' "$profile"
grep -Fx 'scrollback_lines=5432' "$profile"
xdotool key ctrl+r F5
while [[ $(wc -l < "$OUTPUT") -lt 4 ]]; do
  kill -0 "$pid"
  sleep 0.05
done
wait_title Local
diff -u <(printf 'vt100\nfirst\nvt220\nfirst\n') "$OUTPUT"
xdotool windowfocus --sync "$window"
xdotool key ctrl+q
wait "$pid"
pid=
