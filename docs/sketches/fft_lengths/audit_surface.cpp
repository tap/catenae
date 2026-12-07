// The lead's check for the audit of docs/design/fft_lengths.md, findings 1 and 2: built against a copy
// of include/catenae with section 6's rows applied as written (audit_patch.py), and src/window.cpp
// compiled against that copy unchanged, as the first pull request would leave them.
//
// Copyright 2026 Timothy Place

#include <catenae/fft.h>
#include <catenae/window.h>

#include <array>
#include <cmath>
#include <cstdio>

using namespace catenae;

// The predicates' answers for q31 at 960, and what compiles beside them.
static_assert(!fft_accepts_constant<q31>(960), "q31 does not take 960");
static_assert(fft_has_tables(960), "the format-free predicate does");
static_assert(window_design<q15, 960>::half_size == 481u, "a q15 window at 960 compiles");

#if defined(AUDIT_Q31_PLAN)
// A constant q31 plan at 960: compiles, and the link fails on its tables.
std::array<complex<std::int32_t>, 481> s_frame;
int main() {
    fft_fixed_plan<q31, 960>{}.forward(s_frame);
    return 0;
}
#elif defined(AUDIT_SCRATCH)
// The call the STFT makes at a length with a scratch (stft.h, frame()): which run_forward it references.
std::array<complex<float>, 481> s_frame;
std::array<complex<float>, fft_scratch_size<float>(960)> s_scratch;
void forward_as_the_stft_does() {
    constexpr auto plan = fft_plan<float>::of<960>();
    plan.forward(span<complex<float>, 481>(s_frame), span<complex<float>, fft_scratch_size<float>(960)>(s_scratch));
}
#else
// A Hann window at 960 from make(), the library's src/window.cpp unchanged.
std::array<float, 481> s_half;
int main() {
    const auto w = window_design<float, 960>::make(window_shape::hann, span<float, 481>(s_half));
    double worst = 0.0;
    for (std::size_t n = 0; n <= 480; ++n) {
        const double want = 0.5 - 0.5 * std::cos(2.0 * 3.14159265358979323846 * static_cast<double>(n) / 960.0);
        worst             = std::fmax(worst, std::fabs(static_cast<double>(w.half()[n]) - want));
    }
    const double at1024 = 0.5 - 0.5 * std::cos(2.0 * 3.14159265358979323846 * 480.0 / 1024.0);
    std::printf("window: hann at 960 by make(): w[240] = %.9f (0.5), w[480] = %.9f (1.0), largest error %.4f;"
                " Hann(1024) at 480 is %.9f\n",
                static_cast<double>(w.half()[240]), static_cast<double>(w.half()[480]), worst, at1024);
    return 0;
}
#endif
