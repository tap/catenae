#!/bin/bash
# Copyright 2026 Timothy Place
#
# battery.sh: the library's six battery images the patch touches, built over the patched copy (the response
# sketch's pins/CMakeLists.txt, README.md) and run; prints each image's counts and, by the response sketch's
# failing.py, each failing test with its first failure, into failing.txt.
B=/tmp/claude-0/s/726186548417/scratchpad/next/fs-build-rows
S=/tmp/claude-0/s/726186548417/scratchpad/next/w-design/docs/sketches/filter-surface
cd $B || exit 1
nice -n 10 ninja -C $B/b-tree -j2 catenae catenae_trap_handler pins_biquad pins_surface pins_ramped pins_svf pins_svf_control pins_loudness > $B/pins-build.log 2>&1 || { tail -5 $B/pins-build.log; exit 1; }
mkdir -p $B/pins-final
for t in biquad surface ramped svf svf_control loudness; do
  nice -n 10 $B/b-tree/pins_$t > $B/pins-final/$t.txt 2>&1
  echo "pins_$t: $(grep -c '^\[       OK \]' $B/pins-final/$t.txt) pass, $(grep -c '^\[  FAILED  \].*(' $B/pins-final/$t.txt) fail"
done
python3 $S/response/failing.py $B/pins-final/*.txt | sed "s|$B/||g" > $S/rows/failing.txt
n() { grep -oE "[a-z_0-9]+(/[0-9]+)?\.[A-Z][A-Za-z0-9]+: [0-9]+ failed" $1 | sort; }
if diff <(n $S/rows/failing.txt) <(n $S/response/failing.txt) > /dev/null; then echo "the failing tests and their counts of failures are the mend's (response/failing.txt)"; else echo "the failing tests differ from the mend's:"; diff <(n $S/rows/failing.txt) <(n $S/response/failing.txt); fi
