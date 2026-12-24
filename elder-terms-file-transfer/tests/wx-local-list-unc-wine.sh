#!/bin/bash
# Exercise a private Wine UNC mapping without creating a system share.
set -eu

binary=$1
temp=$(mktemp -d)
export WINEPREFIX="$temp/prefix" WINEARCH=win64 WINEDEBUG=-all
cleanup() {
  chmod 0755 "$temp/readonly" 2>/dev/null || true
  wineserver -k 2>/dev/null || true
  rm -rf -- "$temp"
}
trap cleanup EXIT

mkdir -p "$temp/share" "$temp/readonly"
printf unc > "$temp/share/unc-marker.txt"
printf 'read only' > "$temp/readonly/read-only-marker.txt"
wineboot --init
wineserver -w
mkdir -p "$WINEPREFIX/dosdevices/unc/testhost"
ln -s "$temp/share" "$WINEPREFIX/dosdevices/unc/testhost/testshare"
chmod 0555 "$temp/readonly"
test ! -w "$temp/readonly"

export ELDER_TERMS_TEST_UNC_ROOT='\\testhost\testshare'
export ELDER_TERMS_TEST_READ_ONLY_PATH="Z:$temp/readonly"
wine "$binary"
