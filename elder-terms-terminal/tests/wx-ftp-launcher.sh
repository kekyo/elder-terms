#!/bin/bash
# Edit, inherit, create, and reopen FTP and FTPS profiles in the shared launcher.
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
mkdir "$temp/connections"
cat > "$temp/global.ini" <<'INI'
[ftp]
port=2121
certificate_error_action=prompt
INI
cat > "$temp/connections/FTP.ini" <<'INI'
# Keep FTP comment
[general]
type=ftp
[ftp]
address=old.example
username=alice
tls_mode=none
custom=keep
[terminal]
scrollback_lines=3210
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
  cat "$temp/error" >&2 || :
  return 1
}

"$binary" --launcher "$temp" > "$temp/output" 2> "$temp/error" &
pid=$!
window=$(wait_title FTP) || { cat "$temp/error" >&2; exit 1; }
xdotool windowfocus --sync "$window"
xdotool key ctrl+2 ctrl+a
xdotool type --clearmodifiers new.example
xdotool key ctrl+s
wait_title FTP >/dev/null
grep -Fx 'address=new.example' "$temp/connections/FTP.ini"
grep -Fx 'custom=keep' "$temp/connections/FTP.ini"
grep -Fx 'scrollback_lines=3210' "$temp/connections/FTP.ini"
grep -Fx '# Keep FTP comment' "$temp/connections/FTP.ini"
if grep -q '^port=' "$temp/connections/FTP.ini"; then
  echo 'Inherited FTP port became explicit' >&2
  exit 1
fi

xdotool key ctrl+q
wait "$pid"
pid=
mkdir -p "$temp/new/connections"
cp "$temp/global.ini" "$temp/new/global.ini"
"$binary" --launcher "$temp/new" > "$temp/new-output" 2> "$temp/new-error" &
pid=$!
window=$(wait_title 'New connection') || { cat "$temp/new-error" >&2; exit 1; }
xdotool windowfocus --sync "$window"
xdotool key ctrl+1
xdotool type --clearmodifiers FTPS
for _ in {1..5}; do xdotool key ctrl+4 Down; done
xdotool key ctrl+2
xdotool type --clearmodifiers secure.example
xdotool key Tab Tab Tab ctrl+a # Inherit, IP scan, port
xdotool type --clearmodifiers 990
xdotool key Tab Tab ctrl+a
xdotool type --clearmodifiers bob
xdotool key Tab Tab ctrl+a
xdotool type --clearmodifiers active
xdotool key Tab Tab ctrl+a
xdotool type --clearmodifiers "$temp/local-files"
xdotool key Tab Tab ctrl+a
xdotool type --clearmodifiers /uploads
xdotool key Tab Tab ctrl+a
xdotool type --clearmodifiers invalid-tls
xdotool key ctrl+s
wait_title 'Invalid settings' >/dev/null
[[ ! -e $temp/new/connections/FTPS.ini ]]
xdotool key ctrl+a
xdotool type --clearmodifiers implicit
# Inherited TLS versions and compatibility have no active reset. AUTH order is disabled.
xdotool key Tab Tab Tab Tab Tab ctrl+a
xdotool type --clearmodifiers invalid-action
xdotool key ctrl+s
wait_title 'Invalid settings' >/dev/null
[[ ! -e $temp/new/connections/FTPS.ini ]]
xdotool key ctrl+a
xdotool type --clearmodifiers reject
xdotool key ctrl+s
wait_title FTPS >/dev/null
profile="$temp/new/connections/FTPS.ini"
grep -Fx 'type=ftp' "$profile"
grep -Fx 'address=secure.example' "$profile"
grep -Fx 'port=990' "$profile"
grep -Fx 'username=bob' "$profile"
grep -Fx 'tls_mode=implicit' "$profile"
grep -Fx 'certificate_error_action=reject' "$profile"
grep -Fx "local_directory=$temp/local-files" "$profile"
grep -Fx 'remote_directory=/uploads' "$profile"
grep -Fx 'data_connection_mode=active' "$profile"
xdotool key ctrl+q
wait "$pid"
pid=

"$binary" --launcher "$temp/new" > "$temp/reopen-output" 2> "$temp/reopen-error" &
pid=$!
window=$(wait_title FTPS) || { cat "$temp/reopen-error" >&2; exit 1; }
xdotool windowfocus --sync "$window"
xdotool key ctrl+s
wait_title FTPS >/dev/null
grep -Fx 'tls_mode=implicit' "$profile"
grep -Fx 'certificate_error_action=reject' "$profile"
xdotool key ctrl+q
wait "$pid"
pid=
