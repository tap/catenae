// Copyright 2026 Timothy Place
// An svf whose spec asks an order under its type's: the output against the type of that order's own sections.
//   float, double: bit for bit, at rest and through two ramps of the corner, over noise and then silence into
//   the flush to zero (frames that differ in value, and frames that differ in the sign of a zero alone);
//   q15, q31, Q4.27: the frames that differ, by how many of the last bit, and the rate; the patched copy rounds an
//   idle section's joint and then the output, the exact type the output once.
// Orders 1 to 7 in a type of four sections, a high-pass at 100 Hz and a low-pass at 1 kHz of 48 kHz, noise of
// peak 0.5. argv[1]: the frames of each fixed-point case (default 2,000,000); argv[2]: 1 to run the float part alone.
//
//   ./build.sh TREE OUT/svf_last_bit svf_last_bit.cpp && OUT/svf_last_bit > svf_last_bit.txt
//   OUT/svf_last_bit 33554432 0 > svf_last_bit_long.txt      (2^25 frames a case)
#include <cstdlib>
#include "cuts_support.h"
using namespace cuts;

template <typename S, std::size_t K>
std::vector<storage_t<S>> run(const svf_design<S, K>& a, const svf_design<S, K>& b, const std::vector<storage_t<S>>& x,
                              std::size_t first, std::size_t second) {
    using V = storage_t<S>;
    using T = svf<S, 1, K>;
    T stage{a};
    auto st = std::make_unique<typename T::state>();
    typename T::workspace w{};
    stage_traits<T>::reset(stage, *st);
    std::vector<V> y(x.size());
    for (std::size_t i = 0; i < x.size();) {
        if (i == first) {
            stage.set_design(b);
        }
        if (i == second) {
            stage.set_design(a);
        }
        const std::size_t n = std::min<std::size_t>(4096, x.size() - i);
        stage.run(*st, w, span<const V>(x.data() + i, n), span<V>(y.data() + i, n));
        i += n;
    }
    return y;
}

struct tally {
    long cases = 0, frames = 0, value = 0, sign = 0, more_than_one = 0, cases_differing = 0;
    template <typename V>
    void add(const std::vector<V>& a, const std::vector<V>& b) {
        ++cases;
        frames += long(a.size());
        long d = 0;
        for (std::size_t i = 0; i < a.size(); ++i) {
            if (a[i] != b[i]) {
                ++value;
                ++d;
                more_than_one += std::fabs(double(a[i]) - double(b[i])) > 1.0;
            }
            else if (std::memcmp(&a[i], &b[i], sizeof(V)) != 0) {
                ++sign;
            }
        }
        cases_differing += d != 0;
    }
};

template <typename S, std::size_t N>
void order(tally& t, std::size_t frames, bool ramps) {
    using V = storage_t<S>;
    constexpr std::size_t K = (N + 1) / 2;
    std::vector<V> x = noise<S>(frames, 0.5, 11);
    if (ramps) {
        std::fill(x.begin() + long(frames) - long(frames) / 3, x.end(), V{});
    }
    const std::size_t first = ramps ? 8192 * 6 : frames, second = ramps ? 8192 * 12 : frames;
    for (const double f : {100.0 / 48000, 1000.0 / 48000}) {
        const int hp = f < 0.01;
        const std::uint32_t r = ramps ? 1024 : 0;
        const auto wide = svf_design<S, 4>::from_spec(sv<S>(f, hp, N, 0.0, r));
        const auto wide2 = svf_design<S, 4>::from_spec(sv<S>(3 * f, hp, N, 0.0, r));
        const auto own = svf_design<S, K>::from_spec(sv<S>(f, hp, N, 0.0, r));
        const auto own2 = svf_design<S, K>::from_spec(sv<S>(3 * f, hp, N, 0.0, r));
        if (!wide || !own || !wide2 || !own2) {
            std::printf("  order %zu at %g: refused\n", N, f);
            continue;
        }
        t.add(run<S, 4>(*wide, *wide2, x, first, second), run<S, K>(*own, *own2, x, first, second));
    }
}

template <typename S>
void format(const char* name, std::size_t frames, bool ramps) {
    tally all;
    std::printf("%-6s %s\n", name, ramps ? "at rest, two ramps of the corner, then silence" : "at rest");
    const auto line = [&](std::size_t n, const tally& t) {
        std::printf("  order %zu: %ld cases, %ld frames: %ld differ in value (in %ld cases; %ld by more than one of the last "
                    "bit), %ld in the sign of a zero alone",
                    n, t.cases, t.frames, t.value, t.cases_differing, t.more_than_one, t.sign);
        if (t.value > 0) {
            std::printf("; one frame in %.3g, 2^%.1f", double(t.frames) / double(t.value),
                        std::log2(double(t.value) / double(t.frames)));
        }
        std::puts("");
    };
    const auto one = [&](std::size_t n, auto&& f) {
        tally t;
        f(t);
        line(n, t);
        all.cases += t.cases;
        all.frames += t.frames;
        all.value += t.value;
        all.sign += t.sign;
        all.more_than_one += t.more_than_one;
        all.cases_differing += t.cases_differing;
    };
    one(1, [&](tally& t) { order<S, 1>(t, frames, ramps); });
    one(2, [&](tally& t) { order<S, 2>(t, frames, ramps); });
    one(3, [&](tally& t) { order<S, 3>(t, frames, ramps); });
    one(4, [&](tally& t) { order<S, 4>(t, frames, ramps); });
    one(5, [&](tally& t) { order<S, 5>(t, frames, ramps); });
    one(6, [&](tally& t) { order<S, 6>(t, frames, ramps); });
    one(7, [&](tally& t) { order<S, 7>(t, frames, ramps); });
    std::printf("  all:    ");
    line(0, all);
}

int main(int argc, char** argv) {
    flush_to_zero();
    const std::size_t frames = argc > 1 ? std::size_t(std::atoll(argv[1])) : 2000000;
    const bool fixed_alone = argc > 2 && argv[2][0] == '0';
    if (!fixed_alone) {
        format<float>("float", 196608, true);
        format<double>("double", 196608, true);
    }
    format<q15>("q15", frames, false);
    format<q31>("q31", frames, false);
    format<q4_27>("q4_27", frames, false);
    if (!fixed_alone) {
        format<q15>("q15", 196608, true);
        format<q31>("q31", 196608, true);
        format<q4_27>("q4_27", 196608, true);
    }
}
