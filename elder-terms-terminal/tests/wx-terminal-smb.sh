#!/bin/bash
# Exercise share enumeration and one transfer on a private Samba instance.
set -euo pipefail
binary=$(realpath "$1")
version=$2
repo=$(cd "$(dirname "$0")/../.." && pwd)
temp=$(mktemp -d)
name=elder-wx-smb-$(basename "$temp" | tr '[:upper:]' '[:lower:]')
client=
container=
cleanup() {
  local status=$?
  if ((status)); then
    tail -n 5 "$temp/client.log" >&2 || :
    xdotool search --onlyvisible --name '.*' getwindowname %@ 2>/dev/null |tail -5 >&2 || :
  fi
  if [[ -n $client ]]; then kill "$client" 2>/dev/null || :; fi
  if [[ -n $container ]]; then podman rm -f "$container" >/dev/null; fi
  rm -rf "$temp"
}
trap cleanup EXIT
export ELDER_SMB_PASSWORD
ELDER_SMB_PASSWORD=$(openssl rand -hex 16)
image=localhost/elder-plan12-samba
entry=samba-entry.sh
recipe=Containerfile
ready='ready to serve connections'
signing=true
network=(-p 127.0.0.1::445)
if [[ $version == 1 ]]; then
  image=localhost/elder-plan18-samba
  entry=samba1-entry.sh
  recipe=Containerfile.smb1
  ready='waiting for connections'
  signing=false
  network=(--network=none)
fi
if ! podman image exists "$image"; then
  podman build --platform linux/amd64 -t "$image" \
    -f "$repo/elder-terms-file-transfer/tests/smb/$recipe" "$repo/elder-terms-file-transfer/tests/smb"
fi
container=$(podman run -d --name "$name" "${network[@]}" --env ELDER_SMB_PASSWORD \
  -v "$repo/elder-terms-file-transfer/tests/smb/$entry:/entry.sh:ro" "$image" sh /entry.sh)
timeout 30 bash -c 'grep -m1 "$2" < <(podman logs -f "$1" 2>&1)' _ "$container" "$ready" >/dev/null &
watch=$!
if [[ $version == 1 ]]; then
  # libdsm needs a standard port. Join the client's network namespace to
  # the server's loopback interface without publishing a privileged port.
  port=445
  owner=$(podman inspect --format '{{.State.Pid}}' "$container")
else
  port=$(podman port "$container" 445/tcp)
fi
mkdir "$temp/local" "$temp/home"
head -c 168035 /dev/urandom >"$temp/local/転送.bin"
prefix=
launch=("$binary")
if [[ $binary == *.exe ]]; then
  prefix=Z:
  launch=(wine "$binary")
else
  launch=(env "HOME=$temp/home" "$binary")
fi
if [[ $version == 1 ]]; then
  if [[ $binary == *.exe ]]; then
    launch=(env -i LC_ALL=C.UTF-8 PATH="$PATH" HOME="$HOME" XAUTHORITY="$XAUTHORITY" DISPLAY="$DISPLAY"
      WINEPREFIX="${WINEPREFIX:-$HOME/.wine}" WINEDEBUG="${WINEDEBUG:--all}" wine "$binary")
  fi
  launch=(podman unshare nsenter -t "$owner" -n "${launch[@]}")
fi
cat > "$temp/profile.ini" <<PROFILE
[general]
type=smb
[smb]
address=127.0.0.1
port=${port##*:}
username=elder
version=$version
require_signing=$signing
local_directory=$prefix$temp/local
remote_directory=/
PROFILE
wait "$watch"
export NO_AT_BRIDGE=1
setsid "${launch[@]}" -c "$prefix$temp/profile.ini" 2>"$temp/client.log" &
client=$!
focus_window() {
  local window
  window=$(timeout 16 xdotool search --sync --onlyvisible --name "^$1$" |head -1)
  xdotool windowfocus --sync "$window"
}
focus_window 'SMB password'
xdotool type --clearmodifiers "$ELDER_SMB_PASSWORD"
xdotool key Return
focus_window 'SMB - elder-terms'
xdotool key ctrl+l ctrl+a
xdotool type --clearmodifiers /empty
xdotool key Return
focus_window '/empty - SMB'
xdotool key ctrl+1 Home ctrl+u
focus_window 'Uploaded - SMB'
podman exec "$container" cat /empty/転送.bin > "$temp/received"
cmp "$temp/local/転送.bin" "$temp/received"
mv "$temp/local/転送.bin" "$temp/original"
xdotool key ctrl+2 Home ctrl+d
focus_window 'Downloaded - SMB'
cmp "$temp/original" "$temp/local/転送.bin"
if [[ $version == 1 ]]; then
  # Wine starts the worker in a separate session. Only kill the worker
  # sharing the private server's unique network namespace.
  workers=()
  while read -r pid; do
    if [[ /proc/$pid/ns/net -ef /proc/$owner/ns/net ]]; then workers+=("$pid"); fi
  done < <(ps -eww -o pid=,args= | awk '/[e]lder-terms-smb1-worker(\.exe)?$/ {print $1}')
  [[ ${#workers[@]} == 1 ]]
  kill -KILL "${workers[0]}"
  xdotool key F5
  focus_window 'Transfer failed - SMB'
  xdotool key F5
  focus_window 'SMB password'
  xdotool type --clearmodifiers "$ELDER_SMB_PASSWORD"
  xdotool key Return
  focus_window 'SMB - elder-terms'
fi
podman pause "$container" >/dev/null
xdotool key F5
focus_window 'Working - SMB'
xdotool key ctrl+k
focus_window 'Canceled - SMB'
podman unpause "$container" >/dev/null
xdotool key ctrl+w
wait "$client"
client=
