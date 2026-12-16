// Throwaway (docs/sketches/key): the key's length checked where it enters the chain, at run time.
// This program is its own handler: check_failed prints the code and ends the program, so each
// case is a run of its own.
//
//   build-key/length_check short      a mono key one value short           (code 11)
//   build-key/length_check wide       a stereo key given one value a frame (code 11)
//   build-key/length_check room       a right key and too little output    (code 2, after the key)
//   build-key/length_check right      every length right                   (no check fails)
//
// Copyright 2026 Timothy Place

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "catenae/check.h"
#include "key_sketch.h"

CATENAE_BEGIN_NAMESPACE

void check_failed(check code) noexcept {
    std::printf("check_failed: code %d\n", static_cast<int>(code));
    std::exit(0);
}

CATENAE_END_NAMESPACE

using namespace catenae;

int main(int argc, char** argv) {
    const char* what = argc > 1 ? argv[1] : "right";
    const auto  cd   = compressor_design<float>::make(compressor_spec{-30.0, 4.0, 6.0, 48.0, 4800.0, 3.0}).value();
    using M          = sketch::compressor<float, 2, sketch::detect::key<1>>;
    using W          = sketch::compressor<float, 2, sketch::detect::key<2>>;
    std::vector<float> in(2 * 100, 0.1f);
    std::vector<float> out(2 * 100);
    std::vector<float> mono(100, 0.1f);
    std::vector<float> stereo(200, 0.1f);
    if (std::strcmp(what, "short") == 0) {
        const auto c = chain(M(cd));
        memory_of<decltype(c)> m{};
        c.reset(m.state);
        static_cast<void>(c.process(m, span<const float>(in), span<float>(out), key<M>(span<const float>(mono.data(), 99))));
    }
    else if (std::strcmp(what, "wide") == 0) {
        const auto c = chain(W(cd));
        memory_of<decltype(c)> m{};
        c.reset(m.state);
        static_cast<void>(c.process(m, span<const float>(in), span<float>(out), key<W>(span<const float>(mono))));
    }
    else if (std::strcmp(what, "room") == 0) {
        const auto c = chain(M(cd));
        memory_of<decltype(c)> m{};
        c.reset(m.state);
        static_cast<void>(
            c.process(m, span<const float>(in), span<float>(out.data(), 2 * 99), key<M>(span<const float>(mono))));
    }
    else {
        const auto c = chain(W(cd));
        memory_of<decltype(c)> m{};
        c.reset(m.state);
        static_cast<void>(c.process(m, span<const float>(in), span<float>(out), key<W>(span<const float>(stereo))));
    }
    std::printf("no check failed\n");
    return 0;
}
