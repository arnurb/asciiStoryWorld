#!/bin/sh
# Build one command script from a blank meadow, validate it, and render a
# screenshot for judging:   sh tools/judge_region.sh data/archive/pilot/x.cmds
set -u
cd "$(dirname "$0")/.."
f="$1"; out="${f%.cmds}.txt"; png="${f%.cmds}.bmp"
./build/asciigame --region /nonexistent/blank.txt --apply "$f" --out "$out" 2>&1 | grep -v "starting a blank region"
./build/asciigame --region "$out" --validate
timeout 20 ./build/asciigame --region "$out" --screenshot "$png" >/dev/null 2>&1 && echo "screenshot: $png"
