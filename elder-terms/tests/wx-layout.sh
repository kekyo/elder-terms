#!/bin/bash
# Compare the actual GTK launcher controls under identical display settings.
set -eu
export G_DEBUG=fatal-warnings NO_AT_BRIDGE=1 GSETTINGS_BACKEND=memory LC_ALL=C.UTF-8
temp=$(mktemp -d)
trap 'if [[ -n "${server:-}" ]]; then kill "$server" || :; wait "$server" || :; fi; rm -rf -- "$temp"' EXIT
export XDG_CONFIG_HOME="$temp/config" XDG_DATA_HOME="$temp/data" XDG_CACHE_HOME="$temp/cache"
if [[ $2 == wayland ]]; then
  export XDG_RUNTIME_DIR="$temp" WAYLAND_DISPLAY=launcher-test
  unset GDK_SCALE
  weston --backend=x11 --renderer=pixman --no-config --width=1600 --height=960 \
    --scale="$3" --socket="$WAYLAND_DISPLAY" --idle-time=0 >"$temp/weston.log" 2>&1 &
  server=$!
  for attempt in {1..100}; do
    if [[ -S $temp/$WAYLAND_DISPLAY ]]; then break; fi
    if ! kill -0 "$server"; then cat "$temp/weston.log"; exit 1; fi
    sleep .05
  done
else
  export GDK_SCALE=$3
fi
export GDK_BACKEND=$2
for GTK_THEME in Adwaita Adwaita:dark; do
  export GTK_THEME
  for size in initial large; do
    echo "$2 scale=$3 theme=$GTK_THEME size=$size"
    "$1" gtk "$size" >"$temp/gtk"
    "$1" wx "$size" >"$temp/wx"
    diff -u "$temp/gtk" "$temp/wx"
  done
done
