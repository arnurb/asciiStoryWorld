#!/bin/sh
# Build every data/worlds/*.cmds script into a REGION file (same name, .txt)
# starting from a blank meadow, then print a validation line for each.
#   sh tools/build_worlds.sh            (after `make`)
set -u
cd "$(dirname "$0")/.."
BIN=./build/asciigame
for f in data/worlds/*.cmds; do
  out="${f%.cmds}.txt"
  rm -f "$out"
  msg=$($BIN --region /nonexistent/blank.txt --apply "$f" --out "$out" 2>&1 | grep -v "starting a blank region")
  printf '%-34s %s | %s\n' "$(basename "$f")" "$msg" "$($BIN --region "$out" --validate 2>&1)"
done
