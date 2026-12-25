#!/bin/bash
# Exercise two SSH shells and one SFTP browser inside a private nested Weston.
set -euo pipefail

binary=$(realpath "$1")
temp=$(mktemp -d)
weston=
server=
terminal=
cleanup() {
  local result=$?
  if [[ -n $terminal ]]; then kill "$terminal" 2>/dev/null || :; fi
  if [[ -n $server ]]; then kill -- "-$server" 2>/dev/null || :; fi
  if [[ -n $weston ]]; then kill "$weston" 2>/dev/null || :; fi
  if ((result)); then
    echo "Wayland SSH/SFTP test failed" >&2
    if [[ ${KEEP_WAYLAND_TEST_LOGS:-0} == 1 ]]; then echo "Logs: $temp" >&2; fi
    tail -35 "$temp/terminal.err" "$temp/server.log" "$temp/weston.log" 2>/dev/null >&2 || :
  fi
  if [[ ${KEEP_WAYLAND_TEST_LOGS:-0} != 1 ]]; then
    rm -rf -- "$temp"
  fi
}
trap cleanup EXIT

export XDG_RUNTIME_DIR="$temp" XDG_CONFIG_HOME="$temp/config" XDG_DATA_HOME="$temp/data"
export GIO_USE_VFS=local GSETTINGS_BACKEND=memory NO_AT_BRIDGE=1
export DBUS_SESSION_BUS_ADDRESS="unix:path=$temp/no-bus" GTK_USE_PORTAL=0
cat > "$temp/weston.ini" <<'CONFIG'
[shell]
panel-position=none
locking=false
[output]
name=X1
mode=1280x810
scale=1
CONFIG
weston --backend=x11 --renderer=pixman --config="$temp/weston.ini" \
  --socket=ssh-probe --output-count=1 --idle-time=0 >"$temp/weston.log" 2>&1 &
weston=$!
timeout 15 bash -c 'until grep -q "Output .*X1.*enabled" "$1"; do sleep .05; done' \
  _ "$temp/weston.log"
output=$(xwininfo -root -tree | awk '/Weston Compositor - X1/{print $1; exit}')
[[ -n $output ]]
xdotool windowmove "$output" 0 0 windowfocus --sync "$output" mousemove 400 300 click 1

mkdir -m 700 "$temp/home"
mkdir "$temp/local" "$temp/remote"
head -c 168035 /dev/urandom >"$temp/local/転送.bin"
ssh-keygen -q -t ed25519 -N '' -f "$temp/host" >/dev/null
ssh-keygen -q -t ed25519 -N '' -f "$temp/client" >/dev/null
cp "$temp/client.pub" "$temp/authorized_keys"
chmod 600 "$temp/authorized_keys"
cat >"$temp/login" <<LOGIN
#!/bin/sh
if [ "\${SSH_ORIGINAL_COMMAND% }" = /usr/lib/openssh/sftp-server ]; then
  echo "\$SSH_CONNECTION" >> "$temp/sftp-connection"
  exec /usr/lib/openssh/sftp-server -d "$temp/remote"
fi
if ! mkdir "$temp/first-shell" 2>/dev/null; then
  echo "\$SSH_CONNECTION" > "$temp/second-shell-connection"
  echo \$\$ > "$temp/second-session-pid"
  printf '\033]2;ssh-second\007'
  while IFS= read -r line; do
    printf '%s\n' "\$line" >> "$temp/second-input"
    printf '\033]2;second-%s\007' "\$line"
  done
  exit
fi
echo "\$SSH_CONNECTION" > "$temp/shell-connection"
echo \$\$ > "$temp/session-pid"
printf '\033]2;ssh-ready\007'
while IFS= read -r line; do
  printf '%s\n' "\$line" >> "$temp/input"
  printf '\033]2;ssh-%s\007' "\$line"
done
LOGIN
chmod 700 "$temp/login"
cat >"$temp/sshd_config" <<CONFIG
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
  "EXEC:/usr/sbin/sshd -i -e -f $temp/sshd_config" >"$temp/server.log" 2>&1 &
server=$!
port=
for _ in {1..200}; do
  port=$(sed -n 's/.*listening on AF=2 127\.0\.0\.1:\([0-9][0-9]*\).*/\1/p' "$temp/server.log" | head -1)
  [[ -n $port ]] && break
  kill -0 "$server" || exit 1
  sleep .05
done
[[ -n $port ]]
printf '[127.0.0.1]:%s %s\n' "$port" "$(cat "$temp/host.pub")" >"$temp/known_hosts"
cat >"$temp/ssh.ini" <<PROFILE
[general]
type=ssh
[ssh]
address=127.0.0.1
port=$port
username=$(id -un)
identity_file=$temp/client
terminal_type=xterm-256color
[sftp]
local_directory=$temp/local
PROFILE

cd "$temp/local"
HOME="$temp/home" WAYLAND_DEBUG=client WAYLAND_DISPLAY=ssh-probe \
  GDK_BACKEND=wayland GDK_GL=disable "$binary" -c "$temp/ssh.ini" \
  "--test-ssh-known-hosts-file=$temp/known_hosts" \
  >"$temp/terminal.out" 2>"$temp/terminal.err" &
terminal=$!

wait_title() {
  timeout 20 bash -c 'until grep -Fq "set_title(\"$1\")" "$2"; do sleep .05; done' \
    _ "$1" "$temp/terminal.err"
}
open_sftp() {
  local previous
  previous=$(grep -Fc 'set_title("SFTP - elder-terms")' "$temp/terminal.err" || :)
  xdotool key ctrl+shift+f
  timeout 20 bash -c \
    'until [[ $(grep -Fc '\''set_title("SFTP - elder-terms")'\'' "$1" || :) -gt $2 ]]; do sleep .05; done' \
    _ "$temp/terminal.err" "$previous"
}
wait_input() {
  timeout 15 bash -c 'until grep -qsx "$1" "$2"; do sleep .05; done' \
    _ "$1" "$2"
}
send_line() {
  xdotool type --clearmodifiers "$1"
  xdotool key Return
  wait_input "$1" "$temp/input"
  wait_title "ssh-$1"
}
send_second_line() {
  xdotool type --clearmodifiers "$1"
  xdotool key Return
  wait_input "$1" "$temp/second-input"
  wait_title "second-$1"
}

# The current Linux SSH flow first asks for the configured user name.
for _ in {1..150}; do
  if grep -Fq 'set_title("ssh-ready")' "$temp/terminal.err"; then break; fi
  kill -0 "$terminal"
  xdotool key Return
  sleep .1
done
wait_title ssh-ready
xdotool mousemove 400 300 click 1
session_pid=$(cat "$temp/session-pid")
send_line before

open_sftp
xdotool key ctrl+1 Home ctrl+u
wait_title 'Uploaded - SFTP'
cmp "$temp/local/転送.bin" "$temp/remote/転送.bin"
cmp "$temp/shell-connection" "$temp/sftp-connection"
xdotool key ctrl+w
xdotool mousemove 400 300 click 1

xdotool key ctrl+shift+t
for _ in {1..150}; do
  if grep -Fq 'set_title("ssh-second")' "$temp/terminal.err"; then break; fi
  kill -0 "$terminal"
  xdotool key Return
  sleep .1
done
wait_title ssh-second
second_pid=$(cat "$temp/second-session-pid")
send_second_line second-before
xdotool key ctrl+Tab
send_line first-before

before_surfaces=$(grep -c 'get_toplevel(' "$temp/terminal.err")
# The left edge stays fixed in Weston. The tab list changes the frame width.
width=$(sed -n 's/.*set_window_geometry([^,]*, [^,]*, \([0-9]*\), .*/\1/p' "$temp/terminal.err" |tail -1)
xdotool mousemove "$((196+width-151))" 142 click 1
xdotool key Down Down Down Return
timeout 15 bash -c 'until [[ $(grep -c "get_toplevel(" "$1") -gt $2 ]]; do sleep .05; done' \
  _ "$temp/terminal.err" "$before_surfaces"
timeout 15 bash -c 'until [[ $(grep -Fc '\''set_title("ssh-first-before")'\'' "$1") -gt 1 ]]; do sleep .05; done' \
  _ "$temp/terminal.err"
# Weston places the new window according to its size. Find its origin
# from the pointer coordinates on the new surface, including GTK shadows.
geometry=$(sed -n 's/.*xdg_surface@\([0-9]*\)\.get_toplevel(.*/\1/p' "$temp/terminal.err" |tail -1)
surface=$(sed -n "s/.*get_xdg_surface(new id xdg_surface@$geometry, wl_surface@\([0-9]*\)).*/\1/p" "$temp/terminal.err" |tail -1)
timeout 8 bash -c 'until grep -Eq "wl_keyboard@.*enter\\(.*wl_surface@$1," "$2"; do sleep .05; done' _ "$surface" "$temp/terminal.err"
xdotool mousemove --sync 0 0
start=$((1+$(wc -l <"$temp/terminal.err")))
xdotool mousemove --sync 640 400
timeout 5 bash -c 'until tail -n +"$1" "$2" |grep -Eq "wl_pointer@.*enter\\(.*wl_surface@$3,"; do sleep .05; done' _ "$start" "$temp/terminal.err" "$surface"
read -r px py < <(tail -n +"$start" "$temp/terminal.err" |
  sed -n "s/.*enter(.*wl_surface@$surface, \([0-9]*\)\.[0-9]*, \([0-9]*\)\.[0-9]*).*/\1 \2/p" |tail -1)
read -r dx dy < <(sed -n "s/.*xdg_surface@$geometry.set_window_geometry(\([0-9]*\), \([0-9]*\), .*/\1 \2/p" "$temp/terminal.err" |tail -1)
left=$((640-px+dx))
top=$((400-py+dy))
send_line detached
[[ $(cat "$temp/session-pid") == "$session_pid" ]]
if ((left > 196)); then
  original_x=230
  detached_x=$((left+width-40))
else
  original_x=$((196+width-40))
  detached_x=$((left+34))
fi
xdotool mousemove "$original_x" 300 click 1
send_second_line second-detached
[[ $(cat "$temp/second-session-pid") == "$second_pid" ]]
xdotool mousemove "$detached_x" 300 click 1
original=$(sed -n 's/.*get_xdg_surface(.*wl_surface@\([0-9]*\)).*/\1/p' "$temp/terminal.err" |sed -n '1p')
start=$((1+$(wc -l <"$temp/terminal.err")))
xdotool mousemove "$((left+width-151))" "$((top+24))" click 1
xdotool key Down Down Return
timeout 15 bash -c 'until [[ $(grep -Fc '\''set_title("ssh-detached")'\'' "$1") -gt 1 ]]; do sleep .05; done' \
  _ "$temp/terminal.err"
# The title changes before the compositor returns keyboard focus.
timeout 8 bash -c 'until tail -n +"$1" "$2" |grep -Eq "wl_keyboard@.*enter\\(.*wl_surface@$3,"; do sleep .05; done' _ "$start" "$temp/terminal.err" "$original"
send_line returned
xdotool key ctrl+Tab
send_second_line second-returned
xdotool key ctrl+Tab

rm "$temp/local/転送.bin"
open_sftp
xdotool key ctrl+2 Home ctrl+d
wait_title 'Downloaded - SFTP'
cmp "$temp/local/転送.bin" "$temp/remote/転送.bin"
[[ $(sort -u "$temp/sftp-connection") == "$(cat "$temp/shell-connection")" ]]
xdotool key ctrl+w
xdotool mousemove 540 300 click 1
xdotool key ctrl+shift+w
xdotool key ctrl+shift+w
wait "$terminal"
terminal=
diff -u <(printf 'before\nfirst-before\ndetached\nreturned\n') <(sed '/^$/d' "$temp/input")
diff -u <(printf 'second-before\nsecond-detached\nsecond-returned\n') <(sed '/^$/d' "$temp/second-input")
