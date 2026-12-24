#!/bin/bash
# Request a password only after verifying the host, then return focus to the shell.
set -eu
temp=$(mktemp -d)
cleanup() {
  if [[ -n ${client:-} ]]; then kill "$client" 2>/dev/null || :; fi
  if [[ -n ${server:-} ]]; then kill -- "-$server" 2>/dev/null || :; fi
  rm -rf -- "$temp"
}
trap cleanup EXIT
ssh-keygen -q -t ed25519 -N '' -f "$temp/host" >/dev/null
mkfifo "$temp/port"
setsid "$2" --password-probe "$temp/host" >"$temp/port" &
server=$!
read -r -t 10 port <"$temp/port"
printf '[127.0.0.1]:%s %s\n' "$port" "$(cat "$temp/host.pub")" >"$temp/known_hosts"
cat >"$temp/ssh.ini" <<PROFILE
[general]
type=ssh
[ssh]
address=127.0.0.1
port=$port
username=test-user
PROFILE
wine "$1" -c "Z:$temp/ssh.ini" "--test-ssh-known-hosts-file=Z:$temp/known_hosts" 2>"$temp/client.log" &
client=$!
focus() {
  for _ in {1..300}; do
    if window=$(xdotool search --onlyvisible --name "^$1$" 2>/dev/null); then
      xdotool windowfocus --sync "$window"
      return
    fi
    kill -0 "$client" 2>/dev/null || { cat "$temp/client.log" >&2; exit 1; }
    sleep .05
  done
  cat "$temp/client.log" >&2
  exit 1
}
focus 'SSH password'
xdotool type --clearmodifiers test-password
xdotool key Return
focus ssh-password-ready
xdotool key x
focus 'Disconnected - elder-terms'
xdotool key ctrl+shift+w
wait "$client"
client=
wait "$server"
server=
! grep -q 'test-password' "$temp/ssh.ini" "$temp/client.log"
