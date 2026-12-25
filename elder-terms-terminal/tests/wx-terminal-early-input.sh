#!/bin/bash
# Type into a default local shell immediately after the terminal appears.
# The launcher must not require waiting for a prompt or clicking a second time.
set -euo pipefail
temp=$(mktemp -d)
export XDG_RUNTIME_DIR="$temp/runtime"
mkdir -m 700 "$XDG_RUNTIME_DIR"
app=
cleanup() {
  if [[ -n $app ]]; then kill "$app" 2>/dev/null || :; fi
  cat "$temp/stderr" >&2
  rm -rf -- "$temp"
}
trap cleanup EXIT
export HOME="$temp" HISTFILE=/dev/null SHELL=/bin/bash GDK_BACKEND=x11 NO_AT_BRIDGE=1
export XDG_CONFIG_HOME="$temp/config" XDG_DATA_HOME="$temp/data" GSETTINGS_BACKEND=memory
mkdir "$temp/connections"
printf 'PS1="$ "\n' >"$temp/.bashrc"
printf '[general]\ntype=local\n[terminal]\nwidth=80\nheight=24\nfont_size_dip=15\n' >"$temp/connections/Local.ini"
binary=$(realpath "$1")
cd "$temp"
"$binary" --launcher "$temp" 2> "$temp/stderr" &
app=$!
find_window() {
  timeout 7 xdotool search --sync --onlyvisible --all --pid "$app" --name "^$1$" | head -1
}
launcher=$(find_window 'Local - elder-terms')
xdotool windowactivate --sync "$launcher"
eval "$(xdotool getwindowgeometry --shell "$launcher")"
xdotool mousemove --window "$launcher" "$((WIDTH-47))" "$((HEIGHT-48))" click 1
terminal=$(find_window 'elder-terms')
timeout 5 bash -c 'until [[ $(xdotool getactivewindow) == "$1" ]]; do sleep .01; done' _ "$terminal"
xdotool type --delay 1 'echo first > "$HOME/early"'
xdotool key Return
if ! timeout 5 bash -c 'until [[ -s $HOME/early ]]; do sleep .05; done'; then
  echo 'The local shell lost keystrokes sent during startup' >&2
  exit 1
fi
grep -qx first "$HOME/early"
xdotool type exit
xdotool key Return
xdotool windowactivate --sync "$launcher" key ctrl+q
wait "$app"
app=
