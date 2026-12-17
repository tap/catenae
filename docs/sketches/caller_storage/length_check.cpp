// Throwaway (docs/sketches/caller_storage): a backing's length checked where it enters the chain,
// at its reset. This program is its own handler: check_failed prints the code and ends the
// program, so each case is a run of its own.
//
//   build-cs/length_check short    a backing one value short of backing_size()  (code 12)
//   build-cs/length_check empty    an empty backing                              (code 12)
//   build-cs/length_check second   the second of two backings short              (code 12)
//   build-cs/length_check right    every length right, and one longer            (no check fails)
//
// Copyright 2026 Timothy Place

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "catenae/check.h"
#include "catenae/named.h"
#include "delay_line_sketch.h"

CATENAE_BEGIN_NAMESPACE

void check_failed(check code) noexcept {
    std::printf("check_failed: code %d\n", static_cast<int>(code));
    std::exit(0);
}

CATENAE_END_NAMESPACE

using namespace catenae;
using sketch::delay_line;
using sketch::delay_read;

namespace {

struct slap {};
struct echo {};

} // namespace

int main(int argc, char** argv) {
    const char* what = argc > 1 ? argv[1] : "right";
    using H2         = delay_line<float, 2, delay_read::hermite>;
    const auto d     = sketch::delay_line_design<float, delay_read::hermite>::from_spec({480, 0.37f, 1000, 64}).value();
    const std::size_t size = H2(d).backing_size();
    std::vector<float> line(size);
    std::vector<float> other(size + 1);
    if (std::strcmp(what, "short") == 0) {
        const auto             c = chain(H2(d));
        memory_of<decltype(c)> m{};
        c.reset(m.state, backing<H2>(span<float>(line.data(), size - 1)));
    }
    else if (std::strcmp(what, "empty") == 0) {
        const auto             c = chain(H2(d));
        memory_of<decltype(c)> m{};
        std::vector<float>     none;
        c.reset(m.state, backing<H2>(none));
    }
    else if (std::strcmp(what, "second") == 0) {
        const auto             c = name<slap>(H2(d)) | name<echo>(H2(d));
        memory_of<decltype(c)> m{};
        c.reset(m.state, backing<slap>(line), backing<echo>(span<float>(other.data(), size - 1)));
    }
    else {
        const auto             c = name<slap>(H2(d)) | name<echo>(H2(d));
        memory_of<decltype(c)> m{};
        c.reset(m.state, backing<slap>(line), backing<echo>(other));
    }
    std::printf("no check failed\n");
    return 0;
}
