#!/bin/bash
# Exercise the background image supplied by a saved connection in the live wx terminal.
set -euo pipefail
scratch=$(mktemp -d)
export XDG_RUNTIME_DIR="$scratch/runtime"
mkdir -m 700 "$XDG_RUNTIME_DIR"
app=
cleanup() {
  if [[ -n $app ]]; then kill "$app" 2>/dev/null || :; fi
  if [[ ${1:-0} != 0 ]]; then cat "$scratch/stderr" >&2; fi
  rm -rf -- "$scratch"
}
trap 'cleanup $?' EXIT
export NO_AT_BRIDGE=1 GTK_THEME=Adwaita GDK_BACKEND=x11 GDK_SCALE=1 GDK_DPI_SCALE=1
export XDG_CONFIG_HOME="$scratch/config" XDG_DATA_HOME="$scratch/data"
mkdir -p "$scratch/connections" "$XDG_CONFIG_HOME" "$XDG_DATA_HOME"
convert -size 16x16 xc:'#00ff00' "$scratch/background.png"
cat >"$scratch/shell" <<'SHELL'
#!/bin/bash
stty raw -echo
printf '\033]2;appearance-ready\007'
read -r -n1 key
SHELL
chmod +x "$scratch/shell"
cat >"$scratch/connections/Appearance.ini" <<INI
[general]
type=local
[local]
command_line=$scratch/shell
[terminal]
padding_dip=0
background_image=$scratch/background.png
background_image_fit=stretch
background_image_opacity=100
background_tint_opacity=0
INI
"$1" --launcher "$scratch" 2>"$scratch/stderr" &
app=$!
launcher=$(timeout 8 xdotool search --sync --onlyvisible --all --pid "$app" --name '^Appearance - elder-terms$' | head -1)
xdotool windowfocus --sync "$launcher" key F5
terminal=$(timeout 8 xdotool search --sync --onlyvisible --all --pid "$app" --name '^appearance-ready$' | head -1)
for attempt in {1..30}; do
  import -window "$terminal" -crop '100x100+100+100' "$scratch/view.png"
  green=$(convert "$scratch/view.png" -format '%[fx:mean.g]' info:)
  red=$(convert "$scratch/view.png" -format '%[fx:mean.r]' info:)
  if awk -v g="$green" -v r="$red" 'BEGIN { exit !(g > .20 && g > r * 3) }'; then break; fi
  if (( attempt == 30 )); then
    echo 'The configured background image was not displayed' >&2
    exit 1
  fi
  sleep .1
done
xdotool windowfocus --sync "$terminal" key q
xdotool windowfocus --sync "$launcher" key ctrl+q
wait "$app"
app=
