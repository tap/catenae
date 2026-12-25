#!/bin/sh
# Copyright 2026 Timothy Place
#
# The lead's reading of what the two UART images printed on CI, for the audit of the MIDI
# implementation (docs/audits/2026-12-22-midi-implementation.md). Throwaway evidence.
#
# For each run named, the summary line of each image in each Cortex-M job's log. The default is
# the two runs of main at 2c88668e: the push's and the nightly's.
#
#   sh docs/sketches/midi/audit-implementation/ci_uart.sh [RUN...]
set -eu
[ $# -gt 0 ] || set -- 50870294564 51056745802
for run in "$@"; do
    gh api "repos/tap/catenae/actions/runs/$run/jobs?per_page=100&page=1" \
        --jq '.jobs[] | select(.name | test("Cortex")) | "\(.id) \(.name)"' | while read -r id name; do
        gh api "repos/tap/catenae/actions/jobs/$id/logs" \
            | grep -o 'catenae_midi_uart[a-z_]*: 380 bytes[^"]*overruns: [a-zA-Z]*' | sort -u \
            | sed "s|^|$run, $name: |"
    done
done
