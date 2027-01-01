// Copyright 2026 Timothy Place
// Prints every bit of today's designs; built over the tree as it is and over the patched copy, and compared.
#include <cinttypes>
#include <cstdio>
#include <cstring>
#include <utility>
#include "catenae/ramped_biquad.h"
#include "catenae/svf.h"
#include "catenae/check.h"
using namespace catenae;
CATENAE_BEGIN_NAMESPACE
void check_failed(check, const char*, int) noexcept;
CATENAE_END_NAMESPACE
static long n_made = 0, n_refused = 0;
template <typename T> static void hex(T v) { std::uint64_t b = 0; std::memcpy(&b, &v, sizeof v); std::printf(" %" PRIx64, b); }
template <typename N> static void nums(const N& n) { hex(n.nominal_latency); hex(n.latency_deviation); hex(n.tail_frames); hex(n.practical_tail_frames); hex(n.flush_residue); std::puts(""); }
template <typename S, std::size_t O> static void bw() {
    for (double f : {1e-4, 4.1666e-4, 1e-3, 3e-3, 0.01, 1.0 / 48, 0.05, 0.1, 0.2, 0.25, 0.3, 0.4, 0.45, 0.49, 0.499}) {
        const auto d = butterworth_design<S, O>::from_spec(butterworth_spec{}.with_cutoff(f));
        if (!d) { ++n_refused; std::printf("refused %d\n", int(d.error())); continue; }
        ++n_made;
        for (const auto& r : d->table()) for (auto c : r) hex(c);
        nums(d->numbers());
    }
}
template <typename S> static void bws() { bw<S,2>(); bw<S,4>(); bw<S,6>(); bw<S,8>(); bw<S,10>(); bw<S,12>(); bw<S,14>(); bw<S,16>(); }
template <typename S, std::size_t K> static void sv() {
    using R = typename svf_spec<S>::real;
    for (int r = 0; r < 10; ++r) for (double f : {1e-4, 4.1666e-4, 0.001, 0.01, 0.05, 0.1, 0.25, 0.3, 0.45, 0.49})
        for (double res : {0.0, 0.5, 0.9}) {
            const auto sp = svf_spec<S>{}.with_response(svf_response(r)).with_frequency(R(f)).with_resonance(R(res)).with_q(R(0.5 + 3 * res)).with_position(R(res)).with_gain_db(R(12 * res - 6));
            const auto d = svf_design<S, K>::from_spec(sp);
            if (!d) { ++n_refused; std::printf("refused %d\n", int(d.error())); continue; }
            ++n_made;
            for (const auto& w : d->rows()) for (auto c : w) hex(c);
            for (const auto& w : d->derived()) for (auto c : w) hex(c);
            nums(d->numbers());
            if (f > 0.02 && f < 0.4 && res < 0.6) {
                const auto c = svf_controlled_design<S, K>::from_spec(sp, svf_control_range<S>{R(0.02), R(0.4)});
                if (c) nums(c->numbers()); else std::printf("refused %d\n", int(c.error()));
            }
        }
}
template <typename S> static void svs() { sv<S,1>(); sv<S,2>(); sv<S,4>(); }
int main() {
    bws<float>(); bws<double>(); bws<q15>(); bws<q31>(); bws<q4_27>();
    svs<float>(); svs<double>(); svs<q31>(); svs<q15>(); svs<q4_27>();
    std::fprintf(stderr, "made %ld refused %ld\n", n_made, n_refused);
}
