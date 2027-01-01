// Copyright 2026 Timothy Place
// A cut's designer counted: from_spec() for a high-pass of CUT_ORDER in the largest type, at 20 corners from the
// format's lowest it makes at every order to 0.45, each call bracketed (the harness's callmax form: the plugin
// prints the largest call and the total). CUT_FAMILY 0 `butterworth_design<S, 8>`, 1 `svf_design<S, 4>`.
// What the image links is read from its symbols (README.md).
#include <array>
#include <cinttypes>
#include <cstdio>
#include <cstring>
#include "call_marker.h"
#include "catenae/catenae.h"
using namespace catenae;
using S = CUT_S;
extern "C" void catenae_host_counted() noexcept;
namespace {
volatile float corner;
std::uint64_t h = 14695981039346656037ull;
template <typename T>
void fold(const T& v) {
    unsigned char b[sizeof(T)];
    std::memcpy(b, &v, sizeof v);
    for (const unsigned char c : b) {
        h = (h ^ c) * 1099511628211ull;
    }
}
} // namespace

extern "C" CATENAE_NOINLINE void catenae_host_counted() noexcept {
#if CUT_FAMILY == 0
    const auto d = butterworth_design<S, 8>::from_spec(
        butterworth_spec{}.with_cutoff(corner).with_response(butterworth_response::highpass).with_order(CUT_ORDER));
    if (d) {
        fold(d->table());
    }
#else
    using R = typename svf_spec<S>::real;
    const auto d = svf_design<S, 4>::from_spec(
        svf_spec<S>{}.with_frequency(R(corner)).with_response(svf_response::highpass).with_order(CUT_ORDER));
    if (d) {
        fold(d->rows());
    }
#endif
    fold(d.has_value());
}

int main() {
    detail::flush_to_zero_as_stated<float>();
    float f = 0.002f; // 96 Hz of 48 kHz: above every format's lowest corner in both families
    for (int i = 0; i < 20; ++i) {
        corner = f;
        catenae_call_begin();
        catenae_host_counted();
        catenae_call_end();
        f *= 1.3298f; // 0.002 to 0.45 in 19 steps
    }
    std::printf("CATENAE_ICOUNT_DONE ok=1 checksum=%08" PRIx32 "%08" PRIx32 "\n", std::uint32_t(h >> 32), std::uint32_t(h));
    return 0;
}
