#!/bin/bash
# Run under a dedicated Xvfb. Use a private IBus daemon and a fresh Mozc profile.
set -eu
temp=$(mktemp -d)
export HOME=$temp XDG_CONFIG_HOME="$temp/config" XDG_DATA_HOME="$temp/data"
source "$(dirname "$0")/wx-terminal-menu.sh"
export XDG_RUNTIME_DIR="$temp/run" XDG_CACHE_HOME="$temp/cache" TMPDIR=$temp
export SHELL="$temp/shell" OUTPUT="$temp/result" NO_AT_BRIDGE=1
export LANG=ja_JP.UTF-8 LC_ALL=ja_JP.UTF-8 GTK_IM_MODULE=ibus XMODIFIERS=@im=ibus
export IBUS_ADDRESS="unix:path=$temp/run/ibus.sock"
unset IBUS_USE_PORTAL
export GIO_USE_VFS=local GSETTINGS_BACKEND=memory GDK_BACKEND=x11 GDK_GL=disable
export DBUS_SESSION_BUS_ADDRESS="unix:path=$temp/run/bus"
cleanup() {
  if [[ -n "${pid:-}" ]]; then kill "$pid" 2>/dev/null || :; fi
  if [[ -S "$temp/run/ibus.sock" ]]; then ibus exit || :; fi
  if [[ -s "$temp/bus.pid" ]]; then kill "$(cat "$temp/bus.pid")" || :; fi
  rm -rf --one-file-system -- "$temp"
}
trap cleanup EXIT
mkdir -p "$temp/config/mozc" "$temp/data" "$temp/cache"
mkdir -m 700 "$temp/run"
cat > "$temp/config/mozc/ibus_config.textproto" <<'MOZC'
engines {
  name : "mozc-jp"
  longname : "Mozc"
  layout : "default"
  rank : 80
}
active_on_launch: True
MOZC
cat > "$SHELL" <<'SHELL'
#!/bin/bash
set -eu
for phase in ready moved; do
  printf '\033]2;ime-%s\007' "$phase"
  read -r input
  printf '%s\n' "$input" >> "$OUTPUT"
done
SHELL
chmod +x "$SHELL"
# Keep desktop portals and their filesystem mounts out of this test session.
cat > "$temp/session.conf" <<'BUS'
<busconfig>
  <type>session</type>
  <listen>unix:tmpdir=/tmp</listen>
  <policy context="default">
    <allow send_destination="*"/>
    <allow receive_sender="*"/>
    <allow own="*"/>
  </policy>
</busconfig>
BUS
dbus-daemon --config-file="$temp/session.conf" --fork --address="$DBUS_SESSION_BUS_ADDRESS" --print-pid=1 > "$temp/bus.pid"
ibus-daemon --xim --single --panel=disable --config=disable --emoji-extension=disable --address "$IBUS_ADDRESS" -d
# Daemonization returns before the private bus and its engines are ready.
until [[ -S "$temp/run/ibus.sock" ]] && ibus list-engine 2>/dev/null | grep -q mozc-jp; do
  sleep .05
done
"$1" &
pid=$!
for phase in ready moved; do
  window=$(xdotool search --sync --onlyvisible --name "^ime-$phase$" | head -1)
  xdotool windowfocus --sync "$window"
  if [[ "$phase" == moved ]]; then
    coproc ORIGINAL { xprop -spy -id "$window" WM_NAME; }
    original_pid=$ORIGINAL_PID
    read -r _ <&"${ORIGINAL[0]}"
    wx_terminal_application_action "$window" move
    wait "$original_pid"
    window=$(xdotool search --sync --onlyvisible --name '^ime-moved$' | head -1)
    xdotool windowfocus --sync "$window"
  fi
  ibus engine mozc-jp || [[ $(ibus engine) == mozc-jp ]]
  [[ $(ibus engine) == mozc-jp ]]
  xdotool key --delay 150 k a n j i space Return Return
done
wait "$pid"
pid=
# Candidate order depends on the dictionary. Both commits must be converted.
mapfile -t lines < "$OUTPUT"
[[ ${#lines[@]} == 2 && "${lines[0]}" == "${lines[1]}" ]]
[[ ${lines[0]} == 漢字 || ${lines[0]} == 感じ ]]
printf '%s\n' "${lines[@]}"
