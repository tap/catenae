#!/bin/sh
# Copyright 2026 Timothy Place
# links.sh TREE BUILD_DIR...: what each designer links on the M4F. For each cuts_link_<family>_<format> image
# of each build directory (bench/link_probe.cpp: one from_spec() at run time and no printing; family 0 is
# butterworth_design<S, 8>, 1 is svf_design<S, 4>), its code size and the verdict of the library's link-stage
# gate, TREE/scripts/link_gate.py: "passes" where no software-double and no double maths routine is linked,
# else the count of them and the first names.
#   ./links.sh /path/to/tree /path/to/bm4f /path/to/bm4f-orig > links_m4f.txt
tree=$1
shift
for build in "$@"; do
    echo "$(basename "$build"):"
    for image in "$build"/bench/cuts_link_*; do
        case "$image" in *.map) continue ;; esac
        text=$(arm-none-eabi-size "$image" | awk 'NR == 2 {print $1}')
        verdict=$(python3 "$tree/scripts/link_gate.py" "$image" 2>&1 | tail -1 | sed -E 's#^[^:]*: ##' | cut -c1-150)
        echo "  $(basename "$image"): text $text bytes; $verdict"
    done
done
