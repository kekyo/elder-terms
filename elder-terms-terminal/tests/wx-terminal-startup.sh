#!/bin/bash
# Compare actual PTY geometry for global, connection, startup and launcher paths.
set -euo pipefail
dir=$(mktemp -d)
export XDG_RUNTIME_DIR="$dir/runtime"
mkdir -m 700 "$XDG_RUNTIME_DIR"
pid=
trap 'if [[ -n $pid ]]; then kill "$pid" 2>/dev/null || :; fi; cat "$dir/log" >&2; rm -rf "$dir"' EXIT
export NO_AT_BRIDGE=1 GDK_BACKEND=x11 XDG_CONFIG_HOME="$dir" SHELL="$dir/peer" LC_ALL=C.UTF-8
cat >"$SHELL" <<'PEER'
#!/bin/bash
stty size >"$XDG_CONFIG_HOME/grid"
printf '\033]2;pty-grid\007'
read -r _
PEER
chmod +x "$SHELL"
binary=$1
run() {
  local expected=$1
  shift
  rm -f "$dir/grid"
  "$binary" "$@" >>"$dir/log" 2>&1 &
  pid=$!
  if [[ ${1:-} == --launcher ]]; then
    launcher=$(timeout 7 xdotool search --sync --onlyvisible --all --pid "$pid" --name '^Grid - elder-terms$' | head -1)
    xdotool windowfocus --sync "$launcher" key F5
  fi
  window=$(timeout 7 xdotool search --sync --onlyvisible --all --pid "$pid" --name 'pty-grid' | head -1)
  diff -u <(echo "$expected") "$dir/grid"
  xdotool windowfocus --sync "$window" key Return
  if [[ ${1:-} == --launcher ]]; then xdotool windowfocus --sync "$launcher" key ctrl+q; fi
  wait "$pid"
  pid=
}
root="$dir/elder-terms"
mkdir -p "$root/connections"
profile="$root/connections/Grid.ini"
printf '[general]\ntype=local\n' >"$profile"
run '24 80'
run '24 80' --launcher "$root"
printf '[terminal]\nheight=21\nwidth=72\n' >"$root/global.ini"
run '21 72'
printf '[terminal]\nwidth=69\nheight=19\n' >>"$profile"
run '19 69' -c "$profile"
printf '[terminal]\nheight=18\n' >"$dir/once.ini"
run '18 69' -s "$dir/once.ini" -c "$profile"
run '18 72' -s "$dir/once.ini"
grep -qx height=19 "$profile"
printf '\n[general]\nnew_window=Grid\n' >>"$root/global.ini"
run '19 69' --new-window
printf '[general]\nnew_window=../escape\n' >"$root/global.ini"
if "$binary" --new-window; then echo 'Invalid connection name accepted' >&2; exit 1; fi
