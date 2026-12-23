// Copyright 2026 Timothy Place
// The Zig runner links a separate LLVM driver supplied by the test environment.
#include "harness.h"
extern "C" int grin_fuzzer_main(int*, char***, decltype(&grin_fuzz_input));
int            main(int argc, char** argv) {
    return grin_fuzzer_main(&argc, &argv, grin_fuzz_input);
}
