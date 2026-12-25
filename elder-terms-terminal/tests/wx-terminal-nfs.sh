#!/bin/bash
# Invoked inside the private network of tests/nfs/run-vm.mts.
set -euo pipefail
binary=$(realpath "$1")
version=$2
key=$3
control=$4
temp=$(mktemp -d)
client=
cleanup() {
  local status=$?
  if ((status)); then
    tail -n 10 "$temp/client.log" >&2 || :
    xdotool search --onlyvisible --name '.*' getwindowname %@ 2>/dev/null | tail -6 >&2 || :
  fi
  if [[ -n $client ]]; then kill "$client" 2>/dev/null || :; fi
  rm -rf "$temp"
}
trap cleanup EXIT
guest() {
  ssh -F /dev/null -i "$key" -p 22022 -o StrictHostKeyChecking=no \
    -o UserKnownHostsFile=/dev/null -o LogLevel=ERROR root@127.0.0.1 "cd /srv/other/public && $1"
}
focus_window() {
  local window
  echo "Waiting for $1"
  window=$(timeout 18 xdotool search --sync --onlyvisible --name "^$1$" | head -1)
  xdotool windowfocus --sync "$window"
}
mkdir "$temp/local" "$temp/home"
head -c 168035 /dev/urandom > "$temp/local/転送.bin"
prefix=
launch=(env "HOME=$temp/home" NO_AT_BRIDGE=1 "$binary")
if [[ $binary == *.exe ]]; then
  prefix=Z:
  launch=(env -i LC_ALL=C.UTF-8 PATH="$PATH" HOME="$HOME" XAUTHORITY="$XAUTHORITY" DISPLAY="$DISPLAY"
    WINEPREFIX="${WINEPREFIX:-$HOME/.wine}" WINEDEBUG="${WINEDEBUG:--all}" wine "$binary")
fi
cat > "$temp/profile.ini" <<PROFILE
[general]
type=nfs
[nfs]
address=127.0.0.1
version=$([[ $version == 4 ]] && echo 4.0 || echo "$version")
nfs_port=2049
mount_port=20048
discover_exports=false
discover_namespace=false
export_path=/srv/other/public
namespace_path=/other/public
local_directory=$prefix$temp/local
request_timeout_seconds=4
uid=1000
gid=1000
PROFILE
"${launch[@]}" -c "$prefix$temp/profile.ini" 2>"$temp/client.log" &
client=$!
focus_window 'NFS - elder-terms'
xdotool key ctrl+1 Home ctrl+u
focus_window 'Uploaded - NFS'
guest 'cat 転送.bin' > "$temp/received"
cmp "$temp/local/転送.bin" "$temp/received"
mv "$temp/local/転送.bin" "$temp/original"
xdotool key ctrl+2 Home ctrl+d
focus_window 'Downloaded - NFS'
cmp "$temp/original" "$temp/local/転送.bin"
printf 'new data' > "$temp/local/転送.bin"
xdotool key F5
focus_window 'NFS - elder-terms'
xdotool key ctrl+1 Home ctrl+u
if [[ $binary == *.exe ]]; then
  focus_window 'Transfer failed - NFS'
else
  focus_window 'Destination already exists'
  xdotool key Escape
  focus_window 'Canceled - NFS'
fi
guest 'cat 転送.bin' > "$temp/unchanged"
cmp "$temp/original" "$temp/unchanged"
guest 'mv 転送.bin target && ln -s target 転送.bin'
xdotool key F5
focus_window 'NFS - elder-terms'
xdotool key ctrl+1 Home ctrl+u
if [[ $binary == *.exe ]]; then
  focus_window 'Transfer failed - NFS'
else
  focus_window 'Destination already exists'
  xdotool key Escape
  focus_window 'Canceled - NFS'
fi
guest 'test -L 転送.bin && cat target' > "$temp/unchanged"
cmp "$temp/original" "$temp/unchanged"
guest 'rm 転送.bin'
cp "$temp/original" "$temp/local/転送.bin"
for action in cancel timeout; do
  xdotool key F5
  focus_window 'NFS - elder-terms'
  curl -fsS -X POST "$control/pause" >/dev/null
  xdotool key ctrl+1 Home ctrl+u
  focus_window 'Working - NFS'
  timeout 8 bash -c 'until curl -fsS "$1" | grep -Eq "\"waiting\":[1-9]"; do sleep 0.05; done' _ "$control"
  if [[ $action == cancel ]]; then
    xdotool key ctrl+k
    focus_window 'Canceled - NFS'
  else
    if [[ $binary != *.exe ]]; then
      focus_window 'File transfer failed'
      xdotool key Escape
    fi
    focus_window 'Transfer failed - NFS'
  fi
  curl -fsS -X POST "$control/resume" >/dev/null
  guest 'test ! -e 転送.bin && cat target' > "$temp/unchanged"
  cmp "$temp/original" "$temp/unchanged"
done
xdotool key ctrl+w
wait "$client"
client=
echo "PASS NFS v$version"
