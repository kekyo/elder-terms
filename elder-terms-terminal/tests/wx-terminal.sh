#!/bin/bash
# An interactive PTY must survive two native frame changes without a restart.
set -eu
temp=$(mktemp -d)
export XDG_CONFIG_HOME="$temp/config"
source "$(dirname "$0")/wx-terminal-menu.sh"
trap 'if [[ -n "${pid:-}" ]]; then kill "$pid" 2>/dev/null || :; fi; rm -rf -- "$temp"' EXIT
export SHELL="$temp/shell" OUTPUT="$temp/result" NO_AT_BRIDGE=1
cat > "$SHELL" <<'SHELL'
#!/bin/bash
set -eu
printf '%s\n' "$$" >> "$OUTPUT"
for phase in ready second third; do
  printf '\033]2;probe-%s\007' "$phase"
  read -r input
  printf '%s\n' "$input" >> "$OUTPUT"
done
SHELL
chmod +x "$SHELL"
"$1" &
pid=$!
for phase in ready second third; do
  window=$(xdotool search --sync --onlyvisible --name "^probe-$phase$" | head -1)
  xdotool windowfocus --sync "$window"
  if [[ "$phase" != third ]]; then
    # Wait for the actual destruction. Both frames have the same title.
    coproc ORIGINAL { xprop -spy -id "$window" WM_NAME; }
    original_pid=$ORIGINAL_PID
    read -r _ <&"${ORIGINAL[0]}"
    wx_terminal_application_action "$window" move
    wait "$original_pid"
    window=$(xdotool search --sync --onlyvisible --name "^probe-$phase$" | head -1)
    xdotool windowfocus --sync "$window"
    xdotool windowsize "$window" 880 560
  fi
  xdotool type --clearmodifiers "$phase"
  xdotool key Return
done
wait "$pid"
pid=
[[ $(wc -l < "$OUTPUT") == 4 ]]
diff -u <(printf 'ready\nsecond\nthird\n') <(tail -n+2 "$OUTPUT")
