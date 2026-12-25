#!/bin/bash
# Check display color correction and configured BEL playback from a live PTY.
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
export ELDER_COLOR_BELL_OUT="$scratch"
export XDG_CONFIG_HOME="$scratch/config" XDG_DATA_HOME="$scratch/data"
mkdir -p "$scratch/connections" "$XDG_CONFIG_HOME" "$XDG_DATA_HOME"
mkfifo "$scratch/trigger"
: >"$scratch/bell.wav"
cat >"$scratch/bell-intercept.c" <<'SOURCE'
#include <canberra.h>
#include <stdio.h>
#include <stdlib.h>

int ca_context_create(ca_context **context) {
  (void)context;
  const char *marker = getenv("ELDER_BELL_MARKER");
  FILE *output = marker ? fopen(marker, "w") : NULL;
  if (output) fclose(output);
  return CA_ERROR_NOTAVAILABLE;
}
SOURCE
cc -shared -fPIC -o "$scratch/bell-intercept.so" "$scratch/bell-intercept.c"
export ELDER_BELL_MARKER="$scratch/bell-called" LD_PRELOAD="$scratch/bell-intercept.so"
cat >"$scratch/shell" <<'SHELL'
#!/bin/bash
stty raw -echo
printf '\033[2J\033[H\033[41m'
for row in {1..40}; do printf '%80s\r\n' ' '; done
printf '\033]2;color-ready\007'
read -r trigger <"$ELDER_COLOR_BELL_OUT/trigger"
printf '\a'
SHELL
chmod +x "$scratch/shell"
cat >"$scratch/connections/Color.ini" <<INI
[general]
type=local
[local]
command_line=$scratch/shell
[terminal]
padding_dip=0
color_filter=reverse-lightness
bell_sound=$scratch/bell.wav
INI
"$1" --launcher "$scratch" 2>"$scratch/stderr" &
app=$!
launcher=$(timeout 8 xdotool search --sync --onlyvisible --all --pid "$app" --name '^Color - elder-terms$' | head -1)
xdotool windowfocus --sync "$launcher" key F5
terminal=$(timeout 8 xdotool search --sync --onlyvisible --all --pid "$app" --name '^color-ready$' | head -1)
import -window "$terminal" -crop '80x80+100+100' "$scratch/view.png"
read -r red green blue < <(convert "$scratch/view.png" -format '%[fx:mean.r] %[fx:mean.g] %[fx:mean.b]\n' info:)
if ! awk -v r="$red" -v g="$green" -v b="$blue" 'BEGIN { exit !(r > .5 && r < .75 && g < .05 && b < .12) }'; then
  echo 'The selected display color correction was not applied' >&2
  exit 1
fi
printf 'ring\n' >"$scratch/trigger"
for attempt in {1..50}; do
  if [[ -f $scratch/bell-called ]] && grep -q 'Failed to play terminal bell sound:' "$scratch/stderr"; then break; fi
  if (( attempt == 50 )); then echo 'Custom bell playback was not attempted' >&2; exit 1; fi
  sleep .1
done
kill "$app"
wait "$app" || :
app=
