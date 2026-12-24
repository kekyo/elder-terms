#!/bin/bash
# Use a path with spaces and non-ASCII characters. No fallback to an interactive
# shell is allowed when a connection file is missing or invalid.
set -eu
temp=$(mktemp -d)
trap 'rm -rf -- "$temp"' EXIT
export SHELL=/bin/false OUTPUT="$temp/result" NO_AT_BRIDGE=1
profile="$temp/端末 接続.ini"
cat > "$temp/verify arguments" <<'SHELL'
#!/bin/bash
printf '%s\n' "$TERM" "$@" > "$OUTPUT"
SHELL
chmod +x "$temp/verify arguments"
cat > "$profile" <<INI
[general]
type=local
[local]
command_line='$temp/verify arguments' 'スペース を含む' '' 'literal *'
terminal_type=vt100
INI
"$1" -c "$profile"
diff -u <(printf '%s\n' vt100 'スペース を含む' '' 'literal *') "$OUTPUT"
rm "$OUTPUT"
sed -i 's/type=local/type=ssh/' "$profile"
if "$1" -c "$profile"; then exit 1; fi
[[ ! -e $OUTPUT ]]
if "$1" -c "$temp/missing.ini"; then exit 1; fi
