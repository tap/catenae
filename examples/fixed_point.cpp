/// @file fixed_point.cpp
/// @brief The codec path of examples/fixed_point.h in a callback, wrapping and saturating; what
/// q15 refuses; each format's arithmetic in the path's 20 Hz high-pass against a double model of
/// its own coefficients; and three corners taken from octaves to frequencies in integers alone
/// (guide: Fixed point).
//
// Copyright 2026 Timothy Place

#include "fixed_point.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>

#include "catenae/biquad.h"
#include "catenae/biquad_design.h"
#include "catenae/chain.h"
#include "catenae/compiler.h"
#include "catenae/expected.h"
#include "catenae/log_domain.h"
#include "catenae/sample_format.h"
#include "flush_to_zero.h"

namespace {

    using example::codec_path_q31;
    using example::codec_path_q31_t;

    // ANCHOR: callback
    // 64 frames of the codec's words a callback: 8 bytes a frame, in and out.
    CATENAE_CONSTINIT catenae::memory_of<codec_path_q31_t> s_path{};

    void codec_callback(const std::array<std::byte, 64 * 8>& in, std::array<std::byte, 64 * 8>& out) noexcept {
        codec_path_q31.process(s_path, in, out);
    }

    // ANCHOR_END: callback

    constexpr std::size_t   k_callbacks = 375; // half a second at 48 kHz
    constexpr std::uint64_t k_fnv_basis = 14695981039346656037ull;
    constexpr std::uint64_t k_fnv_prime = 1099511628211ull;

    /// A triangle of period `period` frames and peak `peak`, at frame `n`: integers only, so the
    /// programme is the same words on every target.
    std::int64_t triangle(std::size_t n, std::int64_t period, std::int64_t peak) noexcept {
        const std::int64_t q = 4 * peak * static_cast<std::int64_t>(n % static_cast<std::size_t>(period)) / period;
        return q < peak ? q : (q < 3 * peak ? 2 * peak - q : q - 4 * peak);
    }

    /// One 24-bit value as the codec's word: at the top of a little-endian 32-bit word.
    void put_word(std::byte* at, std::int64_t v24) noexcept {
        const std::uint32_t word = static_cast<std::uint32_t>(v24 * 256);
        for (unsigned b = 0; b < 4; ++b) {
            at[b] = static_cast<std::byte>((word >> (8u * b)) & 0xFFu);
        }
    }

    /// Xorshift noise at half of full scale, as q31's raw words.
    std::int32_t next_noise(std::uint32_t& s) noexcept {
        s ^= s << 13u;
        s ^= s >> 17u;
        s ^= s << 5u;
        return static_cast<std::int32_t>(s >> 1u) - 1073741824; // within [-2^30, 2^30): half scale
    }

    /// The rms of a format's output against a double model of the same rows, in dBFS, over
    /// half-scale noise, past the first quarter of `frames` (the filter's settling).
    template <typename S>
    double floor_dbfs(const catenae::biquad_design<S, 1>& design, std::size_t frames) noexcept {
        using raw                       = catenae::storage_t<S>;
        constexpr bool   fixed          = catenae::format_traits<S>::is_fixed_point;
        constexpr double coefficient_fs = fixed ? 1073741824.0 : 1.0; // Q2.30's 1
        const auto&      r              = design.table()[0];
        const auto       model          = catenae::biquad_design<double, 1>::from_table(
            {{{static_cast<double>(r[0]) / coefficient_fs, static_cast<double>(r[1]) / coefficient_fs,
                              static_cast<double>(r[2]) / coefficient_fs, static_cast<double>(r[3]) / coefficient_fs,
                              static_cast<double>(r[4]) / coefficient_fs}}},
            design.numbers());
        const auto                                 stage = catenae::chain(catenae::biquad<S, 1, 1>{design});
        const auto                                 exact = catenae::chain(catenae::biquad<double, 1, 1>{model});
        static catenae::memory_of<decltype(stage)> s_stage{};
        static catenae::memory_of<decltype(exact)> s_exact{};
        stage.reset(s_stage.state);
        exact.reset(s_exact.state);
        std::uint32_t          seed = 0x9E3779B9u;
        double                 e2   = 0.0;
        std::size_t            n    = 0;
        std::array<raw, 64>    x{};
        std::array<raw, 64>    y{};
        std::array<double, 64> xd{};
        std::array<double, 64> yd{};
        for (std::size_t at = 0; at < frames; at += 64) {
            for (std::size_t k = 0; k < 64; ++k) {
                const std::int32_t w = next_noise(seed);
                if constexpr (fixed) {
                    x[k]  = w;
                    xd[k] = static_cast<double>(w) / 2147483648.0;
                }
                else {
                    x[k]  = static_cast<raw>(static_cast<double>(w) / 2147483648.0);
                    xd[k] = static_cast<double>(x[k]);
                }
            }
            stage.process(s_stage, x, y);
            exact.process(s_exact, xd, yd);
            for (std::size_t k = 0; at >= frames / 4 && k < 64; ++k) {
                double out = 0.0;
                if constexpr (fixed) {
                    out = static_cast<double>(y[k]) / 2147483648.0;
                }
                else {
                    out = static_cast<double>(y[k]);
                }
                e2 += (out - yd[k]) * (out - yd[k]);
                ++n;
            }
        }
        return 10.0 * std::log10(e2 / static_cast<double>(n));
    }

    CATENAE_CONSTINIT std::array<std::byte, 64 * 8> s_in{};
    CATENAE_CONSTINIT std::array<std::byte, 64 * 8> s_out{};

    CATENAE_CONSTINIT catenae::memory_of<example::codec_path_q31_saturating_t> s_path_saturating{};

    /// The codec path through `callback` over a programme of integers: 1 kHz stepping between -40
    /// and -6 dBFS every 0.1 s over 5 Hz of rumble at -20 dBFS, the right channel half the left;
    /// its words hashed.
    template <typename Callback>
    std::uint64_t programme_hash(Callback callback) noexcept {
        std::uint64_t hash = k_fnv_basis;
        for (std::size_t call = 0; call < k_callbacks; ++call) {
            for (std::size_t k = 0; k < 64; ++k) {
                const std::size_t  f     = 64 * call + k;
                const std::int64_t level = (f / 4800u) % 2u == 0u ? 83886 : 4194304; // 0.01 and 0.5 of 2^23
                const std::int64_t v     = triangle(f, 48, level) + triangle(f, 9600, 838861);
                put_word(&s_in[8 * k], v);
                put_word(&s_in[8 * k + 4], v / 2);
            }
            callback(s_in, s_out);
            for (const std::byte b : s_out) {
                hash = (hash ^ std::to_integer<std::uint64_t>(b)) * k_fnv_prime;
            }
        }
        return hash;
    }

    // ANCHOR: corners
    /// Three corners at 48 kHz, each a frequency in hertz: as octaves below Nyquist, o = log2(2 f) -
    /// log2(48000) by the log domain's log2, and back to a fraction of Nyquist by the stage.
    constexpr std::array<std::uint32_t, 3> k_corners_hz = {{20u, 1000u, 10000u}};

    std::array<std::int32_t, 3> corners_q31() noexcept {
        std::array<std::int32_t, 3> octaves{};
        for (std::size_t i = 0; i < octaves.size(); ++i) {
            octaves[i] = catenae::log2_q7_24(2u * k_corners_hz[i]) - catenae::log2_q7_24(48000u);
        }
        std::array<std::int32_t, 3>                       frequency{};
        static catenae::memory_of<example::octaves_q31_t> s_octaves{};
        example::octaves_q31.reset(s_octaves.state);
        example::octaves_q31.process(s_octaves, octaves, frequency);
        return frequency;
    }
    // ANCHOR_END: corners

} // namespace


int main() {
    example::flush_subnormals_on_this_thread(); // the float floor runs a float biquad (AOU-008)

    // ANCHOR: refused
    // The same high-pass in q15: 20 Hz is below the lowest frequency its joints keep.
    const catenae::biquad_spec rumble_spec = catenae::biquad_spec{}
                                                 .with_response(catenae::biquad_response::highpass)
                                                 .with_frequency(20.0 / 48000.0)
                                                 .with_q(0.7071067811865476);
    const auto in_q15 = catenae::biquad_design<catenae::q15, 1>::from_spec(rumble_spec);
    // ANCHOR_END: refused
    const bool refused = !in_q15.has_value() && in_q15.error() == catenae::status::out_of_range;
    std::printf("the 20 Hz high-pass in q15: %s\n", refused ? "out_of_range" : "made");

    // Each format's arithmetic in the high-pass, against a double model of its own rows.
    const double float_floor = floor_dbfs(example::rumble, 24000);
    const double q31_floor   = floor_dbfs(example::rumble_q31, 24000);
    std::printf("its arithmetic against a double model of its rows: float %.1f dBFS rms, q31 %.1f\n", float_floor,
                q31_floor);

    // The codec path over the programme, its words hashed. Integers from end to end: the same
    // bits on every target, so one constant.
    codec_path_q31.reset(s_path.state);
    const std::uint64_t hash = programme_hash(codec_callback);
    const bool          same = hash == 0xae1c5c0d379258caull;
    std::printf("the codec path in q31, half a second: checksum %016llx%s\n", static_cast<unsigned long long>(hash),
                same ? ", every target's" : "");

    // The same path with saturating sections: where no joint leaves its word, the same bits.
    example::codec_path_q31_saturating.reset(s_path_saturating.state);
    const std::uint64_t saturating = programme_hash([](const auto& in, auto& out) noexcept {
        example::codec_path_q31_saturating.process(s_path_saturating, in, out);
    });
    std::printf("the same path, saturating: checksum %016llx%s\n", static_cast<unsigned long long>(saturating),
                saturating == hash ? ", the same" : "");

    // Three corners from octaves to frequencies, in integers: their words against 2 f / 48000 in
    // q31, and hashed.
    const std::array<std::int32_t, 3> corners = corners_q31();
    double                            worst   = 0.0;
    std::uint64_t                     words   = k_fnv_basis;
    for (std::size_t i = 0; i < corners.size(); ++i) {
        const double exact = 2.0 * static_cast<double>(k_corners_hz[i]) / 48000.0 * 2147483648.0;
        const double off   = static_cast<double>(corners[i]) - exact;
        worst              = std::fabs(off) > worst ? std::fabs(off) : worst;
        words              = (words ^ static_cast<std::uint32_t>(corners[i])) * k_fnv_prime;
        std::printf("%5u Hz from octaves: %d of q31, %+.1f of its last bit from 2 f / 48000\n",
                    static_cast<unsigned>(k_corners_hz[i]), static_cast<int>(corners[i]), off);
    }
    const bool corners_same = words == 0x393d01125cb16ec3ull;
    std::printf("the corners' words: checksum %016llx%s\n", static_cast<unsigned long long>(words),
                corners_same ? ", every target's" : "");

    const bool ok = refused && float_floor > -90.0 && float_floor < -75.0 && q31_floor < -196.0 && same
                    && saturating == hash && worst < 16.0 && corners_same;
    std::printf("CATENAE_EXAMPLE_DONE ok=%d\n", ok ? 1 : 0);
    return ok ? 0 : 1;
}
