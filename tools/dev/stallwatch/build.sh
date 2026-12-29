#!/bin/bash
# tools/dev/stallwatch/build.sh <dir>: stallwatch.so, framewatch.so (preloaded) and soundwatch; see the head of each source
set -e
here=$(dirname "$0"); mkdir -p "$1"
g++ -std=c++20 -O1 -g -fPIC -shared $(pkg-config --cflags Qt6Core) "$here/stallwatch.cpp" -o "$1/stallwatch.so" $(pkg-config --libs Qt6Core) -ldl -lpthread
g++ -std=c++20 -O1 -fPIC -shared $(pkg-config --cflags Qt6Quick) "$here/framewatch.cpp" -o "$1/framewatch.so" $(pkg-config --libs Qt6Quick)
gcc -O1 -Wall $(pkg-config --cflags libpipewire-0.3) "$here/soundwatch.c" -o "$1/soundwatch" $(pkg-config --libs libpipewire-0.3) -lm
