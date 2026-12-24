#!/bin/bash
# Exercise share enumeration and one signed transfer on a private Samba instance.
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
if ! podman image exists localhost/elder-plan12-samba; then
  podman build --platform linux/amd64 -t localhost/elder-plan12-samba \
    -f "$repo/elder-terms-file-transfer/tests/smb/Containerfile" "$repo/elder-terms-file-transfer/tests/smb"
fi
container=$(podman run -d --name "$name" -p 127.0.0.1::445 --env ELDER_SMB_PASSWORD \
  -v "$repo/elder-terms-file-transfer/tests/smb/samba-entry.sh:/entry.sh:ro" \
  localhost/elder-plan12-samba sh /entry.sh)
timeout 30 bash -c 'grep -m1 "ready to serve connections" < <(podman logs -f "$1" 2>&1)' _ "$container" >/dev/null &
watch=$!
port=$(podman port "$container" 445/tcp)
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
cat > "$temp/profile.ini" <<PROFILE
[general]
type=smb
[smb]
address=127.0.0.1
port=${port##*:}
username=elder
version=$version
require_signing=true
local_directory=$prefix$temp/local
remote_directory=/
PROFILE
wait "$watch"
export NO_AT_BRIDGE=1
"${launch[@]}" -c "$prefix$temp/profile.ini" 2>"$temp/client.log" &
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
podman pause "$container" >/dev/null
xdotool key F5
focus_window 'Working - SMB'
xdotool key ctrl+k
focus_window 'Canceled - SMB'
podman unpause "$container" >/dev/null
xdotool key ctrl+w
wait "$client"
client=
