// Copyright 2026 Timothy Place and the catenae contributors
//
// The fingerprints C7 checks rational's stages against (PLAN.md section 10, C7): SampleRateTap's
// own rational stage, run here on a fixed input in double, Q15 and Q31, each output hashed with
// FNV-1a-64. catenae has no submodules (D3) and SampleRateTap is C++20, so this program is not
// part of any catenae build: it is built and run out of tree, against SampleRateTap at 4496888
// with DspTap at its submodule pin, 4b30a02, and its output is committed as
// tests/support/rational_fingerprints.h. Run it on the hosted Linux leg's toolchain (GCC 13,
// glibc), whose sine the designs were made with, at contraction off, with SampleRateTap's
// rational headers and DspTap's on the include path:
//
//   git -C DspTap worktree add ../dsptap-4b30a02 4b30a02
//   g++-13 -std=c++20 -O2 -ffp-contract=off -I SampleRateTap/rational/include
//          -I dsptap-4b30a02/include tools/reference/srt_rational_fingerprints.cpp -o fingerprints
//   ./fingerprints stages > tests/support/rational_fingerprints.h
//   ./fingerprints chains > tests/support/rational_chain_fingerprints.h
//
// The input is tests/test_rational_reference.h's: two channels of 240 frames from xorshift32,
// interleaved, at half of full scale; in double each value a multiple of 2^-24, so float holds it
// exactly. Each stage runs from rest in one call of process(), at its profile's design divisor 1.
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <type_traits>
#include <vector>

#include "tap/sr/rational/chain.h"
#include "tap/sr/rational/stage.h"

namespace {

    namespace rt = tap::sr::rational;

    constexpr std::size_t k_frames       = 240; // a stage's input
    constexpr std::size_t k_chain_frames = 480; // a chain's
    constexpr std::size_t k_channels     = 2;

    /// FNV-1a-64 over the output, one sample word per step (tests/test_fft.cpp's fold).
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

    template <typename S>
    std::vector<S> input(std::size_t frames) {
        std::vector<S> v(frames * k_channels);
        std::uint32_t  s = 0x2545F491u;
        for (S& x : v) {
            const std::uint32_t r = next(s);
            if constexpr (std::is_same_v<S, double>) {
                x = static_cast<double>(static_cast<std::int32_t>(r >> 8u) - (1 << 23)) / 16777216.0;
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

    struct result {
        std::uint64_t hash;
        std::size_t   frames;
    };

    template <typename S, typename R>
    result run(const rt::profile& p) {
        rt::basic_stage<S, k_channels, R> stage(p);
        const std::vector<S>              in = input<S>(k_frames);
        std::vector<S>                    out(stage.outputs_for(k_frames) * k_channels);
        const std::size_t                 n = stage.process(in.data(), k_frames, out.data());
        return {fnv1a64(out.data(), n * k_channels), n};
    }

    template <typename R>
    void row(std::size_t profile_index, const rt::profile& p) {
        const result d = run<double, R>(p);
        const result a = run<std::int16_t, R>(p);
        const result b = run<std::int32_t, R>(p);
        if (a.frames != d.frames || b.frames != d.frames) {
            std::fprintf(stderr, "the formats wrote different counts\n");
        }
        std::printf("            {%u, %u, %zu, %zu, 0x%016llxu, 0x%016llxu, 0x%016llxu},\n",
                    static_cast<unsigned>(R::k_up), static_cast<unsigned>(R::k_down), profile_index, d.frames,
                    static_cast<unsigned long long>(d.hash), static_cast<unsigned long long>(a.hash),
                    static_cast<unsigned long long>(b.hash));
    }

    void profile_rows(std::size_t name, const rt::profile& p) {
        row<rt::up2>(name, p);
        row<rt::down2>(name, p);
        row<rt::up3>(name, p);
        row<rt::down3>(name, p);
        row<rt::up4>(name, p);
        row<rt::down4>(name, p);
        row<rt::up6>(name, p);
        row<rt::down6>(name, p);
        row<rt::up8>(name, p);
        row<rt::down8>(name, p);
        row<rt::ratio3over2>(name, p);
        row<rt::ratio2over3>(name, p);
        row<rt::ratio4over3>(name, p);
        row<rt::ratio3over4>(name, p);
        row<rt::ratio8over3>(name, p);
        row<rt::ratio3over8>(name, p);
    }

    /// A chain from rest over k_chain_frames of the input in one call of process(), then its flush.
    template <typename S, typename C>
    result run_chain(const rt::profile& p) {
        C                    chain(p);
        const std::vector<S> in = input<S>(k_chain_frames);
        std::vector<S>       out(chain.outputs_for(k_chain_frames) * k_channels);
        const std::size_t    n = chain.process(in.data(), k_chain_frames, out.data());
        out.resize((n + chain.flush_output_frames()) * k_channels);
        const std::size_t f = chain.flush(out.data() + n * k_channels);
        return {fnv1a64(out.data(), (n + f) * k_channels), n + f};
    }

    template <template <typename, std::size_t> class C>
    void chain_row(const char* name, std::size_t profile_index, const rt::profile& p) {
        const result d = run_chain<double, C<double, k_channels>>(p);
        const result a = run_chain<std::int16_t, C<std::int16_t, k_channels>>(p);
        const result b = run_chain<std::int32_t, C<std::int32_t, k_channels>>(p);
        if (a.frames != d.frames || b.frames != d.frames) {
            std::fprintf(stderr, "the formats wrote different counts\n");
        }
        std::printf("            {\"%s\", %zu, %zu, 0x%016llxu, 0x%016llxu, 0x%016llxu},\n", name, profile_index,
                    d.frames, static_cast<unsigned long long>(d.hash), static_cast<unsigned long long>(a.hash),
                    static_cast<unsigned long long>(b.hash));
    }

    void chain_rows(std::size_t profile_index, const rt::profile& p) {
#define CATENAE_CHAIN_ROW(name) chain_row<rt::name>(#name, profile_index, p)
        CATENAE_CHAIN_ROW(up2_ratio3over2);
        CATENAE_CHAIN_ROW(up2_up2);
        CATENAE_CHAIN_ROW(up2_up3);
        CATENAE_CHAIN_ROW(up2_up4);
        CATENAE_CHAIN_ROW(up3_up4);
        CATENAE_CHAIN_ROW(up2_up6);
        CATENAE_CHAIN_ROW(up2_up4_up2);
        CATENAE_CHAIN_ROW(up2_up8);
        CATENAE_CHAIN_ROW(up2_up3_up4);
        CATENAE_CHAIN_ROW(up2_up4_up4);
        CATENAE_CHAIN_ROW(up3_up4_up4);
        CATENAE_CHAIN_ROW(up2_up6_up4);
        CATENAE_CHAIN_ROW(up2_ratio4over3);
        CATENAE_CHAIN_ROW(ratio3over4_down2);
        CATENAE_CHAIN_ROW(down2_down2);
        CATENAE_CHAIN_ROW(down3_down2);
        CATENAE_CHAIN_ROW(down4_down2);
        CATENAE_CHAIN_ROW(down4_down3);
        CATENAE_CHAIN_ROW(down6_down2);
        CATENAE_CHAIN_ROW(down2_down4_down2);
        CATENAE_CHAIN_ROW(down8_down2);
        CATENAE_CHAIN_ROW(down4_down3_down2);
        CATENAE_CHAIN_ROW(down4_down4_down2);
        CATENAE_CHAIN_ROW(down4_down4_down3);
        CATENAE_CHAIN_ROW(down4_down6_down2);
#undef CATENAE_CHAIN_ROW
    }

    /// tests/support/rational_chain_fingerprints.h.
    void print_chains() {
        std::printf("%s", R"(/// @file rational_chain_fingerprints.h
/// @brief SampleRateTap's named chains, fingerprinted (tests/test_rational_chain_reference.h,
/// CAT-RATIONAL-CHAIN-003).
// Copyright 2026 Timothy Place and the catenae contributors
//
// Generated by tools/reference/srt_rational_fingerprints.cpp chains, out of tree, against
// SampleRateTap at 4496888 with DspTap at 4b30a02 (GCC 13, glibc 2.39, x86-64, contraction off);
// never edited by hand. Each row is one of the 25 named chains at a profile, run from rest over
// 480 frames of the input the generator and the battery share in one call of process(), then
// flushed: the frames it wrote and FNV-1a-64 of them in double, Q15 and Q31, one sample word per
// step. Its flush is the zero-padded stream's prefix (DspTap's chain.h).
#ifndef CATENAE_TESTS_SUPPORT_RATIONAL_CHAIN_FINGERPRINTS_H
#define CATENAE_TESTS_SUPPORT_RATIONAL_CHAIN_FINGERPRINTS_H

#include <cstddef>
#include <cstdint>

namespace catenae_test {
    namespace rational_chain_fingerprints {

        /// One chain's pins.
        struct row {
            const char*   name;    ///< the chain's name
            std::size_t   profile; ///< 0 super_economy, 1 economy, 2 balanced, 3 transparent
            std::size_t   frames;  ///< the frames process() and flush() wrote
            std::uint64_t f64;     ///< FNV-1a-64 of its double output
            std::uint64_t q15;     ///< of its Q15 output
            std::uint64_t q31;     ///< of its Q31 output
        };

        /// The 25 chains at each profile in turn.
        constexpr row rows[100] = {
)");
        chain_rows(0, rt::profile::super_economy());
        chain_rows(1, rt::profile::economy());
        chain_rows(2, rt::profile::balanced());
        chain_rows(3, rt::profile::transparent());
        std::printf("%s", R"(        };

    } // namespace rational_chain_fingerprints
} // namespace catenae_test

#endif // CATENAE_TESTS_SUPPORT_RATIONAL_CHAIN_FINGERPRINTS_H
)");
    }

} // namespace

int main(int argc, char** argv) {
    if (argc == 2 && std::strcmp(argv[1], "chains") == 0) {
        print_chains();
        return 0;
    }
    if (argc != 2 || std::strcmp(argv[1], "stages") != 0) {
        std::fprintf(stderr, "usage: fingerprints stages | chains\n");
        return 1;
    }
    std::printf("%s", R"(/// @file rational_fingerprints.h
/// @brief SampleRateTap's rational stages, fingerprinted (tests/test_rational_reference.h,
/// CAT-RESAMPLE-005).
// Copyright 2026 Timothy Place and the catenae contributors
//
// Generated by tools/reference/srt_rational_fingerprints.cpp, out of tree, against SampleRateTap
// at 4496888 with DspTap at 4b30a02 (GCC 13, glibc 2.39, x86-64, contraction off); never edited
// by hand. Each row is one of rational's sixteen stages at a profile's design divisor 1, run from
// rest over the input the generator and the battery share: the frames it wrote and FNV-1a-64 of
// its output in double, Q15 and Q31, one sample word per step.
#ifndef CATENAE_TESTS_SUPPORT_RATIONAL_FINGERPRINTS_H
#define CATENAE_TESTS_SUPPORT_RATIONAL_FINGERPRINTS_H

#include <cstddef>
#include <cstdint>

namespace catenae_test {
    namespace rational_fingerprints {

        /// One stage's pins.
        struct row {
            std::uint32_t up;      ///< L
            std::uint32_t down;    ///< M
            std::size_t   profile; ///< 0 super_economy, 1 economy, 2 balanced, 3 transparent
            std::size_t   frames;  ///< the frames it wrote
            std::uint64_t f64;     ///< FNV-1a-64 of its double output
            std::uint64_t q15;     ///< of its Q15 output
            std::uint64_t q31;     ///< of its Q31 output
        };

        /// The sixteen stages at each profile in turn.
        constexpr row rows[64] = {
)");
    profile_rows(0, rt::profile::super_economy());
    profile_rows(1, rt::profile::economy());
    profile_rows(2, rt::profile::balanced());
    profile_rows(3, rt::profile::transparent());
    std::printf("%s", R"(        };

    } // namespace rational_fingerprints
} // namespace catenae_test

#endif // CATENAE_TESTS_SUPPORT_RATIONAL_FINGERPRINTS_H
)");
    return 0;
}
