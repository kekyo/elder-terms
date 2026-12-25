#!/bin/bash
set -eu
temp=$(mktemp -d)
export NO_AT_BRIDGE=1 XDG_CONFIG_HOME="$temp"
source "$(dirname "$0")/wx-terminal-menu.sh"
"$1" &
pid=$!
cleanup() {
  if [[ -n $pid ]]; then kill "$pid" 2>/dev/null || :; fi
  rm -rf "$temp"
}
trap cleanup EXIT
original=$(xdotool search --sync --onlyvisible --name '^probe-ready$' | head -1)
xdotool windowfocus --sync "$original"
xdotool type before
xdotool search --sync --onlyvisible --name '^before$' >/dev/null
wx_terminal_application_action "$original" move
restored=$(xdotool search --sync --onlyvisible --name '^probe-refused$' | head -1)
[[ $original == "$restored" ]]
# A refocused single-line GTK entry selects its existing text.
xdotool key End
xdotool type after
[[ $(xdotool search --sync --onlyvisible --name '^beforeafter$' | head -1) == "$original" ]]
xdotool key ctrl+shift+w
wait "$pid"
pid=
