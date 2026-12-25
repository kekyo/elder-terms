#!/bin/bash
# Operate the visible application menu without reserving a terminal key.
wx_terminal_application_action() {
  local window=$1 action=$2 layout=${3:-normal} width offset
  width=$(xdotool getwindowgeometry --shell "$window" | sed -n 's/^WIDTH=//p')
  offset=155
  if [[ $layout == compact ]]; then offset=130; fi
  xdotool windowfocus --sync "$window"
  xdotool mousemove --window "$window" "$((width-offset))" 26 click 1
  case "$action" in
    move) xdotool mousemove --window "$window" "$((width-100))" 98 click 1 ;;
    compact) xdotool mousemove --window "$window" "$((width-100))" 125 click 1 ;;
    *) echo "Unknown application action: $action" >&2; return 1 ;;
  esac
}
