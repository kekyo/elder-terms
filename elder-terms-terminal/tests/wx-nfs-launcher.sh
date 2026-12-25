#!/bin/bash
# Create, validate, edit, and reopen NFS profiles.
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
wine_mode=false
if [[ $binary == *.exe ]]; then
  wine_mode=true
  export WINEPREFIX="$temp/wine"
  WINEDEBUG=-all wineboot -u >/dev/null 2>&1
fi

launch() {
  if $wine_mode; then
    exec env WINEDEBUG=-all wine "$binary" --launcher "Z:$1"
  else
    exec "$binary" --launcher "$1"
  fi
}

wait_title() {
  local expected=$1
  for _ in {1..400}; do
    local found
    if $wine_mode; then
      found=$(xdotool search --onlyvisible --all --name "^$expected - elder-terms$" 2>/dev/null | head -1 || :)
    else
      found=$(xdotool search --onlyvisible --all --pid "$pid" --name "^$expected - elder-terms$" 2>/dev/null | head -1 || :)
    fi
    if [[ -n $found ]]; then printf '%s\n' "$found"; return 0; fi
    kill -0 "$pid" 2>/dev/null || return 1
    sleep 0.05
  done
  for id in $(xdotool search --onlyvisible --all 2>/dev/null || :); do
    xdotool getwindowname "$id" >&2 || :
  done
  return 1
}

wait_file_line() {
  local file=$1 line=$2
  for _ in {1..400}; do
    if [[ -e $file ]] && grep -Fxq "$line" "$file"; then return 0; fi
    kill -0 "$pid" 2>/dev/null || return 1
    sleep 0.05
  done
  return 1
}

for version in 2 3 4.0; do
  root="$temp/$version"
  mkdir -p "$root/connections"
  cat > "$root/global.ini" <<'INI'
[nfs]
nfs_port=2049
INI
  launch "$root" > "$root/output" 2> "$root/error" &
  pid=$!
  window=$(wait_title 'New connection') || { cat "$root/error" >&2; exit 1; }
  xdotool windowfocus --sync "$window"
  xdotool key ctrl+1
  xdotool type --clearmodifiers "NFS$version"
  for _ in {1..8}; do xdotool key ctrl+4 Down; done
  xdotool key ctrl+2
  if [[ $version == 3 ]]; then
    xdotool type --clearmodifiers invalid-version
    xdotool key ctrl+s
    wait_title 'Invalid settings' >/dev/null
    [[ ! -e $root/connections/NFS3.ini ]]
    xdotool key ctrl+a
  fi
  xdotool type --clearmodifiers "$version"
  xdotool key Tab Tab ctrl+a
  xdotool type --clearmodifiers server.example
  xdotool key ctrl+s
  wait_title "NFS$version" >/dev/null
  profile="$root/connections/NFS$version.ini"
  grep -Fx 'type=nfs' "$profile"
  grep -Fx "version=$version" "$profile"
  grep -Fx 'address=server.example' "$profile"
  if grep -q '^nfs_port=' "$profile"; then
    echo 'Inherited NFS port became explicit' >&2
    exit 1
  fi
  xdotool key ctrl+q
  wait "$pid"
  pid=

  launch "$root" > "$root/reopen-output" 2> "$root/reopen-error" &
  pid=$!
  window=$(wait_title "NFS$version") || { cat "$root/reopen-error" >&2; exit 1; }
  xdotool windowfocus --sync "$window"
  xdotool key ctrl+2 Tab Tab ctrl+a
  xdotool type --clearmodifiers edited.example
  xdotool key ctrl+s
  wait_file_line "$profile" 'address=edited.example'
  grep -Fx 'address=edited.example' "$profile"
  grep -Fx "version=$version" "$profile"
  xdotool key ctrl+q
  wait "$pid"
  pid=
done
