#!/bin/sh
# mister/agpl/tests/run.sh: builds main_test.cpp for the PC and runs it against the host build of th06
# (make -f mister/Makefile first: build/host/th06) and mister/th06-mister.sh's reader.
# TH06_DATA=<a folder with the game's .DAT files and a font (.ttc / .ttf)>: the game will not run without them.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../.." && pwd)
work=$root/build/agpl-test
mkdir -p "$work"
g++ -std=c++17 -O1 -Wall -I"$here/../main" -DWORK="\"$work\"" -DSCRIPT="\"$root/mister/th06-mister.sh\"" \
    -DTH06="\"$root/build/host/th06\"" -o "$work/main_test" "$here/main_test.cpp"
"$work/main_test"
