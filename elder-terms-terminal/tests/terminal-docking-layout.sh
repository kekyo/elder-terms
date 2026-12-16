#!/bin/bash
# Verify the shared window bounds, active PTY grid and colored resize frame.
set -euo pipefail
if [[ ${1:-} != --inside ]]; then
  exec xvfb-run -a -s '-screen 0 2000x1050x24' dbus-run-session -- bash "$0" --inside "$@"
fi
binary=$(realpath "$2")
scratch=$(mktemp -d)
export XDG_CONFIG_HOME="$scratch/config" XDG_DATA_HOME="$scratch/data" GDK_BACKEND=x11
export GSETTINGS_BACKEND=memory G_DEBUG=fatal-criticals
unset ELDER_TERMS_LAUNCH_ID ELDER_TERMS_LAUNCHER_BUS
pids=()
recorder=
observer=
finish() {
  if [[ -n $recorder ]]; then kill -INT "$recorder" 2>/dev/null || true; fi
  if [[ -n $observer ]]; then kill "$observer" 2>/dev/null || true; fi
  kill "${pids[@]}" 2>/dev/null || true
  wait 2>/dev/null || true
  if [[ $1 != 0 ]]; then
    cat "$scratch/"{First,Second,wm}.log >&2
    echo "Docking evidence: $scratch" >&2
  else rm -rf "$scratch"; fi
}
trap 'finish $?' EXIT
KWIN_COMPOSE=O2 kwin_x11 --replace >"$scratch/wm.log" 2>&1 & pids+=($!)
gdbus wait --session --timeout=20 org.kde.KWin
wait_until() {
  local i
  for ((i=0;i<160;i++)); do if "$@"; then return; fi; sleep .05; done
  echo "Timed out waiting for $*" >&2
  return 1
}
first_columns=60
if [[ ${ELDER_TERMS_LAYOUT_NARROW:-} == 1 ]]; then first_columns=38; fi
cat >"$scratch/grid.mjs" <<'JS'
import { appendFileSync } from 'node:fs';
const report = () => appendFileSync(process.argv[2], process.stdout.getWindowSize().join('x') + '\n');
process.stdout.on('resize', report);
report();
process.stdin.setRawMode(true);
process.stdin.on('data', (keys) => {
  if (keys.toString() === 'x') process.stdout.write('\x1b[0m\x1b[2J\x1b[3J\x1b[H');
  if (keys.toString() !== 'p') return;
  const [columns, rows] = process.stdout.getWindowSize();
  const line = '\x1b[48;2;18;52;171m' + ' '.repeat(columns) + '\x1b[0m';
  // A filled line in history exposes the clipped top row in Auto.
  process.stdout.write('\x1b[?25l\x1b[H' + Array(rows + 2).fill(line).join('\r\n'));
});
JS
for tab in First Second; do
  color='#A51D2D'
  font=12
  columns=$first_columns rows=20
  zoom=preserve-window
  alignment=top
  if [[ $tab == Second ]]; then color='#2D6AA5'; font=18; columns=84 rows=27; zoom=preserve-grid; alignment=auto; fi
  compact=false
  if [[ ${ELDER_TERMS_LAYOUT_COMPACT:-} == 1 ]]; then compact=true; fi
  cat >"$scratch/$tab.ini" <<CONFIG
[general]
name=$tab
type=local
auto_close=false
show_border=true
border_width=7
exterior_background=$color
background=#101216
compact_mode=$compact
[local]
command_line=node $scratch/grid.mjs $scratch/$tab.grid
[terminal]
width=$columns
height=$rows
font_size_dip=$font
font_zoom_mode=$zoom
grid_vertical_alignment=$alignment
CONFIG
  "$binary" -c "$scratch/$tab.ini" >"$scratch/$tab.log" 2>&1 & pids+=($!)
done
window() { xdotool search --onlyvisible --name "elder-terms .* $1$" | tail -1; }
wait_until window First
wait_until window Second
first=$(window First)
second=$(window Second)
increments() { xprop -id "$1" WM_NORMAL_HINTS | sed -n 's/^.*resize increment: //p'; }
distinct_grids() {
  first_grid=$(increments "$first")
  second_grid=$(increments "$second")
  [[ -n $first_grid && -n $second_grid && $first_grid != "$second_grid" ]]
}
wait_until distinct_grids
uses_grid() { [[ $(increments "$1") == "$2" ]]; }
frame_extents() {
  local extents
  extents=$(xprop -id "$1" _GTK_FRAME_EXTENTS | sed -n 's/.* = //p' | tr -d ',')
  echo "${extents:-0 0 0 0}"
}
content_origin() {
  local x y left right top bottom
  read -r x y < <(xwininfo -id "$1" | awk '/Absolute upper-left [XY]:/{print $NF}' | xargs)
  read -r left right top bottom < <(frame_extents "$1")
  echo "$((x+left)) $((y+top))"
}
bounds() {
  xwininfo -id "$1" | awk '/Absolute upper-left X:/{x=$NF} /Absolute upper-left Y:/{y=$NF}
    /^ *Width:/{w=$2} /^ *Height:/{print x,y,w,$2}'
}
stable_bounds() {
  local actual
  actual=$(bounds "$first")
  if [[ $actual != "$1" ]]; then echo "Window bounds: expected $1, got $actual" >&2; return 1; fi
}
grid() { tail -n 1 "$scratch/$1.grid"; }
grid_is() { [[ -s $scratch/$1.grid && $(grid "$1") == "$2" ]]; }
grid_changed() { [[ -s $scratch/$1.grid && $(grid "$1") != "$2" ]]; }
wait_until grid_is First "${first_columns}x20"
wait_until grid_is Second 84x27
second_base_height=$(xprop -id "$second" WM_NORMAL_HINTS | sed -n 's/^.*base size: [0-9]* by //p')
xdotool windowactivate --sync "$second"
xdotool windowmove --sync "$first" 40 100 windowmove --sync "$second" 980 100
at_position() { [[ $(bounds "$1") == "$2 $3 "* ]]; }
wait_until at_position "$first" 40 100
wait_until at_position "$second" 980 100
read -r fx fy < <(content_origin "$first")
read -r sx sy < <(content_origin "$second")
initial=$(bounds "$first")
read -r wx wy ww wh <<<"$initial"
stdbuf -oL xev -id "$first" -event structure >"$scratch/configures" & observer=$!
video=${3:-$scratch/docking.mkv}
if command -v ffmpeg >/dev/null; then
  touch "$scratch/video-progress"
  ffmpeg -v error -y -f x11grab -framerate 60 -draw_mouse 0 -video_size "$((ww+40))x$((wh+40))" \
    -i "$DISPLAY+$wx,$wy" -codec:v ffv1 -threads 2 -stats_period 0.05 -progress "$scratch/video-progress" "$video" &
  recorder=$!
  wait_until grep -q '^frame=' "$scratch/video-progress"
fi
header_y=27
if [[ ${ELDER_TERMS_LAYOUT_COMPACT:-} == 1 ]]; then header_y=16; fi
xdotool mousemove "$((sx+26))" "$((sy+header_y))" mousedown 1
for ((i=1;i<=16;i++)); do
  xdotool mousemove "$((sx+26+(fx+220-sx-26)*i/16))" "$((sy+header_y+(fy+150-sy-header_y)*i/16))"
  sleep .025
done
xdotool mouseup 1
merged() { [[ $(window Second) == "$first" ]]; }
wait_until merged
wait_until grid_changed Second 84x27
stable_bounds "$initial"
grid_is First "${first_columns}x20"
second_fitted=$(grid Second)
select_row() {
  xdotool mousemove "$((fx+50))" "$((fy+2*header_y+14+38*$1))" click 1
  wait_until window "$2" >/dev/null
}
select_row 0 First
wait_until grid_changed First "${first_columns}x20"
first_fitted=$(grid First)
for tab in Second First Second; do
  if [[ $tab == First ]]; then select_row 0 First; else select_row 1 Second; fi
  stable_bounds "$initial"
  grid_is First "$first_fitted"
  grid_is Second "$second_fitted"
done
for tab in First Second; do
  if [[ $(wc -l <"$scratch/$tab.grid") != 2 ]]; then
    echo "$tab received intermediate PTY sizes:" >&2
    cat "$scratch/$tab.grid" >&2
    exit 1
  fi
done
kill "$observer"; wait "$observer" || true; observer=
if grep -E 'width [0-9]+, height [0-9]+,' "$scratch/configures" | grep -vF "width $ww, height $wh,"; then
  echo "The shared window resized during a tab operation" >&2
  exit 1
fi
if [[ -n $recorder ]]; then
  kill -INT "$recorder"; wait "$recorder" || [[ $? == 255 ]]; recorder=
  read -r left right top bottom < <(frame_extents "$first")
  # The incoming window crosses the lower-right corner during the native drag.
  # Observe the right edge near the top and the bottom edge near the left.
  ffmpeg -v error -i "$video" -filter_complex \
    "split[r][b];[r]crop=64:64:$((ww-right-32)):$top[re];[b]crop=64:64:$left:$((wh-bottom-32))[be];[re][be]hstack" \
    -pix_fmt rgb24 -f rawvideo - |
    node "$(dirname "$0")/verify-docking-frames.mjs"
fi
if [[ ${ELDER_TERMS_LAYOUT_NARROW:-} == 1 ]]; then exit 0; fi
# Explicit zoom still follows the selected terminal's own mode.
height_changed() {
  local x y w h
  read -r x y w h < <(bounds "$first")
  ((h != $1))
}
xdotool windowactivate --sync "$first" key ctrl+equal
wait_until height_changed "$wh"
grid_is Second "$second_fitted"
zoomed=$(bounds "$first")
select_row 0 First
stable_bounds "$zoomed"
before_zoom=$(grid First)
xdotool key ctrl+equal
wait_until grid_changed First "$before_zoom"
stable_bounds "$zoomed"
xdotool key ctrl+minus
wait_until grid_is First "$before_zoom"
select_row 1 Second
stable_bounds "$zoomed"
read -r _ _ _ zoomed_height <<<"$zoomed"
xdotool key ctrl+minus
wait_until height_changed "$zoomed_height"
grid_is Second "$second_fitted"
# Keep the terminal wider than its standalone minimum after moving the splitter.
xdotool windowsize --sync "$first" 800 460
wait_until grid_changed Second "$second_fitted"
# Measure the rectangle occupied by the supplied color in the rendered image.
color_extent() {
  xwd -silent -id "$1" | convert xwd:- -fill black +opaque "$2" \
    -fill white -opaque "$2" -format '%@' info: 2>/dev/null | cut -d+ -f1
}
check_alignment() {
  local tab=$1 increments=$2 size width height window_height
  size=$(grid "$tab")
  width=$(("${size%x*}" * "${increments%% by *}"))
  height=$(("${size#*x}" * "${increments##* by }"))
  if [[ $tab == Second ]]; then
    read -r _ _ _ window_height < <(bounds "$first")
    ((window_height - second_base_height > height))
    height=$((window_height-second_base_height))
  fi
  xdotool key p
  matches_paint() { [[ $(color_extent "$first" '#1234ab') == "${width}x${height}" ]]; }
  wait_until matches_paint
  xdotool key x
}
check_alignment Second "$second_grid"
select_row 0 First
check_alignment First "$first_grid"
select_row 1 Second
# The frame color is set on each page. After grouping, the active page's
# border must be drawn at the outside of the whole tray, before the tab list.
pixel_at() {
  local left right top bottom
  read -r left right top bottom < <(frame_extents "$1")
  xwd -silent -id "$1" | convert xwd:- -format "%[pixel:p{$((left+$2)),$3}]" info:
}
is_pixel() { [[ $(pixel_at "$1" "$2" "$3") == "$4" ]]; }
is_not_pixel() { [[ $(pixel_at "$1" "$2" "$3") != "$4" ]]; }
wait_until is_pixel "$first" 7 250 'srgb(45,106,165)'
if [[ ${ELDER_TERMS_LAYOUT_COMPACT:-} == 1 ]]; then
  window_height=$(xwininfo -id "$first" | sed -n 's/^ *Height: //p')
  wait_until is_pixel "$first" 50 "$((window_height-8))" 'srgb(45,106,165)'
fi
drag_by_cells() {
  local id=$1 tab=$2 step=${3%% by *}
  local x y w h left right top bottom
  xdotool windowactivate --sync "$id"
  read -r x y w h < <(bounds "$id")
  read -r left right top bottom < <(frame_extents "$id")
  local edge=$((x+w-right-3)) middle=$((y+h/2))
  xdotool mousemove "$edge" "$middle" mousedown 1
  wait_until uses_grid "$id" "$3"
  local delta=0
  held_grid() {
    xdotool mousemove "$((edge+$1+delta%2))" "$middle"
    delta=$((delta+1))
    local base actual grid_width
    base=$(xprop -id "$id" WM_NORMAL_HINTS | sed -n 's/^.*base size: \([0-9]*\) by .*/\1/p')
    read -r _ _ actual _ < <(bounds "$id")
    grid_width=$(grid "$tab")
    [[ -n $base ]] && ((actual == base + ${grid_width%x*}*step && actual >= $2))
  }
  wait_until held_grid "$((3*step))" "$((w+step))"
  local first_width first_cols
  read -r _ _ first_width _ < <(bounds "$id")
  first_cols=$(grid "$tab")
  wait_until held_grid "$((5*step))" "$((first_width+2*step))"
  [[ $(grid "$tab") == "$((${first_cols%x*}+2))x${first_cols#*x}" ]]
  xdotool mouseup 1
}
drag_by_cells "$first" Second "$second_grid"
before_splitter=$(bounds "$first")
initial_terminal=$(pixel_at "$first" 260 250)
xdotool mousemove "$((fx+234))" "$((fy+250))" mousedown 1
xdotool mousemove --sync "$((fx+284))" "$((fy+250))" mouseup 1
wait_until is_pixel "$first" 260 250 'srgb(250,250,250)'
if [[ $initial_terminal == 'srgb(250,250,250)' ]]; then exit 1; fi
stable_bounds "$before_splitter"
select_row 0 First
wait_until is_pixel "$first" 7 250 'srgb(165,29,45)'
drag_by_cells "$first" First "$first_grid"
after_drag=$(bounds "$first")
select_row 1 Second
wait_until is_pixel "$first" 7 250 'srgb(45,106,165)'
stable_bounds "$after_drag"
drag_by_cells "$first" Second "$second_grid"
before_canvas=$(color_extent "$first" '#101216')
[[ $before_canvas != 0x0 ]]
before_split=$(bounds "$first")
before_detach_grid=$(grid Second)
xdotool key ctrl+shift+u
split() {
  detached=$(window Second) && [[ -n $detached && $detached != "$first" ]]
}
wait_until split
wait_until is_not_pixel "$first" 50 250 'srgb(250,250,250)'
stable_bounds "$before_split"
wait_until is_pixel "$first" 7 250 'srgb(165,29,45)'
# The detached window can be mapped before its first paint. Until its own
# border appears, xwd may still see the pixels behind the new window.
wait_until is_pixel "$detached" 3 250 'srgb(45,106,165)'
after_canvas=$(color_extent "$detached" '#101216')
if [[ $after_canvas != "$before_canvas" ]]; then
  echo "Terminal display changed on undock: $before_canvas -> $after_canvas pixels" >&2
  exit 1
fi
grid_is Second "$before_detach_grid"
drag_by_cells "$first" First "$first_grid"
drag_by_cells "$detached" Second "$second_grid"
xdotool windowactivate --sync "$first" key alt+F4
xdotool windowactivate --sync "$detached" key alt+F4
for pid in "${pids[@]:1}"; do wait "$pid"; done
if grep -E 'Gtk-CRITICAL|Gtk-WARNING' "$scratch/"{First,Second}.log; then exit 1; fi
