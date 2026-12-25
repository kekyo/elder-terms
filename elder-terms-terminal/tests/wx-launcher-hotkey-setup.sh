#!/bin/bash
# The resident wx launcher reports its active X11 shortcut registration to etctl.
set -eu
binary=$(realpath "$1")
ctl=$(realpath "$2")
temp=$(mktemp -d)
app=
cleanup() {
  if [[ -n $app ]]; then kill "$app" 2>/dev/null || true; wait "$app" 2>/dev/null || true; fi
  rm -rf -- "$temp"
}
trap cleanup EXIT
export XDG_RUNTIME_DIR="$temp/runtime"
mkdir -m 700 "$XDG_RUNTIME_DIR" "$temp/connections"
printf '[general]\nopen_application=ctrl+alt+t\n' > "$temp/global.ini"
"$binary" --launcher "$temp" > "$temp/launcher.log" 2>&1 &
app=$!
timeout 15 xdotool search --sync --onlyvisible --all --pid "$app" --name ' - elder-terms$' >/dev/null
result=$($ctl setup)
[[ $result == *'X11 hotkeys are registered'* ]] || {
  printf '%s\n' "$result" >&2
  cat "$temp/launcher.log" >&2
  echo 'etctl did not report the resident wx hotkey backend' >&2
  exit 1
}
