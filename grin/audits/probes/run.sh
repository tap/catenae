#!/bin/sh
# Copyright 2026 Timothy Place
# Run the public header checks and executable regressions with NDEBUG.
set -eu
cd "$(dirname "$0")/../.."
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
# Each header must work as the first include, and tolerate a second include.
printf '#include "grin.h"\n#include "grin.h"\n' > "$d/abi.c"
"${CC:-cc}" -Icapi -std=c11 -Wall -Wextra -Wpedantic -Werror -fsyntax-only "$d/abi.c"
"${CXX:-c++}" -Icapi -x c++ -std=c++17 -Wall -Wextra -Wpedantic -Werror -fsyntax-only "$d/abi.c"
for audit in 0 1; do
    for header in include/grin/*.h; do
        name=${header#include/}
        printf '#include "%s"\n#include "%s"\n' "$name" "$name" > "$d/header.cpp"
        "${CXX:-c++}" -Iinclude -std=c++17 -fno-exceptions -fno-rtti -DGRIN_AUDIT=$audit \
            -Wall -Wextra -Wpedantic -Werror -fsyntax-only "$d/header.cpp"
    done
    "${CXX:-c++}" -Iinclude -std=c++17 -O2 -DNDEBUG -fno-exceptions -fno-rtti \
        -DGRIN_AUDIT=$audit -Wall -Wextra -Wpedantic -Werror \
        audits/probes/observations.cpp src/*.cpp -o "$d/observe"
    echo "GRIN_AUDIT=$audit"
    "$d/observe"
done
"${CXX:-c++}" -Iinclude -std=c++17 -O2 -DNDEBUG -fno-exceptions -fno-rtti \
    -Wall -Wextra -Wpedantic -Werror audits/probes/periodic.cpp -o "$d/periodic"
"$d/periodic"
