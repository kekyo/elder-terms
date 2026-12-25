#!/bin/bash
# Verify keyboard input through the launcher as well as the boxrig focus report
# and the visible block cursor. No test command focuses the new terminal.
set -euo pipefail
temp=$(mktemp -d)
export XDG_RUNTIME_DIR="$temp/runtime"
mkdir -m 700 "$XDG_RUNTIME_DIR"
pid=
wm=
cleanup() {
  if [[ -n $pid ]]; then kill "$pid" 2>/dev/null || :; fi
  if [[ -n $wm ]]; then kill "$wm" 2>/dev/null || :; fi
  cat "$temp/stderr" >&2 || :
  rm -rf -- "$temp"
}
trap cleanup EXIT
export OUT="$temp" XDG_CONFIG_HOME="$temp/config" XDG_DATA_HOME="$temp/data"
export GDK_BACKEND=x11 GTK_THEME=Adwaita GDK_SCALE=1 GDK_DPI_SCALE=1
export GIO_USE_VFS=local GSETTINGS_BACKEND=memory GTK_USE_PORTAL=0 NO_AT_BRIDGE=1
mkdir "$temp/connections"
cat >"$temp/peer" <<'PEER'
#!/bin/bash
stty raw -echo
printf '\033[?1004h\033[2J\033[H\033]2;cursor-ready\007'
while IFS= read -r -n1 ch; do
  printf '%s' "$ch" >>"$OUT/input"
  if [[ $ch == a || $ch == b ]]; then printf '\033]2;cursor-%s\007' "$ch"; fi
done
PEER
chmod +x "$temp/peer"
printf '[general]\ntype=local\n[local]\ncommand_line=%s/peer\n[terminal]\ncursor_shape=block\ncursor_blink=false\n' "$temp" >"$temp/connections/Local.ini"
KWIN_COMPOSE=N kwin_x11 --replace >"$temp/kwin.log" 2>&1 &
wm=$!
gdbus wait --session --timeout=15 org.kde.KWin
"$(dirname "$0")/wx-terminal-early-input.sh" "$1"
"$1" --launcher "$temp" 2>"$temp/stderr" &
pid=$!
find_window() {
  timeout 8 xdotool search --sync --onlyvisible --all --pid "$pid" --name "^$1$" | head -1
}
launcher=$(find_window 'Local - elder-terms')
xdotool windowactivate --sync "$launcher"
eval "$(xdotool getwindowgeometry --shell "$launcher")"
xdotool mousemove --window "$launcher" "$((WIDTH-47))" "$((HEIGHT-48))" click 1
terminal=$(find_window cursor-ready)
xdotool windowmove --sync "$terminal" 10 10 windowmove --sync "$launcher" 890 100
timeout 6 bash -c 'until [[ $(xdotool getactivewindow) == "$1" ]]; do sleep .02; done' _ "$terminal"
xdotool key a
find_window cursor-a
cursor() {
  import -window "$terminal" "$temp/view.png"
  if [[ -n ${ELDER_WX_CURSOR_CAPTURE:-} ]]; then cp "$temp/view.png" "$ELDER_WX_CURSOR_CAPTURE-$1.png"; fi
  node "$(dirname "$0")/wx-terminal-cursor.mts" "$temp/view.png"
}
xdotool windowactivate --sync "$launcher"
timeout 6 bash -c 'until grep -Fq "$1" "$2"; do sleep .03; done' _ $'\033[O' "$temp/input"
for _ in {1..20}; do
  outline=$(cursor unfocused)
  if ((outline > 0 && outline < 7)); then break; fi
done
((outline > 0 && outline < 7)) || { echo "Unfocused block was not outlined ($outline rows)" >&2; exit 1; }
xdotool windowactivate --sync "$terminal"
timeout 6 bash -c 'until grep -Fq "$1" "$2"; do sleep .03; done' _ $'\033[I' "$temp/input"
xdotool mousemove --window "$terminal" 220 170 click 1 key b
find_window cursor-b
grep -Fq $'a\033[O\033[Ib' "$temp/input"
# The focused full block must exceed the height of its hollow border.
for _ in {1..20}; do
  rows=$(cursor focused)
  if (( rows >= 7 )); then break; fi
done
if ((rows < 7)); then echo "Focused cursor did not fill the cell ($rows rows)" >&2; exit 1; fi
xdotool key ctrl+shift+w
xdotool windowactivate --sync "$launcher" key ctrl+q
wait "$pid"
pid=
