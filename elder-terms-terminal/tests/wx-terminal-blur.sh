#!/bin/bash
# Verify that a wx terminal requests blur only for its visible terminal region.
set -euo pipefail
if [[ ${1:-} != --inside ]]; then
  exec xvfb-run -a -s '-screen 0 1600x1000x24' dbus-run-session -- bash "$0" --inside "$@"
fi
binary=$2
scratch=$(mktemp -d)
app=
kwin=
cleanup() {
  if [[ -n $app ]]; then kill "$app" 2>/dev/null || :; fi
  if [[ -n $kwin ]]; then kill "$kwin" 2>/dev/null || :; fi
  if [[ ${1:-0} != 0 ]]; then cat "$scratch"/{app,kwin}.log >&2; fi
  rm -rf -- "$scratch"
}
trap 'cleanup $?' EXIT
export XDG_CONFIG_HOME="$scratch" GDK_BACKEND=x11
export GTK_THEME=Adwaita GDK_SCALE=1 GDK_DPI_SCALE=1
export NO_AT_BRIDGE=1 LIBGL_ALWAYS_SOFTWARE=1
unset ELDER_TERMS_LAUNCH_ID ELDER_TERMS_LAUNCHER_BUS
mkdir -p "$scratch/connections" "$XDG_CONFIG_HOME"
cat >"$XDG_CONFIG_HOME/kwinrc" <<'CONFIG'
[Compositing]
Enabled=true
[Plugins]
blurEnabled=true
CONFIG
cat >"$scratch/peer" <<'PEER'
#!/bin/bash
printf '\033]2;blur-ready\007'
read -r _
PEER
chmod +x "$scratch/peer"
cat >"$scratch/Blur.ini" <<INI
[general]
type=local
auto_close=false
exterior_background=#7726ac
show_border=true
border_width=13
[local]
command_line=$scratch/peer
[terminal]
background_mode=blur
INI
"$binary" -c "$scratch/Blur.ini" >"$scratch/app.log" 2>&1 & app=$!
terminal=$(timeout 12 xdotool search --sync --onlyvisible --name '^blur-ready$' | head -1) || {
  echo 'Terminal window did not open' >&2
  exit 1
}
KWIN_COMPOSE=O2 kwin_x11 --replace >"$scratch/kwin.log" 2>&1 & kwin=$!
gdbus wait --session --timeout=20 org.kde.KWin
for attempt in {1..100}; do
  if [[ $(xprop -root _KDE_NET_WM_BLUR_BEHIND_REGION) == *' = '* ]]; then break; fi
  if (( attempt == 100 )); then echo 'Blur compositor did not start' >&2; exit 1; fi
  sleep .05
done
for attempt in {1..100}; do
  region=$(xprop -id "$terminal" _KDE_NET_WM_BLUR_BEHIND_REGION | sed -n 's/.* = //p' | tr -d ',')
  read -r x y width height <<<"$region"
  if [[ -n ${height:-} && $width -gt 0 && $height -gt 0 && $y -gt 0 ]]; then break; fi
  if (( attempt == 100 )); then echo 'No terminal blur region was requested' >&2; exit 1; fi
  sleep .05
done
kill "$app"
wait "$app" || :
app=
