// Copyright 2026 Timothy Place and the catenae contributors
//
// The references C8 checks the asynchronous converter's banks and resampler against (PLAN.md
// section 10, C8): SampleRateTap's own polyphase_filter_bank and fractional_resampler, built
// here at its four profiles at 48 kHz. catenae has no submodules (D3) and SampleRateTap is C++20,
// so this program is not part of any catenae build: it is built and run out of tree, against
// SampleRateTap at 4496888 with DspTap at its submodule pin, 4b30a02, and its output is committed
// as tests/support/async_fingerprints.h. Run it on the hosted Linux leg's toolchain (GCC 13,
// glibc), whose sine the banks were made with, at contraction off:
//
//   git -C DspTap worktree add ../dsptap-4b30a02 4b30a02
//   g++-13 -std=c++20 -O2 -ffp-contract=off -I SampleRateTap/async/include
//          -I dsptap-4b30a02/include tools/reference/srt_async_fingerprints.cpp -o fingerprints
//   ./fingerprints > tests/support/async_fingerprints.h
//   clang-format -i tests/support/async_fingerprints.h   (the pinned version, as pre-commit runs it)
//
// What it writes, each hash FNV-1a-64 over one sample word a step:
//   - each bank's table as polyphase_filter_bank builds it in float, Q15 (Q1.14) and Q31 (Q1.30),
//     and in double the prototype DspTap designs, gathered into the same layout;
//   - the resampler's output in Q15 and Q31, mono and stereo, from the input of
//     tests/test_async_reference.h, primed and then run in blocks of 64, 37, 1 and 100 frames to
//     256 frames at a deviation of +5e-3 and of -5e-3 (a slip each way within the run);
//   - the same in float, stereo, as values: SampleRateTap accumulates in double and catenae in
//     float (D36), so float is compared to a tolerance.
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <span>
#include <type_traits>
#include <vector>

#include "tap/dsp/kaiser.h"
#include "tap/sr/async/polyphase_filter.h"

namespace {

    namespace as = tap::sr::async;

    constexpr std::size_t k_in_frames  = 1024;
    constexpr std::size_t k_out_frames = 256;
    constexpr double      k_rate       = 48000.0;
    constexpr double      k_eps[2]     = {5e-3, -5e-3};

    template <typename S>
    std::uint64_t fnv1a64(const S* data, std::size_t count) {
        using bits      = std::conditional_t<sizeof(S) == 8u, std::uint64_t,
                                             std::conditional_t<sizeof(S) == 4u, std::uint32_t, std::uint16_t>>;
        std::uint64_t h = 0xcbf29ce484222325u;
        for (std::size_t i = 0; i < count; ++i) {
            bits b = 0;
            std::memcpy(&b, &data[i], sizeof b);
            h ^= b;
            h *= 0x100000001b3u;
        }
        return h;
    }

    std::uint32_t next(std::uint32_t& s) {
        s ^= s << 13u;
        s ^= s >> 17u;
        s ^= s << 5u;
        return s;
    }

    /// tests/test_async_reference.h's input: xorshift32 at half of full scale.
    template <typename S>
    std::vector<S> input(std::size_t ch) {
        std::vector<S> v(k_in_frames * ch);
        std::uint32_t  s = 0x2545F491u;
        for (S& x : v) {
            const std::uint32_t r = next(s);
            if constexpr (std::is_floating_point_v<S>) {
                x = static_cast<S>(static_cast<double>(static_cast<std::int32_t>(r >> 8u) - (1 << 23)) / 16777216.0);
            }
            else if constexpr (std::is_same_v<S, std::int32_t>) {
                x = static_cast<std::int32_t>(r >> 1u) - (1 << 30);
            }
            else {
                x = static_cast<std::int16_t>(static_cast<std::int32_t>(r >> 17u) - (1 << 14));
            }
        }
        return v;
    }

    struct profile {
        const char*     name;
        as::filter_spec spec;
    };

    /// The double table: DspTap's prototype in polyphase_filter_bank's layout.
    std::vector<double> double_table(const as::filter_spec& f) {
        const std::size_t   l = f.num_phases;
        const std::size_t   t = f.taps_per_phase;
        std::vector<double> proto(l * t);
        const double        cutoff = (f.passband_hz + f.stopband_hz) / k_rate;
        if (f.image_zeros) {
            tap::dsp::design_prototype_compensated(proto, l, cutoff, tap::dsp::kaiser_beta(f.stopband_atten_db),
                                                   f.passband_hz / k_rate);
        }
        else {
            tap::dsp::design_prototype(proto, l, cutoff, tap::dsp::kaiser_beta(f.stopband_atten_db));
        }
        std::vector<double> table((l + 1) * t);
        for (std::size_t p = 0; p < l; ++p) {
            for (std::size_t u = 0; u < t; ++u) {
                table[p * t + (t - 1 - u)] = proto[u * l + p];
            }
        }
        table[l * t] = 0.0;
        for (std::size_t u = 1; u < t; ++u) {
            table[l * t + u] = table[u - 1];
        }
        return table;
    }

    template <typename S>
    std::uint64_t table_hash(const as::filter_spec& f) {
        const as::polyphase_filter_bank<S> bank(f, k_rate);
        return fnv1a64(bank.phase(0), (bank.num_phases() + 1) * bank.taps());
    }

    /// The resampler's output: primed, then blocks of 64, 37, 1 and 100 frames to k_out_frames.
    template <typename S, std::size_t Ch>
    std::vector<S> resampled(const as::filter_spec& f, double eps) {
        const as::polyphase_filter_bank<S> bank(f, k_rate);
        as::fractional_resampler<S, Ch>    rs(bank, 16);
        const std::vector<S>               in   = input<S>(Ch);
        std::size_t                        read = 0;
        const auto                         pop  = [&](S* dst, std::size_t most) noexcept {
            const std::size_t n = std::min(most, k_in_frames - read);
            std::memcpy(dst, in.data() + read * Ch, n * Ch * sizeof(S));
            read += n;
            return n;
        };
        std::vector<S> out(k_out_frames * Ch);
        if (!rs.prime(pop)) {
            std::fprintf(stderr, "prime failed\n");
        }
        constexpr std::size_t blocks[4] = {64, 37, 1, 100};
        std::size_t           done      = 0;
        for (std::size_t b = 0; done < k_out_frames; ++b) {
            const std::size_t want = std::min(blocks[b % 4], k_out_frames - done);
            done += rs.process(out.data() + done * Ch, want, eps, pop);
        }
        return out;
    }

    template <typename S, std::size_t Ch>
    std::uint64_t resampled_hash(const as::filter_spec& f, double eps) {
        const std::vector<S> out = resampled<S, Ch>(f, eps);
        return fnv1a64(out.data(), out.size());
    }

} // namespace

int main() {
    const profile profiles[4] = {{"fast", as::filter_spec::fast()},
                                 {"balanced", as::filter_spec::balanced()},
                                 {"program", as::filter_spec::program()},
                                 {"transparent", as::filter_spec::transparent()}};
    std::printf(R"(/// @file async_fingerprints.h
/// @brief SampleRateTap's asynchronous converter at 4496888, as fingerprints and values: written by
/// tools/reference/srt_async_fingerprints.cpp, never edited by hand.
// Copyright 2026 Timothy Place and the catenae contributors
#ifndef CATENAE_TESTS_SUPPORT_ASYNC_FINGERPRINTS_H
#define CATENAE_TESTS_SUPPORT_ASYNC_FINGERPRINTS_H

#include <cstdint>

namespace catenae_test {
    namespace async_reference {

        /// A bank's tables, FNV-1a-64 over each: double, float, Q1.14, Q1.30.
        struct table_row {
            std::uint64_t f64;
            std::uint64_t f32;
            std::uint64_t q15;
            std::uint64_t q31;
        };

        /// fast, balanced, program, transparent.
        inline constexpr table_row k_tables[4] = {
)");
    for (const profile& p : profiles) {
        const std::vector<double> d = double_table(p.spec);
        std::printf("            {0x%016llxu, 0x%016llxu, 0x%016llxu, 0x%016llxu}, // %s\n",
                    static_cast<unsigned long long>(fnv1a64(d.data(), d.size())),
                    static_cast<unsigned long long>(table_hash<float>(p.spec)),
                    static_cast<unsigned long long>(table_hash<std::int16_t>(p.spec)),
                    static_cast<unsigned long long>(table_hash<std::int32_t>(p.spec)), p.name);
    }
    std::printf(R"(        };

        /// The resampler's output hashed: Q15 mono, Q15 stereo, Q31 mono, Q31 stereo.
        struct resampled_row {
            std::uint64_t q15_mono;
            std::uint64_t q15_stereo;
            std::uint64_t q31_mono;
            std::uint64_t q31_stereo;
        };

        /// [bank][deviation]: +5e-3, then -5e-3.
        inline constexpr resampled_row k_resampled[4][2] = {
)");
    for (const profile& p : profiles) {
        std::printf("            {\n");
        for (const double eps : k_eps) {
            std::printf("                {0x%016llxu, 0x%016llxu, 0x%016llxu, 0x%016llxu},\n",
                        static_cast<unsigned long long>(resampled_hash<std::int16_t, 1>(p.spec, eps)),
                        static_cast<unsigned long long>(resampled_hash<std::int16_t, 2>(p.spec, eps)),
                        static_cast<unsigned long long>(resampled_hash<std::int32_t, 1>(p.spec, eps)),
                        static_cast<unsigned long long>(resampled_hash<std::int32_t, 2>(p.spec, eps)));
        }
        std::printf("            }, // %s\n", p.name);
    }
    std::printf(R"(        };

        /// The float resampler's stereo output, interleaved: [bank][deviation][frame * 2 + channel].
        inline constexpr float k_resampled_f32[4][2][%zu] = {
)",
                k_out_frames * 2);
    for (const profile& p : profiles) {
        std::printf("            {\n");
        for (const double eps : k_eps) {
            const std::vector<float> out = resampled<float, 2>(p.spec, eps);
            std::printf("                {\n");
            for (std::size_t i = 0; i < out.size(); i += 4) {
                std::printf("                    %af, %af, %af, %af,\n", static_cast<double>(out[i]),
                            static_cast<double>(out[i + 1]), static_cast<double>(out[i + 2]),
                            static_cast<double>(out[i + 3]));
            }
            std::printf("                },\n");
        }
        std::printf("            }, // %s\n", p.name);
    }
    std::printf(R"(        };

    } // namespace async_reference
} // namespace catenae_test

#endif // CATENAE_TESTS_SUPPORT_ASYNC_FINGERPRINTS_H
)");
    return 0;
}
