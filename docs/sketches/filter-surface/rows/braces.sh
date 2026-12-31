#!/bin/bash
# Copyright 2026 Timothy Place
#
# braces.sh: what a call written with braces does under each form of the entries, each line compiled alone
# (g++ -std=c++17 -fsyntax-only). The columns: the mended tree without the rows; the sketch's form, a
# template whose arguments are deduced from the spec; the first sketch's form, a plain overload
# (-DSKETCH_ROWS_PLAIN_OVERLOADS); the plain overload with a band that must be written
# (-DSKETCH_ROWS_BAND_WRITTEN as well); and the deduced form with a band that must be written.
B=/tmp/claude-0/s/726186548417/scratchpad/next/fs-build-rows
cd $B || exit 1
mkdir -p $B/braces
try() { # tree, flags..., then the expression on stdin's file
  local tree=$1; shift
  if g++ -std=c++17 -fsyntax-only -I$B/$tree/include -I$B/b-tree/catenae/generated/include "$@" $B/braces/case.cpp 2> $B/braces/err.txt; then
    printf "%-12s" "compiles"
  elif grep -q "ambiguous" $B/braces/err.txt; then printf "%-12s" "ambiguous"
  else printf "%-12s" "no"; fi
}
printf "%-74s %-12s%-12s%-12s%-12s%-12s\n" "the call" "mended" "deduced" "plain" "plain+writ." "deduced+writ."
while IFS= read -r line; do
  [ -z "$line" ] && continue
  printf '#include "catenae/biquad.h"\n#include "catenae/ramped_biquad.h"\n#include "catenae/svf.h"\nusing namespace catenae;\nconstexpr biquad_rows<1>::table_type k_one = biquad_rows<1>::unity();\nvoid f() { auto x = %s; (void)x; }\n' "$line" > $B/braces/case.cpp
  printf "%-74s " "$line"
  if echo "$line" | grep -q "_rows\|stage_latency"; then printf "%-12s" "-"; else
    sed -i 's/^constexpr biquad_rows.*$//' $B/braces/case.cpp; try mend
    printf '#include "catenae/biquad.h"\n#include "catenae/ramped_biquad.h"\n#include "catenae/svf.h"\nusing namespace catenae;\nconstexpr biquad_rows<1>::table_type k_one = biquad_rows<1>::unity();\nvoid f() { auto x = %s; (void)x; }\n' "$line" > $B/braces/case.cpp
  fi
  try tree; try tree -DSKETCH_ROWS_PLAIN_OVERLOADS; try tree -DSKETCH_ROWS_PLAIN_OVERLOADS -DSKETCH_ROWS_BAND_WRITTEN; try tree -DSKETCH_ROWS_BAND_WRITTEN
  printf "\n"
done <<'CASES'
biquad_design<float>::from_spec({})
biquad_design<float, 2>::from_spec({})
biquad<float, 2>::from_spec({})
ramped_biquad_design<float>::from_spec({}, 480)
ramped_biquad<float, 2>::from_spec({}, 480)
svf_design<float, 1>::from_spec({})
svf_design<float, 2>::from_spec({})
svf<float, 2, 2>::from_spec({})
butterworth_design<float, 4>::from_spec({})
biquad_design<float>::from_spec({biquad_response::lowpass, 0.1, 0.7, 0.0})
svf_design<float, 2>::from_spec({svf_response::lowpass, 0.1f})
biquad_design<float>::from_spec(biquad_spec{})
biquad_design<float>::from_spec(biquad_rows<1>{})
biquad_design<float>::from_spec(biquad_rows<1>{k_one})
biquad_design<float>::from_spec(biquad_rows<1>{k_one, 0.0})
biquad_design<float>::from_spec(biquad_rows<1>{k_one, 0.0, latency_band::passband})
biquad_design<float>::from_spec(biquad_rows<1>{}.with_band(latency_band::passband))
biquad_design<float>::from_spec(biquad_rows<1>{k_one}, stage_latency{1.0f, 0.5f})
biquad_design<float>::from_spec({k_one, 0.0, latency_band::passband})
biquad_design<float, 2>::from_spec(biquad_rows<1>{k_one, 0.0, latency_band::passband})
biquad<float, 2>::from_spec(biquad_rows<1>{k_one, 0.0, latency_band::passband})
ramped_biquad<float, 2>::from_spec(biquad_rows<1>{k_one, 0.0, latency_band::passband}, 480)
ramped_biquad_design<float>::from_spec(biquad_rows<1>{k_one, 0.0, latency_band::passband}, stage_latency{1.0f, 0.5f}, 480)
svf_design<float, 2>::from_spec(svf_rows<float, 2>{})
svf_design<q31, 2>::from_spec(svf_rows<q31, 2>{svf_rows<q31, 2>::unity(), 0.0f, latency_band::everywhere, 0})
svf<float, 2, 2>::from_spec(svf_rows<float, 2>{svf_rows<float, 2>::unity(), 0.0f, latency_band::everywhere, 0}, stage_latency{0.0f, 0.0f})
svf_design<float, 2>::from_spec(svf_rows<double, 2>{svf_rows<double, 2>::unity(), 0.0, latency_band::everywhere, 0})
svf_rows<float, 3>{svf_rows<float, 3>::unity(), 0.0f, latency_band::everywhere, 0}
CASES
