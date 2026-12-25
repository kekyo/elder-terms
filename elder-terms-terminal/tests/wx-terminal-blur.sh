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
export XDG_CONFIG_HOME="$scratch/config" XDG_DATA_HOME="$scratch/data" GDK_BACKEND=x11
export NO_AT_BRIDGE=1 LIBGL_ALWAYS_SOFTWARE=1 GSETTINGS_BACKEND=memory
mkdir -p "$scratch/connections" "$XDG_CONFIG_HOME"
cat >"$XDG_CONFIG_HOME/kwinrc" <<'CONFIG'
[Compositing]
Enabled=true
[Plugins]
blurEnabled=true
CONFIG
KWIN_COMPOSE=O2 kwin_x11 --replace >"$scratch/kwin.log" 2>&1 & kwin=$!
gdbus wait --session --timeout=20 org.kde.KWin
for attempt in {1..100}; do
  if [[ $(xprop -root _KDE_NET_WM_BLUR_BEHIND_REGION) == *' = '* ]]; then break; fi
  if (( attempt == 100 )); then echo 'Blur compositor did not start' >&2; exit 1; fi
  sleep .05
done
cat >"$scratch/shell" <<'SHELL'
#!/bin/bash
printf '\033]2;blur-ready\007'
read -r key
SHELL
chmod +x "$scratch/shell"
cat >"$scratch/Blur.ini" <<INI
[general]
type=local
[local]
command_line=$scratch/shell
[terminal]
background_mode=blur
INI
"$binary" -c "$scratch/Blur.ini" >"$scratch/app.log" 2>&1 & app=$!
terminal=$(timeout 20 xdotool search --sync --onlyvisible --name '^blur-ready$' | head -1) || {
  echo 'Terminal window did not open' >&2
  xdotool search --onlyvisible --name '.*' getwindowname >&2 || :
  exit 1
}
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
