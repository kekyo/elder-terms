#!/bin/bash
# Use the same loopback server for native GTK and MinGW clients.
set -euo pipefail
binary=$(realpath "$1")
server=$(realpath "$2")
mode=${3:-none}
decision=${4:-approve}
temp=$(mktemp -d)
client=
listener=
gateway_pid=
cleanup() {
  local status=$?
  if ((status)); then
    tail -n 12 "$temp/server.log" "$temp/client.log" >&2 || :
    if [[ -f $temp/gateway.log ]]; then tail -n 18 "$temp/gateway.log" >&2 || :; fi
    while read -r window; do xdotool getwindowname "$window" >&2 || :; done \
      < <(xdotool search --onlyvisible --name . 2>/dev/null || :)
  fi
  if [[ -n $client ]]; then kill "$client" 2>/dev/null || :; fi
  if [[ -n $listener ]]; then kill "$listener" 2>/dev/null || :; fi
  if [[ -n $gateway_pid ]]; then kill -- "-$gateway_pid" 2>/dev/null || :; fi
  rm -rf "$temp"
}
trap cleanup EXIT
mkdir -p "$temp/local" "$temp/remote/home" "$temp/home"
head -c 168035 /dev/urandom >"$temp/local/転送.bin"
if [[ $decision == tree ]]; then
  mkdir -p "$temp/local/folder/sub" "$temp/local/folder/empty"
  printf 'nested' > "$temp/local/folder/sub/one.txt"
  printf 'two' > "$temp/local/two.txt"
  cp -a "$temp/local" "$temp/expected"
fi
options=(--trace)
if [[ $decision == cancel ]]; then options+=(--hold-upload); fi
service=FTP
if [[ $mode != none ]]; then
  service=FTPS
  address=127.0.0.1
  if [[ $decision == mismatch ]]; then address=127.0.0.2; fi
  openssl req -newkey rsa:2048 -x509 -nodes -days 1 -subj /CN=localhost \
    -addext "subjectAltName=IP:$address" -keyout "$temp/key" -out "$temp/cert" 2>/dev/null
  options+=("--tls=$mode" "--cert=$temp/cert" "--key=$temp/key")
fi
coproc FTP { exec "$server" "$temp/remote" "${options[@]}" 2>"$temp/server.log"; }
listener=$FTP_PID
read -r -t 10 ready port <&"${FTP[0]}"
[[ $ready == READY ]]
prefix=
launch=("$binary")
if [[ $binary == *.exe ]]; then
  prefix=Z:
  launch=(wine "$binary")
else
  export HOME="$temp/home"
fi
cat >"$temp/profile.ini" <<PROFILE
[general]
type=ftp
[ftp]
address=127.0.0.1
port=$port
username=alice
local_directory=$prefix$temp/local
remote_directory=/home
tls_mode=$mode
PROFILE
if [[ $decision == trusted ]]; then
  printf 'ca_file=%s\ncertificate_error_action=reject\n' "$prefix$temp/cert" >> "$temp/profile.ini"
else
  if [[ $decision == mismatch ]]; then echo "ca_file=$prefix$temp/cert" >> "$temp/profile.ini"; fi
  echo 'certificate_error_action=prompt' >> "$temp/profile.ini"
fi
if [[ $decision == login || $decision == anonymous ]]; then
  sed -i 's/^username=.*/username=wrong/' "$temp/profile.ini"
fi
if [[ $decision == gateway ]]; then
  mkdir -m 700 "$temp/runtime" "$temp/config"
  export XDG_RUNTIME_DIR="$temp/runtime" XDG_CONFIG_HOME="$temp/config" GDK_BACKEND=x11
  source "$(dirname "$0")/wx-terminal-ssh-gateway.sh"
  # Passive FTP allocates a separate loopback port for each data connection.
  start_gateway "$temp/profile.ini" '*'
fi
export NO_AT_BRIDGE=1
extra=()
if [[ $decision == gateway ]]; then extra+=("--test-ssh-known-hosts-file=$prefix$temp/known_hosts"); fi
"${launch[@]}" -c "$prefix$temp/profile.ini" "${extra[@]}" 2>"$temp/client.log" &
client=$!
focus_window() {
  local window
  window=$(timeout 15 xdotool search --sync --onlyvisible --name "^$1$" |head -1)
  xdotool windowfocus --sync "$window"
}
if [[ $decision == gateway ]]; then
  password_window= ssh_window= certificate_window= ready_window=
  for _ in {1..400}; do
    ready_window=$(xdotool search --onlyvisible --name "^$service - elder-terms$" 2>/dev/null | head -1 || :)
    [[ -n $ready_window ]] && break
    window=$(xdotool search --onlyvisible --name '^FTP password$' 2>/dev/null | head -1 || :)
    if [[ -n $window && $window != "$password_window" ]]; then
      password_window=$window
      xdotool windowfocus --sync "$window"
      xdotool type --clearmodifiers secret
      xdotool key Return
    fi
    window=$(xdotool search --onlyvisible --name '^SSH proxy: SSH Authentication$' 2>/dev/null | head -1 || :)
    if [[ -n $window && $window != "$ssh_window" ]]; then
      ssh_window=$window
      xdotool windowfocus --sync "$window" key Return
    fi
    window=$(xdotool search --onlyvisible --name '^Certificate verification$' 2>/dev/null | head -1 || :)
    if [[ -n $window && $window != "$certificate_window" ]]; then
      certificate_window=$window
      xdotool windowfocus --sync "$window" key Tab Return
    fi
    sleep .05
  done
  [[ -n $ready_window ]]
else
  focus_window 'FTP password'
  if [[ $decision == login ]]; then
    xdotool key shift+Tab ctrl+a
    xdotool type --clearmodifiers alice
    xdotool key Tab
  elif [[ $decision == anonymous ]]; then
    xdotool key Tab space
  fi
  xdotool type --clearmodifiers secret
  xdotool key Return
  if [[ $mode != none && $decision != trusted ]]; then
    focus_window 'Certificate verification'
    if [[ $decision == reject || $decision == mismatch ]]; then
      xdotool key Return
      focus_window "Transfer failed - $service"
      if grep -q '^COMMAND USER' "$temp/server.log"; then exit 1; fi
      xdotool key ctrl+w
      wait "$client"
      client=
      exit 0
    fi
    xdotool key Tab Return
  fi
fi
focus_window "$service - elder-terms"
if [[ $decision == drag ]]; then
  window=$(xdotool search --sync --onlyvisible --name "^$service - elder-terms$" |head -1)
  drag_item() {
    xdotool mousemove --window "$window" "$1" 185 mousedown 1
    for step in {1..12}; do
      xdotool mousemove --window "$window" "$(($1+($2-$1)*step/12))" 185
      sleep .025
    done
    xdotool mouseup 1
  }
  drag_item 75 600
  focus_window "Uploaded - $service"
  cmp "$temp/local/転送.bin" "$temp/remote/home/転送.bin"
  mv "$temp/local/転送.bin" "$temp/reference"
  drag_item 790 200
  focus_window "Downloaded - $service"
  cmp "$temp/local/転送.bin" "$temp/reference"
  xdotool key ctrl+w
  wait "$client"
  client=
  exit 0
fi
if [[ $decision == manage ]]; then
  xdotool key ctrl+1 Home shift+F10 h
  focus_window 'File hash values'
  xdotool key Return
  focus_window "$service - elder-terms"
  xdotool key ctrl+2 shift+F10 n
  focus_window 'New folder'
  xdotool type folder
  xdotool key Return
  for n in {1..100}; do [[ -d $temp/remote/home/folder ]] && break; sleep .05; done
  [[ -d $temp/remote/home/folder ]]
  focus_window "$service - elder-terms"
  xdotool key ctrl+2 Home shift+F10 r
  focus_window 'Rename'
  xdotool key ctrl+a
  xdotool type renamed
  xdotool key Return
  for n in {1..100}; do [[ -d $temp/remote/home/renamed ]] && break; sleep .05; done
  [[ ! -d $temp/remote/home/folder && -d $temp/remote/home/renamed ]]
  focus_window "$service - elder-terms"
  xdotool key ctrl+2 Home shift+F10 d
  focus_window 'Delete'
  xdotool key Escape
  [[ -d $temp/remote/home/renamed ]]
  focus_window "$service - elder-terms"
  xdotool key ctrl+2 Home shift+F10 d
  focus_window 'Delete'
  xdotool key Tab Return
  for n in {1..100}; do [[ ! -e $temp/remote/home/renamed ]] && break; sleep .05; done
  [[ ! -e $temp/remote/home/renamed ]]
  focus_window "$service - elder-terms"
  xdotool key ctrl+w
  wait "$client"
  client=
  exit 0
fi
if [[ $decision == tree ]]; then
  xdotool key ctrl+1 Home shift+End ctrl+u
  focus_window "Uploaded - $service"
  diff -r "$temp/expected" "$temp/remote/home"
  mv "$temp/local" "$temp/sent"
  mkdir "$temp/local"
  xdotool key ctrl+2 Home shift+End ctrl+d
  focus_window "Downloaded - $service"
  diff -r "$temp/expected" "$temp/local"
  xdotool key ctrl+w
  wait "$client"
  client=
  exit 0
fi
xdotool key ctrl+1 Home ctrl+u
if [[ $decision == cancel ]]; then
  read -r -t 10 message <&"${FTP[0]}"
  [[ $message == DATA_WAIT ]]
  xdotool key ctrl+k
  printf 'cancel\r\n' >&"${FTP[1]}"
  focus_window "Canceled - $service"
  [[ ! -e $temp/remote/home/転送.bin ]]
  xdotool key ctrl+w
  wait "$client"
  client=
  exit 0
fi
focus_window "Uploaded - $service"
cmp "$temp/local/転送.bin" "$temp/remote/home/転送.bin"
if [[ $decision == gateway ]]; then
  [[ $(grep -c direct-tcpip "$temp/gateway.log") -ge 2 ]]
fi
if [[ $decision == conflict ]]; then
  printf 'local original' >"$temp/local/転送.bin"
  xdotool key ctrl+2 Home ctrl+d
  focus_window 'Destination already exists'
  xdotool key Return
  focus_window "Downloaded - $service"
  grep -qx 'local original' "$temp/local/転送.bin"
  xdotool key ctrl+2 Home ctrl+d
  focus_window 'Destination already exists'
  xdotool key alt+o
  focus_window "Downloaded - $service"
  cmp "$temp/local/転送.bin" "$temp/remote/home/転送.bin"
  # Retry the latest download from the embedded history, then verify
  # that the new job really replaces the local file.
  printf 'retry target' >"$temp/local/転送.bin"
  xdotool key ctrl+j End Tab Tab space
  focus_window 'Destination already exists'
  xdotool key alt+o
  focus_window "Downloaded - $service"
  cmp "$temp/local/転送.bin" "$temp/remote/home/転送.bin"
  xdotool key ctrl+w
  wait "$client"
  client=
  exit 0
fi
mv "$temp/local/転送.bin" "$temp/reference"
xdotool key ctrl+2 Home ctrl+d
focus_window "Downloaded - $service"
cmp "$temp/local/転送.bin" "$temp/reference"
if [[ $decision == gateway ]]; then
  [[ $(grep -c direct-tcpip "$temp/gateway.log") -ge 3 ]]
fi
[[ $(find "$temp/remote/home" -mindepth 1 | wc -l) == 1 ]]
if grep -q secret "$temp/profile.ini"; then exit 1; fi
xdotool key ctrl+w
wait "$client"
client=
