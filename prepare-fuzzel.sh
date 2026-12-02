#!/bin/sh
set -eu
src=$1
patch_file=$2
out=$3
work=$(mktemp -d "${TMPDIR:-/tmp}/fuzzer-upstream.XXXXXXXX")
trap 'rm -rf "$work"' EXIT HUP INT TERM
cp "$src/application.c" "$src/application.h" "$src/xdg.c" "$work/"
(cd "$work" && patch -s -p1 < "$patch_file")
for file in application.c application.h xdg.c; do cp "$work/$file" "$out/$file"; done
cp "$src/xdg.h" "$src/icon.h" "$out/"
