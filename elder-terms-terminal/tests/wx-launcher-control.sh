#!/bin/bash
# A second launcher and etctl operate the resident process in one runtime session.
set -euo pipefail
binary=$(realpath "$1")
ctl=$(realpath "$2")
temp=$(mktemp -d)
first=
second=
cleanup() {
  local status=$?
  if ((status)); then cat "$temp/first.log" "$temp/second.log" >&2 2>/dev/null || :; fi
  if [[ -n $first ]]; then kill "$first" 2>/dev/null || :; fi
  if [[ -n $second ]]; then kill "$second" 2>/dev/null || :; fi
  rm -rf -- "$temp"
}
trap cleanup EXIT
export XDG_RUNTIME_DIR="$temp/runtime" XDG_CONFIG_HOME="$temp/config" NO_AT_BRIDGE=1
mkdir -m 700 "$XDG_RUNTIME_DIR"
mkdir -p "$temp/connections"
cat >"$temp/peer" <<'PEER'
#!/bin/bash
printf '\033]2;control-connected\007'
read -r line || :
PEER
chmod +x "$temp/peer"
printf '[general]\ntype=local\n[local]\ncommand_line=%s/peer\n' "$temp" >"$temp/connections/Local.ini"
"$binary" --launcher "$temp" >"$temp/first.log" 2>&1 &
first=$!
launcher=$(timeout 15 xdotool search --sync --onlyvisible --all --pid "$first" --name '^Local - elder-terms$' |head -1)
"$binary" --launcher "$temp" >"$temp/second.log" 2>&1 &
second=$!
timeout 8 bash -c 'while kill -0 "$1" 2>/dev/null; do sleep .05; done' _ "$second"
wait "$second"
second=
[[ $(xdotool search --onlyvisible --name '^Local - elder-terms$' |wc -l) == 1 ]]
"$ctl" open-application
"$ctl" open-connection Local
terminal=$(timeout 15 xdotool search --sync --onlyvisible --name '^control-connected$' |head -1)
xdotool windowfocus --sync "$terminal"
xdotool key ctrl+shift+w
xdotool windowfocus --sync "$launcher"
xdotool key ctrl+q
wait "$first"
first=
