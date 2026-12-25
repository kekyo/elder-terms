#!/bin/bash
# One authenticated SSH shell must keep receiving input after a frame move.
set -euo pipefail

binary=$(realpath "$1")
sftp=false
if [[ ${2:-} == --sftp || ${2:-} == --orphan-sftp ]]; then sftp=true; fi
standalone=false
if [[ ${2:-} == --standalone-sftp ]]; then standalone=true; fi
passphrase=
if [[ ${2:-} == --encrypted ]]; then passphrase=temporary; fi
wine_mode=false
[[ $binary == *.exe ]] && wine_mode=true
temp=$(mktemp -d)
export XDG_CONFIG_HOME="$temp/config"
source "$(dirname "$0")/wx-terminal-menu.sh"
server_pid=
terminal_pid=
paused=
cleanup() {
  if [[ -n $paused ]]; then kill -CONT "$paused" 2>/dev/null || :; fi
  if [[ -n ${gateway_pid:-} ]]; then kill -- "-$gateway_pid" 2>/dev/null || :; fi
  if [[ -n $terminal_pid ]]; then kill "$terminal_pid" 2>/dev/null || :; fi
  if [[ -n $server_pid ]]; then kill -- "-$server_pid" 2>/dev/null || :; fi
  rm -rf -- "$temp"
}
trap cleanup EXIT

mkdir -m 700 "$temp/home"
ssh-keygen -q -t ed25519 -N '' -f "$temp/host" >/dev/null
ssh-keygen -q -t ed25519 -N "$passphrase" -f "$temp/client" >/dev/null
cp "$temp/client.pub" "$temp/authorized_keys"
chmod 600 "$temp/authorized_keys"
cat > "$temp/login" <<LOGIN
#!/bin/sh
# OpenSSH can append a space when there are no subsystem arguments.
if [ "\${SSH_ORIGINAL_COMMAND% }" = /usr/lib/openssh/sftp-server ]; then
  echo "\$SSH_CONNECTION" >> "$temp/sftp-connection"
  echo \$\$ > "$temp/sftp-pid"
  exec /usr/lib/openssh/sftp-server -d "$temp/remote"
fi
if ! mkdir "$temp/first-shell" 2>/dev/null; then
  printf '\033]2;ssh-second\007'
  while IFS= read -r line; do
    if [ -n "\$line" ]; then printf '%s\n' "\$line" >> "$temp/second-input"; fi
  done
  exit
fi
echo "\$SSH_CONNECTION" >> "$temp/shell-connection"
printf '\033]2;ssh-ready\007'
echo \$\$ > "$temp/session-pid"
while IFS= read -r line; do
  if [ -n "\$line" ]; then printf '%s\n' "\$line" >> "$temp/input"; fi
done
LOGIN
chmod 700 "$temp/login"
cat > "$temp/sshd_config" <<CONFIG
HostKey $temp/host
PidFile none
AuthorizedKeysFile $temp/authorized_keys
AuthenticationMethods publickey
PubkeyAuthentication yes
PasswordAuthentication no
KbdInteractiveAuthentication no
UsePAM no
PermitRootLogin no
AllowUsers $(id -un)
LogLevel ERROR
PrintMotd no
PrintLastLog no
AllowTcpForwarding no
X11Forwarding no
PermitTTY yes
StrictModes no
UseDNS no
ForceCommand $temp/login
Subsystem sftp /usr/lib/openssh/sftp-server
CONFIG
setsid socat -d -d TCP-LISTEN:0,bind=127.0.0.1,reuseaddr,fork \
  "EXEC:/usr/sbin/sshd -i -e -f $temp/sshd_config" \
  2> "$temp/server.log" &
server_pid=$!
port=
for _ in {1..200}; do
  port=$(sed -n 's/.*listening on AF=2 127\.0\.0\.1:\([0-9][0-9]*\).*/\1/p' "$temp/server.log" | head -1)
  [[ -n $port ]] && break
  kill -0 "$server_pid" 2>/dev/null || { cat "$temp/server.log" >&2; exit 1; }
  sleep 0.05
done
[[ -n $port ]]
printf '[127.0.0.1]:%s %s\n' "$port" "$(cat "$temp/host.pub")" > "$temp/known_hosts"
identity_file=$temp/client
known_hosts_file=$temp/known_hosts
profile_path=$temp/ssh.ini
if $wine_mode; then
  identity_file=Z:$identity_file
  known_hosts_file=Z:$known_hosts_file
  profile_path=Z:$profile_path
fi
cat > "$temp/ssh.ini" <<PROFILE
[general]
type=ssh
[ssh]
address=127.0.0.1
port=$port
username=$(id -un)
identity_file=$identity_file
terminal_type=xterm-256color
PROFILE

if [[ ${2:-} == --gateway ]]; then
  source "$(dirname "$0")/wx-terminal-ssh-gateway.sh"
  start_gateway "$temp/ssh.ini"
fi
export NO_AT_BRIDGE=1
if $sftp; then
  mkdir "$temp/local" "$temp/remote"
  head -c 168035 /dev/urandom >"$temp/local/転送.bin"
  printf '[sftp]\nlocal_directory=%s/local\nremote_directory=.\n' "$temp" >> "$temp/ssh.ini"
  cd "$temp/local"
elif $standalone; then
  mkdir "$temp/local" "$temp/remote" "$temp/remote/upload"
  head -c 168035 /dev/urandom >"$temp/local/転送.bin"
  sed -i 's/type=ssh/type=sftp/' "$temp/ssh.ini"
  printf '[transfer]\nbase_path=%s/local\n[sftp]\nremote_directory=%s/remote/upload\n' "$temp" "$temp" >> "$temp/ssh.ini"
fi
if $wine_mode; then
  wine "$binary" -c "$profile_path" \
    "--test-ssh-known-hosts-file=$known_hosts_file" \
    > "$temp/terminal.out" 2> "$temp/terminal.err" &
else
  HOME="$temp/home" "$binary" -c "$profile_path" \
    "--test-ssh-known-hosts-file=$known_hosts_file" \
    > "$temp/terminal.out" 2> "$temp/terminal.err" &
fi
terminal_pid=$!
if $standalone; then
  for _ in {1..120}; do
    browser=$(xdotool search --onlyvisible --name '^SFTP - elder-terms$' 2>/dev/null | head -1 || :)
    if [[ -n $browser ]]; then break; fi
    kill -0 "$terminal_pid" 2>/dev/null || { cat "$temp/terminal.err" >&2; exit 1; }
    prompt=$(xdotool search --onlyvisible --all --pid "$terminal_pid" --name 'SSH|[Uu]ser' 2>/dev/null | head -1 || :)
    if [[ -n $prompt ]]; then xdotool windowfocus --sync "$prompt" key Return; fi
    sleep .06
  done
  if [[ -z $browser ]]; then cat "$temp/terminal.err" >&2; exit 1; fi
  [[ ! -d $temp/first-shell && -s $temp/sftp-pid ]]
  xdotool windowfocus --sync "$browser" key ctrl+1 Home ctrl+u
  timeout 10 xdotool search --sync --onlyvisible --name '^Uploaded - SFTP$' >/dev/null
  cmp "$temp/local/転送.bin" "$temp/remote/upload/転送.bin"
  xdotool key ctrl+w
  wait "$terminal_pid"
  terminal_pid=
  exit 0
fi
if [[ -n $passphrase ]]; then
  prompt=$(timeout 18 xdotool search --sync --onlyvisible --name '^SSH key passphrase$' | head -1)
  xdotool windowfocus --sync "$prompt"
  xdotool type --clearmodifiers "$passphrase"
  xdotool key Return
fi
if ! $wine_mode; then
  main_window=$(timeout 15 xdotool search --sync --onlyvisible --name '^elder-terms$' | head -1)
  xdotool windowfocus --sync "$main_window"
fi
window=
for _ in {1..300}; do
  window=$(xdotool search --onlyvisible --name '^ssh-ready$' 2>/dev/null | head -1 || :)
  [[ -n $window ]] && break
  kill -0 "$terminal_pid" 2>/dev/null || { cat "$temp/terminal.err" >&2; exit 1; }
  if ! $wine_mode; then
    # The Linux SSH transport asks for the configured user name first.
    xdotool key Return
  fi
  sleep 0.05
done
[[ -n $window ]]
xdotool windowfocus --sync "$window"
xdotool type --clearmodifiers before
xdotool key Return
for _ in {1..200}; do
  [[ -f $temp/input && $(cat "$temp/input") == before ]] && break
  sleep 0.05
done
[[ $(cat "$temp/input") == before ]]
if [[ -n ${gateway_pid:-} ]]; then grep -q "direct-tcpip" "$temp/gateway.log"; fi
session_pid=$(cat "$temp/session-pid")
activate() {
  xdotool windowraise "$1" windowfocus --sync "$1"
  # With no X11 window manager, focus alone does not activate a Wine frame.
  if $wine_mode; then xdotool mousemove --window "$1" 165 118 click 1; fi
}
if $sftp; then
  xdotool key ctrl+shift+f
  browser=$(timeout 10 xdotool search --sync --onlyvisible --name '^SFTP - elder-terms$' | head -1)
  cmp "$temp/shell-connection" "$temp/sftp-connection"
  if [[ ${2:-} == --orphan-sftp ]]; then
    activate "$window"
    xdotool key ctrl+shift+w
    timeout 10 bash -c 'while xdotool getwindowname "$1" >/dev/null 2>&1; do sleep .05; done' _ "$window"
    activate "$browser"
    xdotool key ctrl+1 Home ctrl+u
    timeout 10 xdotool search --sync --onlyvisible --name '^Uploaded - SFTP$' >/dev/null
    cmp "$temp/local/転送.bin" "$temp/remote/転送.bin"
    cmp "$temp/shell-connection" "$temp/sftp-connection"
    xdotool key ctrl+w
    wait "$terminal_pid"
    terminal_pid=
    exit 0
  fi
  activate "$browser"
  paused=$(cat "$temp/sftp-pid")
  kill -STOP "$paused"
  xdotool key ctrl+1 Home ctrl+u
  timeout 10 xdotool search --sync --onlyvisible --name '^Working - SFTP$' >/dev/null
  xdotool key ctrl+k
  kill -CONT "$paused"
  paused=
  timeout 10 xdotool search --sync --onlyvisible --name '^Canceled - SFTP$' >/dev/null
  [[ -z $(ls -A "$temp/remote") ]]
  xdotool key F5
  timeout 10 xdotool search --sync --onlyvisible --name '^SFTP - elder-terms$' >/dev/null
  [[ $(sort -u "$temp/sftp-connection") == "$(cat "$temp/shell-connection")" ]]
  # Leave a transfer outstanding while the owning SSH tab changes top-level
  # window twice. The other tab must keep its own transport and focus.
  activate "$window"
  xdotool key ctrl+shift+t
  for _ in {1..200}; do
    if xdotool search --onlyvisible --name '^ssh-second$' >/dev/null 2>&1; then break; fi
    if ! $wine_mode; then xdotool key Return; fi
    sleep 0.05
  done
  [[ $(xdotool search --onlyvisible --name '^ssh-second$' | head -1) == "$window" ]]
  xdotool key ctrl+Tab
  timeout 10 xdotool search --sync --onlyvisible --name '^ssh-ready$' >/dev/null
  activate "$browser"
  paused=$(cat "$temp/sftp-pid")
  kill -STOP "$paused"
  xdotool key ctrl+1 Home ctrl+u
  timeout 10 xdotool search --sync --onlyvisible --name '^Working - SFTP$' >/dev/null
  activate "$window"
  wx_terminal_application_action "$window" move
  [[ $(timeout 10 xdotool search --sync --onlyvisible --name '^ssh-second$' | head -1) == "$window" ]]
  other=$(timeout 10 xdotool search --sync --onlyvisible --name '^ssh-ready$' | head -1)
  [[ $other != "$window" ]]
  activate "$other"
  coproc AWAY { timeout 12 xprop -spy -id "$other" WM_NAME; }
  away_pid=$AWAY_PID
  read -r _ <&"${AWAY[0]}"
  wx_terminal_application_action "$other" move
  wait "$away_pid"
  [[ $(timeout 10 xdotool search --sync --onlyvisible --name '^ssh-ready$' | head -1) == "$window" ]]
  kill -CONT "$paused"
  paused=
  timeout 10 xdotool search --sync --onlyvisible --name '^Uploaded - SFTP$' >/dev/null
  cmp "$temp/local/転送.bin" "$temp/remote/転送.bin"
  mv "$temp/local/転送.bin" "$temp/reference"
  activate "$window"
  xdotool key ctrl+Tab
  timeout 10 xdotool search --sync --onlyvisible --name '^ssh-second$' >/dev/null
  xdotool type --clearmodifiers independent
  xdotool key Return
  timeout 10 bash -c 'until grep -qsx independent "$1"; do sleep .05; done' _ "$temp/second-input"
  xdotool key ctrl+shift+w
  timeout 10 xdotool search --sync --onlyvisible --name '^ssh-ready$' >/dev/null
  [[ $(sort -u "$temp/sftp-connection") == "$(cat "$temp/shell-connection")" ]]
fi
coproc ORIGINAL { timeout 12 xprop -spy -id "$window" WM_NAME; }
original_pid=$ORIGINAL_PID
read -r _ <&"${ORIGINAL[0]}"
wx_terminal_application_action "$window" move
wait "$original_pid"
window=$(xdotool search --sync --onlyvisible --name '^ssh-ready$' | head -1)
xdotool windowfocus --sync "$window"
xdotool type --clearmodifiers after
xdotool key Return
for _ in {1..200}; do
  [[ -f $temp/input && $(wc -l < "$temp/input") == 2 ]] && break
  sleep 0.05
done
diff -u <(printf 'before\nafter\n') "$temp/input"
[[ $(cat "$temp/session-pid") == "$session_pid" ]]
if $sftp; then
  activate "$browser"
  xdotool key ctrl+2 Home ctrl+d
  timeout 10 xdotool search --sync --onlyvisible --name '^Downloaded - SFTP$' >/dev/null
  cmp "$temp/reference" "$temp/local/転送.bin"
  printf 'keep existing destination' >"$temp/local/転送.bin"
  xdotool key ctrl+2 Home ctrl+d
  if $wine_mode; then
    timeout 10 xdotool search --sync --onlyvisible --name '^Transfer failed - SFTP$' >/dev/null
  else
    prompt=$(timeout 10 xdotool search --sync --onlyvisible --name '^Destination already exists$' | head -1)
    activate "$prompt"
    xdotool key Escape
    timeout 10 xdotool search --sync --onlyvisible --name '^Canceled - SFTP$' >/dev/null
    activate "$browser"
  fi
  [[ $(cat "$temp/local/転送.bin") == 'keep existing destination' ]]
  xdotool key ctrl+w
  activate "$window"
fi
xdotool key --clearmodifiers ctrl+shift+w
wait "$terminal_pid"
terminal_pid=
