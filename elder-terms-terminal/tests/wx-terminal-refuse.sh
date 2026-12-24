#!/bin/bash
set -eu
export NO_AT_BRIDGE=1
"$1" &
pid=$!
trap 'kill "$pid" 2>/dev/null || :' EXIT
original=$(xdotool search --sync --onlyvisible --name '^probe-ready$' | head -1)
xdotool windowfocus --sync "$original"
xdotool type before
xdotool search --sync --onlyvisible --name '^before$' >/dev/null
xdotool key F6
restored=$(xdotool search --sync --onlyvisible --name '^probe-refused$' | head -1)
[[ $original == "$restored" ]]
# A refocused single-line GTK entry selects its existing text.
xdotool key End
xdotool type after
[[ $(xdotool search --sync --onlyvisible --name '^beforeafter$' | head -1) == "$original" ]]
xdotool key ctrl+shift+w
wait "$pid"
trap - EXIT
