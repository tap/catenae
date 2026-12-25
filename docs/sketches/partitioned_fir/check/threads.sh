#!/bin/sh
# Copyright 2026 Timothy Place
# My two-thread test over the real exchange and stage: plain and under the thread sanitizer.
V=/tmp/claude-0/s/118044722914/scratchpad/pfir2/verify
O=$V/out/xthreads.txt
: > $O
while ! grep -q done $V/rerun/together/status.txt 2>/dev/null; do sleep 5; done
run() { echo "\$ $*" >> $O; "$@" >> $O 2>&1; echo "exit $?" >> $O; }
cd $V
# POSTS SLOTS FORM SPREAD FIRST
run ./bin/xthreads 30000 2 0 0 0
run ./bin/xthreads 30000 2 0 7 4294967000
run ./bin/xthreads 30000 3 0 0 4294967000
run ./bin/xthreads 30000 3 0 7 0
run ./bin/xthreads 30000 4 0 16 2147483000
run ./bin/xthreads 30000 2 10 7 0
run ./bin/xthreads 30000 3 10 7 4294967000
export TSAN_OPTIONS="halt_on_error=0 exitcode=66"
run ./bin/xthreads_tsan 3000 2 0 0 0
run ./bin/xthreads_tsan 3000 2 0 7 4294967000
run ./bin/xthreads_tsan 3000 3 0 7 4294967000
run ./bin/xthreads_tsan 3000 4 0 16 0
run ./bin/xthreads_tsan 3000 3 10 7 0
# The mistake, to be seen: released straight after the take.
run ./bin/xthreads 30000 2 1 7 0
run ./bin/xthreads 30000 3 1 0 0
export TSAN_OPTIONS="halt_on_error=1 exitcode=66"
run ./bin/xthreads_tsan 3000 2 1 7 0
echo done >> $O
