#!/bin/bash
# Create and reopen SMB 2, SMB 3, and automatic-version profiles.
set -euo pipefail
binary=$1
temp=$(mktemp -d)
export XDG_RUNTIME_DIR="$temp/runtime"
mkdir -m 700 "$XDG_RUNTIME_DIR"
pid=
cleanup() {
  if [[ -n $pid ]]; then kill "$pid" 2>/dev/null || :; fi
  rm -rf -- "$temp"
}
trap cleanup EXIT
export NO_AT_BRIDGE=1 GDK_BACKEND=x11 LC_ALL=C.UTF-8

wait_title() {
  local expected=$1
  for _ in {1..200}; do
    local found
    found=$(xdotool search --onlyvisible --all --pid "$pid" --name "^$expected - elder-terms$" 2>/dev/null | head -1 || :)
    if [[ -n $found ]]; then printf '%s\n' "$found"; return 0; fi
    kill -0 "$pid" 2>/dev/null || return 1
    sleep 0.05
  done
  for id in $(xdotool search --onlyvisible --all --pid "$pid" 2>/dev/null || :); do
    xdotool getwindowname "$id" >&2 || :
  done
  return 1
}

for version in 3 2 auto; do
  root="$temp/$version"
  mkdir -p "$root/connections"
  cat > "$root/global.ini" <<'INI'
[smb]
port=1445
INI
  "$binary" --launcher "$root" > "$root/output" 2> "$root/error" &
  pid=$!
  window=$(wait_title 'New connection') || { cat "$root/error" >&2; exit 1; }
  xdotool windowfocus --sync "$window"
  xdotool key ctrl+1
  xdotool type --clearmodifiers "SMB$version"
  for _ in {1..7}; do xdotool key ctrl+4 Down; done
  xdotool key ctrl+2
  if [[ $version == 3 ]]; then
    xdotool type --clearmodifiers invalid-version
    xdotool key ctrl+s
    wait_title 'Invalid settings' >/dev/null
    [[ ! -e $root/connections/SMB3.ini ]]
    xdotool key ctrl+a
  fi
  if [[ $version != auto ]]; then
    xdotool type --clearmodifiers "$version"
    xdotool key Tab Tab ctrl+a
  else
    # The inherited version field has no active reset button.
    xdotool key Tab ctrl+a
  fi
  xdotool type --clearmodifiers server.example
  xdotool key ctrl+s
  wait_title "SMB$version" >/dev/null
  profile="$root/connections/SMB$version.ini"
  grep -Fx 'type=smb' "$profile"
  grep -Fx 'address=server.example' "$profile"
  if [[ $version == auto ]]; then
    if grep -q '^version=' "$profile"; then
      echo 'Default SMB version became explicit' >&2
      exit 1
    fi
  else
    grep -Fx "version=$version" "$profile"
  fi
  if grep -q '^port=' "$profile"; then
    echo 'Inherited SMB port became explicit' >&2
    exit 1
  fi
  xdotool key ctrl+q
  wait "$pid"
  pid=

  "$binary" --launcher "$root" > "$root/reopen-output" 2> "$root/reopen-error" &
  pid=$!
  window=$(wait_title "SMB$version") || { cat "$root/reopen-error" >&2; exit 1; }
  xdotool windowfocus --sync "$window"
  xdotool key ctrl+s
  wait_title "SMB$version" >/dev/null
  grep -Fx 'address=server.example' "$profile"
  xdotool key ctrl+q
  wait "$pid"
  pid=
done
