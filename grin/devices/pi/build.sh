#!/bin/sh
# Copyright 2026 Timothy Place
set -eu
out=${1:?absolute path to output program}
cd "$(dirname "$0")/../.."
"${CXX:-g++}" -std=c++17 -Wall -Wextra -Werror -O2 -Iinclude -fno-exceptions -fno-rtti \
    devices/pi/bridge.cpp src/*.cpp -o "$out"
