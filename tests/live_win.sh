#!/usr/bin/env bash
# Builds and runs the live Windows checks, with the parts that don't share screen space side by side.
set -u
cd "$(dirname "$0")/.."
clang="${BLOOD_CC:-clang}"
"$clang" -std=c11 -Wall -Wextra -Werror -D_CRT_SECURE_NO_WARNINGS tests/live_win.c native/*_win.c -luser32 -lgdi32 -ldwmapi -lshcore -lruntimeobject -o live.exe || exit 1
out=$(mktemp -d)
status=0
pids=()
parts=(screen windows leaks stuck clipboard text)
for part in "${parts[@]}"; do ./live.exe "$part" > "$out/$part" 2>&1 & pids+=($!); done
for pid in "${pids[@]}"; do wait "$pid" || status=1; done
./live.exe pointer > "$out/pointer" 2>&1 || status=1
for part in "${parts[@]}" pointer; do cat "$out/$part"; done
rm -r "$out"
exit $status
