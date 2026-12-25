#!/bin/bash
# Launch a shell without losing the connection list, then close the launcher
# and continue using that same shell.
set -euo pipefail
temp=$(mktemp -d)
export XDG_RUNTIME_DIR="$temp/runtime"
mkdir -m 700 "$XDG_RUNTIME_DIR"
pid=
cleanup() {
  if [[ -n $pid ]]; then kill "$pid" 2>/dev/null || :; fi
  cat "$temp/stderr" >&2
  rm -rf -- "$temp"
}
trap cleanup EXIT
export NO_AT_BRIDGE=1 GDK_BACKEND=x11 OUT="$temp"
mkdir "$temp/connections"
cat >"$temp/peer" <<'PEER'
#!/bin/bash
printf '\033]2;session-ready\007'
while read -r input; do
  printf '%s\n' "$input" >>"$OUT/result"
  printf '\033]2;session-%s\007' "$input"
  if [[ $input == done ]]; then break; fi
done
PEER
chmod +x "$temp/peer"
printf '[general]\ntype=local\n[local]\ncommand_line=%s/peer\n' "$temp" >"$temp/connections/Local.ini"
"$1" --launcher "$temp" 2>"$temp/stderr" &
pid=$!
find_window() {
  timeout 8 xdotool search --sync --onlyvisible --all --pid "$pid" --name "^$1$" | head -1
}
launcher=$(find_window 'Local - elder-terms')
xdotool windowfocus --sync "$launcher" key F5
terminal=$(find_window session-ready)
if ! xdotool search --onlyvisible --name '^Local - elder-terms$' | grep -qx "$launcher"; then
  echo 'Opening the terminal hid the launcher' >&2
  exit 1
fi
if [[ -z ${USE_WINDOW_MANAGER:-} ]]; then
  xdotool windowfocus --sync "$terminal"
else
  [[ $(xdotool getactivewindow) == "$terminal" ]]
fi
xdotool type before
xdotool key Return
find_window session-before
xdotool windowfocus --sync "$launcher" key ctrl+q
timeout 6 bash -c 'while xprop -id "$1" WM_NAME >/dev/null 2>&1; do sleep .05; done' _ "$launcher"
xdotool windowfocus --sync "$terminal" type done
xdotool key Return
wait "$pid"
pid=
diff -u <(printf 'before\ndone\n') "$temp/result"
