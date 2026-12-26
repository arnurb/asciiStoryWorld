#!/bin/sh
# Build (if needed) and launch the game. Extra arguments are passed through,
# e.g.  ./run.sh --region data/regions/other.txt
set -e
cd "$(dirname "$0")"
make -s
exec ./build/asciigame "$@"
