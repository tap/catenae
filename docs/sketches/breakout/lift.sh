#!/usr/bin/env bash
# Copyright 2026 Timothy Place
#
# The first spike: catenae's dynamics lifted, by sed, into a namespace of their own that sees
# catenae's public names (a using-directive) and not catenae::detail.
#
#   lift.sh CATENAE_ROOT WORK            builds the two dynamics examples over the lifted copy with
#                                        seam.h's using-declarations, and compares their output
#   lift.sh CATENAE_ROOT WORK --list     without seam.h: lists the names of catenae::detail it misses
#   lift.sh CATENAE_ROOT WORK --public   without seam.h: builds and compares (after the seam is public)
set -euo pipefail
C=$(cd "$1" && pwd); W=$2; MODE=${3:-}; HERE=$(cd "$(dirname "$0")" && pwd)
rm -rf "$W"; mkdir -p "$W/include/catedyn/detail" "$W/src" "$W/ex" "$W/ref"
cmake -S "$C" -B "$W/build" -DCMAKE_BUILD_TYPE=Release -DCATENAE_BUILD_TESTS=OFF -DCATENAE_BUILD_EXAMPLES=OFF \
      -DCATENAE_BUILD_CAPI=OFF >/dev/null
cmake --build "$W/build" -j"$(nproc)" >/dev/null
xform() { sed -E \
 -e 's#"catenae/(agc|agc_design|compressor|limiter|expander|dynamics_design|detect)\.h"#"catedyn/\1.h"#' \
 -e 's#"catenae/detail/dynamics_kernel\.h"#"catedyn/detail/dynamics_kernel.h"#' \
 -e 's#^CATENAE_BEGIN_NAMESPACE#namespace catedyn { namespace detail {} using namespace catenae;#' \
 -e 's#^CATENAE_END_NAMESPACE#}#' "$1"; }
for f in agc agc_design compressor limiter expander dynamics_design detect; do
  xform "$C/include/catenae/$f.h" > "$W/include/catedyn/$f.h"; done
xform "$C/include/catenae/detail/dynamics_kernel.h" > "$W/include/catedyn/detail/dynamics_kernel.h"
xform "$C/src/dynamics_design.cpp" > "$W/src/dynamics_design.cpp"
if [ -z "$MODE" ]; then cp "$HERE/seam.h" "$W/include/catedyn/detail/seam.h"
else printf '#ifndef CATEDYN_SEAM_H\n#define CATEDYN_SEAM_H\nnamespace catedyn { namespace detail {} }\n#endif\n' > "$W/include/catedyn/detail/seam.h"; fi
python3 "$HERE/lift_traits.py" "$W"/include/catedyn/*.h "$W/include/catedyn/detail/dynamics_kernel.h" "$W/src/dynamics_design.cpp"
lift() { sed -E \
 -e 's#"catenae/(agc|agc_design|compressor|limiter|expander|dynamics_design|detect)\.h"#"catedyn/\1.h"#' \
 -e 's#catenae::(compressor|limiter|expander|agc|detect::|unweighted|dynamics_)#catedyn::\1#g' "$1"; }
for f in dynamics.cpp dynamics_tables.h leveling.cpp leveling.h leveling_tables.h; do lift "$C/examples/$f" > "$W/ex/$f"; done
F="-std=c++17 -O2 -ffp-contract=off -fno-exceptions -fno-rtti -I$C/include -I$W/build/generated/include"
L="$W/build/libcatenae.a $W/build/CMakeFiles/catenae_trap_handler.dir/src/handler/trap.cpp.o"
if [ "$MODE" = "--list" ]; then
  for e in dynamics leveling; do
    clang++ $F -ferror-limit=0 -fsyntax-only -I"$W/include" -I"$W/ex" -I"$C/examples" "$W/ex/$e.cpp" 2>&1 || true
  done | grep -E "error: (use of undeclared identifier|no member named '[a-z_0-9]+' in namespace 'catedyn::detail'|no template named)" |
    sed -E "s/^[^ ]+ error: //; s/; did you mean.*//" | grep -vE "_strip(_q31)?_t'" | sort | uniq -c | sort -rn
  exit 0
fi
for e in dynamics leveling; do
  g++ $F -I"$C/examples" "$C/examples/$e.cpp" $L -o "$W/ref/$e"
  g++ $F -I"$W/include" -I"$W/ex" -I"$C/examples" "$W/ex/$e.cpp" "$W/src/dynamics_design.cpp" $L -o "$W/ex/$e"
  "$W/ref/$e" > "$W/ref/$e.out"; "$W/ex/$e" > "$W/ex/$e.out"
  cmp -s "$W/ref/$e.out" "$W/ex/$e.out" && echo "$e: lifted output identical ($(wc -l < "$W/ref/$e.out") lines)" || { echo "$e: DIFFERENT"; exit 1; }
done
[ -z "$MODE" ] && echo "seam: $(grep -c '^using' "$HERE/seam.h") names from catenae::detail" || echo "seam: none"
