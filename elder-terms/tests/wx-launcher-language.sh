#!/bin/bash
# The UI language is read from this launcher's own root before rendering.
set -euo pipefail
root=$(mktemp -d)
export XDG_RUNTIME_DIR="$root/runtime"
mkdir -m 700 "$XDG_RUNTIME_DIR"
pid=
trap 'if [[ -n $pid ]]; then kill "$pid" 2>/dev/null || :; fi; rm -rf "$root"' EXIT
mkdir "$root/connections"
export LC_ALL=C.UTF-8 NO_AT_BRIDGE=1
for language in ja en; do
  printf '[general]\nui_language=%s\n' "$language" >"$root/global.ini"
  "$1" --launcher "$root" >"$root/output" 2>&1 &
  pid=$!
  expected='New connection'
  if [[ $language == ja ]]; then expected='新しい接続'; fi
  window=$(timeout 5 xdotool search --sync --onlyvisible --all --pid "$pid" --name 'elder-terms$' | head -1)
  title=$(xdotool getwindowname "$window")
  if [[ $title != "$expected - elder-terms" ]]; then
    echo "Unexpected launcher title for $language: $title" >&2
    cat "$root/output" >&2
    exit 1
  fi
  xdotool windowfocus --sync "$window" key ctrl+q
  wait "$pid"
  pid=
done
