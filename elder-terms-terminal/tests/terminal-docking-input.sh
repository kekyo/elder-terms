#!/bin/bash
# Use the same focus, key timing and visible-window detection for both UIs.
# The remote peer measures the interval between the two raw input bytes.
set -eu
original=$1
shortcut=$2
title=$3
xdotool windowactivate --sync "$original" key --delay 1 x "$shortcut"
for _ in {1..1500}; do
  window=$(xdotool search --onlyvisible --name "$title" 2>/dev/null |
    awk -v previous="$original" '$1 != previous {print $1; exit}')
  if [[ -n $window ]]; then
    xdotool windowactivate --sync "$window" key --delay 1 y
    echo "$window"
    exit 0
  fi
  sleep .01
done
echo "Detached window with title $title did not appear" >&2
exit 1
