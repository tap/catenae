#!/bin/sh
# Copyright 2026 Timothy Place
set -eu
dest=${1:?pass an absolute output executable path}
shift
cd "$(dirname "$0")/../../.."
"${CXX:-g++}" -std=c++17 -Igrin/include -fno-exceptions -fno-rtti -O2 -Wall -Wextra -Wpedantic -Werror "$@" \
    grin/devices/pico/host.cpp grin/src/*.cpp -o "$dest"
