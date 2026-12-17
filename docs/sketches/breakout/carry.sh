#!/usr/bin/env bash
# Copyright 2026 Timothy Place
#
# The second spike: the dynamics carried by port.py into namespace catedyn, every name of catenae's
# written catenae::name (names.txt), their nine test files and two examples carried with them, built
# against a built checkout of catenae and run.
#
#   carry.sh CATENAE_ROOT CATENAE_BUILD WORK      CATENAE_BUILD: a CMake build tree of the checkout, its battery built
#   carry.sh CATENAE_ROOT CATENAE_BUILD WORK --discover   finds names.txt again by compiling, into WORK/names.txt
set -euo pipefail
C=$(cd "$1" && pwd); B=$(cd "$2" && pwd); W=$3; MODE=${4:-}; HERE=$(cd "$(dirname "$0")" && pwd); O=$W/out
mkdir -p "$O/include/catedyn" "$W/obj"
printf '#ifndef CATEDYN_NAMESPACE_H\n#define CATEDYN_NAMESPACE_H\n#define CATEDYN_BEGIN_NAMESPACE namespace catedyn {\n#define CATEDYN_END_NAMESPACE }\n#endif\n' \
  > "$O/include/catedyn/namespace.h"
GEN=$B/generated/include; G=$B/_deps/googletest-src/googletest/include
I="-I$O/include -I$O/examples -I$O/tests -I$C/include -I$GEN -I$C/examples -I$C/tests/support -I$C/tests/fixtures -isystem $G"
if [ "$MODE" = "--discover" ]; then
  # A name is catenae's where `using catenae::NAME;` compiles over the public headers the dynamics include.
  is_catenae() { printf '#include "catenae/stage.h"\n#include "catenae/convert.h"\n#include "catenae/expected.h"\n#include "catenae/log_domain.h"\nusing catenae::%s;\n' "$1" |
                   clang++ -x c++ -std=c++17 -fsyntax-only -I"$C/include" -I"$GEN" - 2>/dev/null; }
  N=$W/names.txt; : > "$N"
  # Every identifier of the moved files that is a public name of catenae's, less three that are locals there.
  python3 - "$C" "$HERE" <<'PY' > "$W/identifiers.txt"
import pathlib, sys
sys.path.insert(0, sys.argv[2])
import port
ids = set()
for rel in port.MOVED:
    ids |= {m.group() for m in port.TOKEN.finditer((pathlib.Path(sys.argv[1]) / rel).read_text()) if m.lastgroup == "ident"}
print("\n".join(sorted(ids - {"fixed", "key", "stage"})))
PY
  for n in $(cat "$W/identifiers.txt"); do is_catenae "$n" && echo "catenae $n" >> "$N"; done
  python3 "$HERE/port.py" "$C" "$O" "$N"
  # A name a test or an example wrote catenae::NAME is catedyn's where `using catedyn::NAME;` now compiles.
  for n in $(cat "$O"/tests/* "$O"/examples/* | grep -oE '\bcatenae::(detail::)?[A-Za-z_][A-Za-z_0-9]*' | sed -E 's/.*:://' | sort -u); do
    for q in "catedyn::$n" "catedyn::detail::$n"; do
      printf '#include "catedyn/agc.h"\n#include "catedyn/compressor.h"\n#include "catedyn/expander.h"\n#include "catedyn/limiter.h"\nusing %s;\n' "$q" |
        clang++ -x c++ -std=c++17 -fsyntax-only $I - 2>/dev/null && echo "catedyn $n" >> "$N"
    done
  done
  echo "catedyn detect" >> "$N"   # a namespace, which a using-declaration does not name
  sort -u "$N" -o "$N"; diff "$N" "$HERE/names.txt" && echo "names.txt: as committed ($(wc -l < "$N") names)"
  exit 0
fi
python3 "$HERE/port.py" "$C" "$O" "$HERE/names.txt"
F="-std=c++17 -O2 -ffp-contract=off -fno-exceptions -fno-rtti $I"
L="$B/libcatenae.a $B/lib/libgtest_main.a $B/lib/libgtest.a -lpthread"
compile() { g++ $F -c "$1" -o "$W/obj/$(basename "$1").o"; }
export -f compile; export F W
ls "$O"/tests/test_*.cpp "$O/src/dynamics_design.cpp" "$C/tests/support/catenae_test/check_trap.cpp" \
   "$C/tests/support/catenae_test/floating_point.cpp" | xargs -P "${JOBS:-$(nproc)}" -I{} bash -c 'compile {}'
S="$W/obj/dynamics_design.cpp.o $W/obj/check_trap.cpp.o $W/obj/floating_point.cpp.o"
g++ "$W"/obj/test_dynamics.cpp.o "$W"/obj/test_dynamics_design.cpp.o "$W"/obj/test_dynamics_fixed.cpp.o $S $L -o "$W/tests_dynamics"
g++ "$W"/obj/test_agc.cpp.o "$W"/obj/test_agc_design.cpp.o "$W"/obj/test_agc_fixed.cpp.o $S $L -o "$W/tests_agc"
g++ "$W"/obj/test_detect.cpp.o "$W"/obj/test_keyed_dynamics.cpp.o $S $L -o "$W/tests_detect"
for t in dynamics agc detect; do printf "%s: " "$t"; "$W/tests_$t" --gtest_brief=1 2>&1 | grep -E '^\[ +(PASSED|FAILED) +\]' | tr '\n' ' '; echo; done
T="$B/CMakeFiles/catenae_trap_handler.dir/src/handler/trap.cpp.o"
for e in dynamics leveling; do
  g++ $F "$O/examples/$e.cpp" "$W/obj/dynamics_design.cpp.o" "$B/libcatenae.a" "$T" -o "$W/example_$e"
  g++ $F -I"$C/examples" "$C/examples/$e.cpp" "$B/libcatenae.a" "$T" -o "$W/reference_$e"
  cmp -s <("$W/example_$e") <("$W/reference_$e") && echo "example $e: output identical to catenae's" || echo "example $e: DIFFERENT"
done
echo "names: $(grep -c '^catenae ' "$HERE/names.txt") of catenae's written catenae::name, $(grep -c '^catedyn ' "$HERE/names.txt") of catedyn's renamed in the tests and examples"
