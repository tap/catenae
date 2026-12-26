#!/bin/sh
# Copyright 2026 Timothy Place
# After the levels' trees: the share's enumeration under ASan and UBSan, and the differential once more into a file.
V=/tmp/claude-0/s/118044722914/scratchpad/pfir2/verify
R=/home/user/catenae
while ! grep -q done $V/rerun/levels/status.txt 2>/dev/null; do sleep 5; done
cd $V
g++-13 -std=c++17 -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -Wall -Wextra -Wpedantic -Wshadow -fno-exceptions -fno-rtti \
    -ffp-contract=off -I$R/include -I$R/build/generated/include -I$R/docs/sketches/partitioned_fir/second -Isrc \
    src/share.cpp $R/src/handler/trap.cpp $R/build/libcatenae.a -o bin/share_san > out/share_san.build.txt 2>&1
echo "build exit $?" > out/post.status
./bin/share_san > out/share_san.txt 2>&1; echo "exit $?" >> out/share_san.txt
./bin/xdiff 2000 > out/xdiff.txt 2>&1; echo "exit $?" >> out/xdiff.txt
echo done >> out/post.status
