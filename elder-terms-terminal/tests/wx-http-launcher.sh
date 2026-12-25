#!/bin/bash
# Save and reopen HTTP, HTTPS, and WebDAV settings in the shared launcher.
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
mkdir -p "$temp/http/connections" "$temp/webdav/connections"
cat > "$temp/http/global.ini" <<'INI'
[http]
certificate_error_action=prompt
INI
cat > "$temp/webdav/global.ini" <<'INI'
[webdav]
port=8443
INI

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

start_new() {
  "$binary" --launcher "$1" > "$temp/launcher.out" 2> "$temp/launcher.err" &
  pid=$!
  window=$(wait_title 'New connection') || { cat "$temp/launcher.err" >&2; exit 1; }
  xdotool windowfocus --sync "$window"
}
close_launcher() {
  xdotool key ctrl+q
  wait "$pid"
  pid=
}
next_field() { xdotool key Tab Tab ctrl+a; }
select_kind() {
  local index=$1
  for ((step=0; step<index; step++)); do xdotool key ctrl+4 Down; done
  xdotool key ctrl+2
}

start_new "$temp/http"
xdotool key ctrl+1
xdotool type --clearmodifiers HTTPS
select_kind 5
xdotool type --clearmodifiers invalid-url
xdotool key ctrl+s
wait_title 'Invalid settings' >/dev/null
[[ ! -e $temp/http/connections/HTTPS.ini ]]
xdotool key ctrl+a
xdotool type --clearmodifiers https://example.test/files/
next_field # start_url
xdotool type --clearmodifiers start.html
next_field # authentication
xdotool type --clearmodifiers basic
next_field # username
xdotool type --clearmodifiers alice
xdotool key ctrl+s
wait_title HTTPS >/dev/null
http_profile="$temp/http/connections/HTTPS.ini"
grep -Fx 'type=http' "$http_profile"
grep -Fx 'base_url=https://example.test/files/' "$http_profile"
grep -Fx 'start_url=start.html' "$http_profile"
grep -Fx 'authentication=basic' "$http_profile"
grep -Fx 'username=alice' "$http_profile"
if grep -q '^certificate_error_action=' "$http_profile"; then
  echo 'Inherited HTTP certificate policy became explicit' >&2
  exit 1
fi
close_launcher

"$binary" --launcher "$temp/http" > "$temp/reopen-http.out" 2> "$temp/reopen-http.err" &
pid=$!
window=$(wait_title HTTPS) || { cat "$temp/reopen-http.err" >&2; exit 1; }
xdotool windowfocus --sync "$window"
xdotool key ctrl+s
wait_title HTTPS >/dev/null
grep -Fx 'base_url=https://example.test/files/' "$http_profile"
close_launcher

start_new "$temp/webdav"
xdotool key ctrl+1
xdotool type --clearmodifiers WebDAV
select_kind 6
xdotool type --clearmodifiers invalid-scheme
xdotool key ctrl+s
wait_title 'Invalid settings' >/dev/null
[[ ! -e $temp/webdav/connections/WebDAV.ini ]]
xdotool key ctrl+a
xdotool type --clearmodifiers http
next_field # address
xdotool type --clearmodifiers dav.example.test
xdotool key Tab Tab Tab ctrl+a # Inherit, IP scan, inherited port
xdotool key Tab ctrl+a # base_path; the inherited port has no active reset button
xdotool type --clearmodifiers /collection/
next_field # authentication
xdotool type --clearmodifiers digest
next_field # username
xdotool type --clearmodifiers bob
xdotool key ctrl+s
wait_title WebDAV >/dev/null
dav_profile="$temp/webdav/connections/WebDAV.ini"
grep -Fx 'type=webdav' "$dav_profile"
grep -Fx 'scheme=http' "$dav_profile"
grep -Fx 'address=dav.example.test' "$dav_profile"
grep -Fx 'base_path=/collection/' "$dav_profile"
grep -Fx 'authentication=digest' "$dav_profile"
grep -Fx 'username=bob' "$dav_profile"
if grep -q '^port=' "$dav_profile"; then
  echo 'Inherited WebDAV port became explicit' >&2
  exit 1
fi
close_launcher

"$binary" --launcher "$temp/webdav" > "$temp/reopen-dav.out" 2> "$temp/reopen-dav.err" &
pid=$!
window=$(wait_title WebDAV) || { cat "$temp/reopen-dav.err" >&2; exit 1; }
xdotool windowfocus --sync "$window"
xdotool key ctrl+s
wait_title WebDAV >/dev/null
grep -Fx 'address=dav.example.test' "$dav_profile"
close_launcher
