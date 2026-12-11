/// @file test_rational_low_band.cpp
/// @brief The low-band round trip the chains by 4, 8 and 16 are named for: down, a change made
/// in a 4096-point STFT at the low rate, and back up, added to the input delayed by the chain's
/// exact latency (CAT-RATIONAL-CHAIN-005).
//
// Copyright 2026 Timothy Place
//
// Carried from SampleRateTap's rational/tests/test_low_band.cpp at 4496888 (NOTICE.md): its five
// tests. There the round trip is three objects and a transform the test drives by hand; here it
// is one chain,
//
//   down_by<D> | stft<4096, 1024, Hann> | band_change | istft | up_by<D>,
//
// whose change spectrum is minus the bins [lo, hi] of each segment and zero elsewhere, so that
//
//   out[n] = x[n - T] + chain(x)[n],  T the chain's exact latency,
//
// is the input with the band removed. T is D (tau_down + 3072) + tau_up frames at the full
// rate: tau_down the decimator's latency in low-rate frames, 3072 the transform pair's (N - Hop),
// tau_up the interpolator's, and the chain's type computes it. What this pins: a change of zero
// gives the input delayed by T bit for bit (the interpolator turns zeros into zeros); a removed
// tone reaches the round trip's floor at T and not at T - 1 or T + 1, which pins T against the
// signal path; the 4096-point transform after down by 16 resolves two tones 5 Hz apart that the
// same transform at 48 kHz cannot; and removing one tone leaves the others.
//
// The thresholds are SampleRateTap's, one a tier: a removal at least 60 dB deep at the 70 dB
// profiles and 100 dB at transparent, where the chain by 16 is the 120 dB tier's. The removed
// tone sits on a bin of the low-rate transform, so the change removes all of it and what is left
// is the round trip's ripple.
//
// Everything streams in buffers: the input from a sum of two-term recursions and the delayed
// input from a second, identical one (the same sequence, so bit for bit the first, delayed),
// every level measured by one bin of a DFT (Goertzel's recursion) over a span that holds a whole
// number of every tone's cycles. Under an emulator the battery is float at economy, one or two
// factors a test: the arithmetic is every target's, and a round trip is some 160,000 frames.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/chain.h"
#include "catenae/profile.h"
#include "catenae/rational_chain.h"
#include "catenae/stage.h"
#include "catenae/stft.h"
#include "catenae/window.h"
#include "test_rational_quality.h"

namespace rational_low_band {

    constexpr std::size_t segment = 4096; ///< the low-rate transform's
    constexpr std::size_t hop     = 1024; ///< four segments over each frame
    constexpr std::size_t bins    = segment / 2 + 1;

    /// The change at the low rate: each segment's spectrum becomes minus its bins [lo, hi] and
    /// zero elsewhere (nothing when lo > hi: a change of zero).
    ///
    /// | Contract   |                                                                         |
    /// |------------|-------------------------------------------------------------------------|
    /// | Ports      | `spectrum<S, 1, 2049>` in and out                                       |
    /// | Ratio      | 1:1, in place, frame by frame, no latency and no tail                   |
    /// | Configured | by the first and the last bin it keeps                                  |
    /// | State      | none (`rests_at_zero`)                                                  |
    /// | Formats    | float, double                                                           |
    template <typename S>
    class band_change : public catenae::one_to_one_immediate {
      public:
        using input_port  = catenae::spectrum<S, 1, bins>;
        using output_port = catenae::spectrum<S, 1, bins>;
        using bin         = catenae::complex<S>;

        static constexpr bool is_in_place   = true;
        static constexpr bool rests_at_zero = true;

        struct state {};

        using workspace = catenae::no_workspace;

        constexpr band_change(std::size_t lo, std::size_t hi) noexcept
        : m_lo(lo)
        , m_hi(hi) {}

        std::size_t run(state&, workspace&, catenae::span<const bin> in, catenae::span<bin> out) const noexcept {
            const std::size_t frames = in.size() / bins;
            for (std::size_t frame = 0; frame < frames; ++frame) {
                for (std::size_t k = 0; k < bins; ++k) {
                    const bin x           = in[frame * bins + k]; // read first: out may be in
                    out[frame * bins + k] = k >= m_lo && k <= m_hi ? bin{-x.re, -x.im} : bin{S{0}, S{0}};
                }
            }
            return frames;
        }

      private:
        std::size_t m_lo;
        std::size_t m_hi;
    };

} // namespace rational_low_band


namespace catenae {

    template <typename S>
    struct is_stage<rational_low_band::band_change<S>> : std::true_type {};

} // namespace catenae


namespace {

    namespace q = catenae_test::rational_quality;
    using rational_low_band::band_change;
    using rational_low_band::hop;
    using rational_low_band::segment;

    constexpr double      rate  = 48000.0;
    constexpr std::size_t block = 256; ///< the input frames a call

    /// The tone grid: a whole number of cycles in 65536 full-rate frames, so a span of 65536
    /// measures each tone without leakage. Tone k of the grid is a bin of the low-rate transform
    /// by 16, and by 8 and by 4 when k is a multiple of 2 and of 4.
    constexpr double      grid      = rate / 65536.0;
    constexpr std::size_t grid_span = 65536;

    /// The tone removed: 205.078125 Hz, tone 280 of the grid, a bin of the low-rate transform at
    /// every factor (70, 140 and 280).
    constexpr std::size_t removed = 280;

    struct tone {
        double hz;
        double amplitude;
    };

    /// A sum of sines, each by the two-term recursion s[n + 1] = 2 cos(w) s[n] - s[n - 1] in
    /// double: the same sequence every time one is made, so a second generator is the first
    /// delayed, bit for bit.
    class generator {
      public:
        explicit generator(const std::vector<tone>& tones) {
            for (const tone& t : tones) {
                const double w = 2.0 * q::pi * t.hz / rate;
                m_osc.push_back({t.amplitude, 2.0 * std::cos(w), 0.0, -std::sin(w)}); // s[0] = 0, s[-1] = -sin w
            }
        }

        double next() noexcept {
            double v = 0.0;
            for (oscillator& o : m_osc) {
                v += o.amplitude * o.now;
                const double after = o.twice_cos * o.now - o.before;
                o.before           = o.now;
                o.now              = after;
            }
            return v;
        }

      private:
        struct oscillator {
            double amplitude;
            double twice_cos;
            double now;
            double before;
        };

        std::vector<oscillator> m_osc;
    };

    /// One bin of a rectangular DFT by Goertzel's recursion: the amplitude of the tone at hz in
    /// the frames pushed, exact when they hold a whole number of its cycles.
    class goertzel {
      public:
        explicit goertzel(double hz) noexcept
        : m_twice_cos(2.0 * std::cos(2.0 * q::pi * hz / rate)) {}

        void push(double x) noexcept {
            const double s = x + m_twice_cos * m_s1 - m_s2;
            m_s2           = m_s1;
            m_s1           = s;
            ++m_n;
        }

        double amplitude() const noexcept {
            const double power = m_s1 * m_s1 + m_s2 * m_s2 - m_twice_cos * m_s1 * m_s2;
            return 2.0 * std::sqrt(std::max(power, 0.0)) / static_cast<double>(m_n);
        }

      private:
        double      m_twice_cos;
        double      m_s1 = 0.0;
        double      m_s2 = 0.0;
        std::size_t m_n  = 0;
    };

    /// What a round trip measured: T, whether the output was the delayed input bit for bit at
    /// every frame, and each tone's level in the delayed input and in the output with the delay
    /// T - 1, T and T + 1.
    struct round_trip_result {
        std::size_t                        t           = 0;
        bool                               bit_for_bit = true;
        std::vector<double>                in_level;
        std::array<std::vector<double>, 3> out_level; ///< the delays T - 1, T, T + 1

        double removal_db(std::size_t delay, std::size_t i) const {
            return 20.0 * std::log10(out_level[delay][i] / in_level[i] + 1e-300);
        }
    };

    /// One output frame into each tone's meters: the delayed input, then the output against the
    /// input at T - 1, T and T + 1.
    template <typename V>
    void push_meters(std::vector<std::array<goertzel, 4>>& meters, const std::array<V, 3>& x_back, V out) {
        for (std::array<goertzel, 4>& meter : meters) {
            meter[0].push(static_cast<double>(x_back[1]));
            for (std::size_t d = 0; d < 3; ++d) {
                meter[d + 1].push(static_cast<double>(x_back[d] + out));
            }
        }
    }

    /// The round trip through the chains Down and Up, the change removing the low-rate bins
    /// [lo, hi], each tone measured over `span` full-rate frames once every stage and every
    /// segment of the change is in its steady state (nothing measured for a change of zero,
    /// which checks every frame).
    template <typename Down, typename Up>
    round_trip_result round_trip(const std::vector<tone>& tones, std::size_t lo, std::size_t hi, std::size_t span,
                                 bool measure = true) {
        using v      = typename Down::input_port::value_type;
        const auto c = Down{} | catenae::stft<v, segment, hop, 1>{catenae::window::hann} | band_change<v>{lo, hi}
                       | catenae::istft<v, segment, hop, 1>{catenae::window::hann} | Up{};
        using chain_t = std::remove_const_t<decltype(c)>;
        static_assert(chain_t::rate_ratio == (catenae::ratio{1, 1}), "down by D and up by D");
        static_assert(chain_t::has_exact_latency && chain_t::exact_latency.down == 1, "T is whole for every pair");
        constexpr std::size_t factor = Down::rate_ratio.down;
        round_trip_result     got;
        got.t               = chain_t::exact_latency.up;
        const std::size_t t = got.t;
        // Steady from the fourth segment of the change on (its overlap-add complete), and both
        // chains' and the delay's settling: T holds the transform's 3 hops already.
        const std::size_t start = 2 * t + 64 * factor;
        const std::size_t end   = start + span;

        const auto m = std::make_unique<catenae::memory_of<chain_t>>();
        c.reset(m->state);
        generator        input(tones);
        generator        delayed(tones); // x[n - T + 1] at output n
        std::array<v, 3> x_back{};       // x[n - T + 1], x[n - T], x[n - T - 1]
        std::vector<v>   in(block);
        std::vector<v>   out(chain_t::max_outputs_for(block));
        // A measured tone's meters: the delayed input, then the output at T - 1, T and T + 1.
        std::vector<std::array<goertzel, 4>> meters;
        for (std::size_t i = 0; i < (measure ? tones.size() : 0); ++i) {
            const double hz = tones[i].hz;
            meters.push_back({goertzel(hz), goertzel(hz), goertzel(hz), goertzel(hz)});
        }
        std::size_t n = 0; // the output frame
        while (n < end) {
            for (v& s : in) {
                s = static_cast<v>(input.next());
            }
            const std::size_t made =
                c.process(*m, catenae::span<const v>(in.data(), in.size()), catenae::span<v>(out.data(), out.size()));
            for (std::size_t j = 0; j < made && n < end; ++j, ++n) {
                x_back[2]       = x_back[1];
                x_back[1]       = x_back[0];
                x_back[0]       = n + 1 >= t ? static_cast<v>(delayed.next()) : v{0};
                const v y       = x_back[1] + out[j];
                got.bit_for_bit = got.bit_for_bit && std::memcmp(&y, &x_back[1], sizeof(v)) == 0;
                if (n >= start) {
                    push_meters(meters, x_back, out[j]);
                }
            }
        }
        for (const std::array<goertzel, 4>& meter : meters) {
            got.in_level.push_back(meter[0].amplitude());
            for (std::size_t d = 0; d < 3; ++d) {
                got.out_level[d].push_back(meter[d + 1].amplitude());
            }
        }
        return got;
    }

    /// The pair by D at a profile: down_by<D> and up_by<D>, and by 16 at transparent the 120 dB
    /// tier's pair, the chain of its tier.
    template <typename S, std::size_t D, typename Profile>
    struct pair_by;

    template <typename S, typename Profile>
    struct pair_by<S, 4, Profile> {
        using down = catenae::down_by4<S, 1, Profile>;
        using up   = catenae::up_by4<S, 1, Profile>;
    };

    template <typename S, typename Profile>
    struct pair_by<S, 8, Profile> {
        using down = catenae::down_by8<S, 1, Profile>;
        using up   = catenae::up_by8<S, 1, Profile>;
    };

    template <typename S, typename Profile>
    struct pair_by<S, 16, Profile> {
        using down = catenae::down_by16<S, 1, Profile>;
        using up   = catenae::up_by16<S, 1, Profile>;
    };

    template <typename S>
    struct pair_by<S, 16, catenae::transparent> {
        using down = catenae::down_by16_transparent<S, 1>;
        using up   = catenae::up_by16_transparent<S, 1>;
    };

    template <typename S, std::size_t D, typename Profile>
    round_trip_result round_trip_by(const std::vector<tone>& tones, std::size_t lo, std::size_t hi, std::size_t span,
                                    bool measure = true) {
        return round_trip<typename pair_by<S, D, Profile>::down, typename pair_by<S, D, Profile>::up>(tones, lo, hi,
                                                                                                      span, measure);
    }

    /// Under an emulator a test runs economy alone.
    template <typename Profile>
    constexpr bool runs_here = !q::emulated || std::is_same<Profile, catenae::economy>::value;

    /// "by 16 at economy in float", for a failure's message.
    template <typename S, std::size_t D, typename Profile>
    std::string where() {
        return "by " + std::to_string(D) + " at " + q::profile_names[q::profile_index<Profile>()] + " in "
               + (sizeof(S) == 8 ? "double" : "float");
    }

    /// The bin of tone k of the grid in the low-rate transform after down by D.
    constexpr std::size_t low_bin(std::size_t grid_k, std::size_t factor) noexcept {
        return grid_k * factor / 16;
    }

    /// The removal's floor a profile: the 70 dB tier's, and the 120 dB tier's.
    template <typename Profile>
    constexpr double removal_floor_db = Profile::attenuation_db >= 100 ? -100.0 : -60.0;

    /// The demonstration's three tones: 200 and 205 Hz at -12 dBFS, and 5 kHz at -20 dBFS,
    /// above every low band. A span of 9600 frames holds a whole number of cycles of each.
    std::vector<tone> demo() {
        return {{205.0, 0.25}, {200.0, 0.25}, {5000.0, 0.1}};
    }

    constexpr std::size_t demo_span = 9600 * (q::emulated ? 1 : 7);

    // ---- A change of zero --------------------------------------------------------------------

    template <typename S, std::size_t D>
    void identity_is_bit_for_bit() {
        q::for_each_profile([]([[maybe_unused]] auto p) {
            using profile = typename decltype(p)::type;
            if constexpr (runs_here<profile>) {
                const round_trip_result got = round_trip_by<S, D, profile>(demo(), 1, 0, demo_span, false);
                EXPECT_TRUE(got.bit_for_bit) << where<S, D, profile>() << ", T = " << got.t;
            }
        });
    }

    // @relation(CAT-RATIONAL-CHAIN-005, scope=function)
    TEST(rational_low_band, AChangeOfZeroIsTheInputDelayedBitForBit) {
        identity_is_bit_for_bit<float, 4>();
        identity_is_bit_for_bit<float, 16>();
#if !defined(CATENAE_TEST_EMULATED)
        identity_is_bit_for_bit<float, 8>();
        identity_is_bit_for_bit<double, 4>();
        identity_is_bit_for_bit<double, 8>();
        identity_is_bit_for_bit<double, 16>();
#endif
    }

    // ---- T -----------------------------------------------------------------------------------

    /// The latency of Down then Up alone, and of the round trip's chain: whole frames at the
    /// full rate, the second the first and D times the transform pair's N - Hop.
    template <typename Down, typename Up>
    constexpr bool delays_are(std::uint32_t pair, std::uint32_t whole) noexcept {
        using v      = typename Down::input_port::value_type;
        using pair_t = decltype(Down{} | Up{});
        using whole_t =
            decltype(Down{} | catenae::stft<v, segment, hop, 1>{catenae::window::hann} | band_change<v>{1, 0}
                     | catenae::istft<v, segment, hop, 1>{catenae::window::hann} | Up{});
        return pair_t::exact_latency == (catenae::ratio{pair, 1})
               && whole_t::exact_latency == (catenae::ratio{whole, 1});
    }

    // SampleRateTap's numbers for D tau_down + tau_up: the pairs' latencies at economy (47 / 4 and
    // 47 by 4, 91 / 8 and 91 by 8, 189 / 16 and 189 by 16) and by 16 at transparent (455 / 16 and
    // 455). The transform pair adds its N - Hop = 3072 low-rate frames, D times at the full rate.
    //
    // @relation(CAT-RATIONAL-CHAIN-005, CAT-RATIONAL-CHAIN-002, scope=function)
    TEST(rational_low_band, TheRoundTripsDelayIsTheExactSumOfItsStages) {
        using catenae::economy;
        static_assert(
            delays_are<catenae::down_by4<float, 1, economy>, catenae::up_by4<float, 1, economy>>(94, 94 + 4 * 3072),
            "by 4 at economy");
        static_assert(
            delays_are<catenae::down_by8<float, 1, economy>, catenae::up_by8<float, 1, economy>>(182, 182 + 8 * 3072),
            "by 8 at economy");
        static_assert(delays_are<catenae::down_by16<float, 1, economy>, catenae::up_by16<float, 1, economy>>(
                          378, 378 + 16 * 3072),
                      "by 16 at economy");
        static_assert(delays_are<catenae::down_by16_transparent<float, 1>, catenae::up_by16_transparent<float, 1>>(
                          910, 910 + 16 * 3072),
                      "by 16 at transparent");
        // And as the round trip reads it.
        EXPECT_EQ((round_trip_by<float, 4, economy>(demo(), 1, 0, 256, false).t), 94u + 4u * 3072u);
    }

    // ---- A removed tone ----------------------------------------------------------------------

    /// What the removal tests print, a factor and a format: the shallowest removal at T over the
    /// profiles of each tier.
    struct removal_record {
        double worst_70  = -400.0;
        double worst_120 = -400.0;
    };

    template <typename S, std::size_t D>
    void removal_needs_the_exact_delay() {
        const std::vector<tone> tones = {{static_cast<double>(removed) * grid, 0.25}};
        const std::size_t       bin   = low_bin(removed, D);
        removal_record          record;
        q::for_each_profile([&]([[maybe_unused]] auto p) {
            using profile = typename decltype(p)::type;
            if constexpr (runs_here<profile>) {
                const round_trip_result got  = round_trip_by<S, D, profile>(tones, bin - 4, bin + 4, grid_span);
                const std::string       what = where<S, D, profile>();
                EXPECT_LE(got.removal_db(1, 0), removal_floor_db<profile>) << what << ", T = " << got.t;
                // One frame early or late, the two paths no longer cancel: what is left is
                // 2 sin(pi f / fs) of the tone, -31.42 dB at 205 Hz.
                EXPECT_GT(got.removal_db(0, 0), -40.0) << what << ", T - 1";
                EXPECT_GT(got.removal_db(2, 0), -40.0) << what << ", T + 1";
                EXPECT_NEAR(got.removal_db(0, 0), -31.42, 0.01) << what;
                EXPECT_NEAR(got.removal_db(2, 0), -31.42, 0.01) << what;
                double& worst = profile::attenuation_db >= 100 ? record.worst_120 : record.worst_70;
                worst         = std::max(worst, got.removal_db(1, 0));
            }
        });
        std::printf("[ measured ] a tone removed by %u in %s: at T %.1f dB at the 70 dB profiles, %.1f dB at "
                    "transparent (-400: not run here)\n",
                    q::printable(D), sizeof(S) == 8 ? "double" : "float", record.worst_70, record.worst_120);
    }

    // @relation(CAT-RATIONAL-CHAIN-005, scope=function)
    TEST(rational_low_band, ARemovalNeedsTheExactDelay) {
        removal_needs_the_exact_delay<float, 16>();
#if !defined(CATENAE_TEST_EMULATED)
        removal_needs_the_exact_delay<float, 4>();
        removal_needs_the_exact_delay<float, 8>();
        removal_needs_the_exact_delay<double, 4>();
        removal_needs_the_exact_delay<double, 8>();
        removal_needs_the_exact_delay<double, 16>();
#endif
    }

    // ---- Resolution --------------------------------------------------------------------------

    /// The magnitudes of one segment's bins from `first` to `last`, in dB below the largest.
    template <typename S>
    std::vector<double> bins_db(const catenae::complex<S>* frame, std::size_t first, std::size_t last) {
        std::vector<double> mag;
        for (std::size_t k = first; k <= last; ++k) {
            mag.push_back(std::hypot(static_cast<double>(frame[k].re), static_cast<double>(frame[k].im)));
        }
        const double peak = *std::max_element(mag.begin(), mag.end());
        for (double& value : mag) {
            value = 20.0 * std::log10(value / peak + 1e-300);
        }
        return mag;
    }

    /// The dip between the two highest local maxima of `db`, below the lower of them, or 0 when
    /// it has one maximum.
    double dip_db(const std::vector<double>& db) {
        std::vector<std::size_t> peaks;
        for (std::size_t k = 1; k + 1 < db.size(); ++k) {
            if (db[k] > db[k - 1] && db[k] >= db[k + 1]) {
                peaks.push_back(k);
            }
        }
        if (peaks.size() < 2) {
            return 0.0;
        }
        std::sort(peaks.begin(), peaks.end(), [&](std::size_t a, std::size_t b) { return db[a] > db[b]; });
        const std::size_t a      = std::min(peaks[0], peaks[1]);
        const std::size_t b      = std::max(peaks[0], peaks[1]);
        const double      valley = *std::min_element(db.begin() + static_cast<std::ptrdiff_t>(a),
                                                     db.begin() + static_cast<std::ptrdiff_t>(b) + 1);
        return std::min(db[a], db[b]) - valley;
    }

    /// The demonstration's tones through `Front` then a 4096-point Hann transform: the spectrum
    /// of the segment `at`, its bins from `first` to `last`.
    template <typename Front>
    std::vector<double> segment_db(const Front& front, std::size_t at, std::size_t first, std::size_t last) {
        using v       = typename Front::input_port::value_type;
        const auto c  = front | catenae::stft<v, segment, hop, 1>{catenae::window::hann};
        using chain_t = std::remove_const_t<decltype(c)>;
        using bin     = catenae::complex<v>;
        const auto m  = std::make_unique<catenae::memory_of<chain_t>>();
        c.reset(m->state);
        generator        input(demo());
        std::vector<v>   in(block);
        std::vector<bin> out(chain_t::max_outputs_for(block) * rational_low_band::bins);
        std::size_t      seen = 0;
        for (;;) {
            for (v& s : in) {
                s = static_cast<v>(input.next());
            }
            const std::size_t made =
                c.process(*m, catenae::span<const v>(in.data(), in.size()), catenae::span<bin>(out.data(), out.size()));
            if (seen + made > at) {
                return bins_db<v>(out.data() + (at - seen) * rational_low_band::bins, first, last);
            }
            seen += made;
        }
    }

    template <typename S>
    void resolves_after_down16() {
        q::for_each_profile([]([[maybe_unused]] auto p) {
            using profile = typename decltype(p)::type;
            if constexpr (runs_here<profile>) {
                // Segment 9 holds the low-rate frames 6144 to 10239, 2 s in; 200 Hz is bin 273.07 and
                // 205 Hz bin 279.89 of 0.732 Hz.
                const double dip = dip_db(segment_db(typename pair_by<S, 16, profile>::down{}, 9, 266, 287));
                EXPECT_GE(dip, 40.0) << where<S, 16, profile>();
                std::printf("[ measured ] 200 and 205 Hz after down by 16 at %s in %s: a dip of %.1f dB between them\n",
                            q::profile_names[q::profile_index<profile>()], sizeof(S) == 8 ? "double" : "float", dip);
            }
        });
        // The same 4096 points at 48 kHz, 2 s in: 11.7 Hz bins, the two tones 0.43 bins apart, one
        // peak. A stage that passes its input is the front: a chain of one transform.
        const auto full = catenae::chain(catenae::stft<S, segment, hop, 1>{catenae::window::hann});
        using full_t    = std::remove_const_t<decltype(full)>;
        using bin       = catenae::complex<S>;
        const auto m    = std::make_unique<catenae::memory_of<full_t>>();
        full.reset(m->state);
        generator        input(demo());
        std::vector<S>   in(hop);
        std::vector<bin> out(full_t::max_outputs_for(hop) * rational_low_band::bins);
        std::size_t      made = 0;
        for (std::size_t frame = 0; frame <= 97; ++frame) { // segment 97 starts at frame 96256
            for (S& s : in) {
                s = static_cast<S>(input.next());
            }
            made = full.process(*m, catenae::span<const S>(in.data(), in.size()),
                                catenae::span<bin>(out.data(), out.size()));
        }
        ASSERT_EQ(made, 1u);
        const double one = dip_db(bins_db<S>(out.data(), 12, 24));
        EXPECT_LE(one, 0.0) << "one peak at 48 kHz: no dip between two";
    }

    // @relation(CAT-RATIONAL-CHAIN-005, scope=function)
    TEST(rational_low_band, ItResolvesTonesFiveHertzApartAfterDown16) {
        resolves_after_down16<float>();
#if !defined(CATENAE_TEST_EMULATED)
        resolves_after_down16<double>();
#endif
    }

    // ---- The others --------------------------------------------------------------------------

    /// Removing the tone on tone 280 of the grid with two others present: one in the low band
    /// seven bins of the low-rate transform below it (5.13 Hz by 16, 10.25 by 8, 20.5 by 4) and
    /// one near 5 kHz, above every low band.
    template <typename S, std::size_t D>
    void the_others_are_left() {
        const std::vector<tone> tones = {{static_cast<double>(removed) * grid, 0.25},
                                         {static_cast<double>(removed - 7 * 16 / D) * grid, 0.25},
                                         {6827.0 * grid, 0.1}};
        const std::size_t       bin   = low_bin(removed, D);
        q::for_each_profile([&]([[maybe_unused]] auto p) {
            using profile = typename decltype(p)::type;
            if constexpr (runs_here<profile>) {
                const round_trip_result got  = round_trip_by<S, D, profile>(tones, bin - 4, bin + 4, grid_span);
                const std::string       what = where<S, D, profile>();
                EXPECT_LE(got.removal_db(1, 0), removal_floor_db<profile>) << what;
                EXPECT_NEAR(got.removal_db(1, 1), 0.0, 0.01) << what << ", the tone 7 bins below";
                EXPECT_NEAR(got.removal_db(1, 2), 0.0, 0.01) << what << ", the tone near 5 kHz";
            }
        });
    }

    // @relation(CAT-RATIONAL-CHAIN-005, scope=function)
    TEST(rational_low_band, RemovingOneToneLeavesTheOthers) {
        the_others_are_left<float, 8>();
#if !defined(CATENAE_TEST_EMULATED)
        the_others_are_left<float, 4>();
        the_others_are_left<float, 16>();
        the_others_are_left<double, 4>();
        the_others_are_left<double, 8>();
        the_others_are_left<double, 16>();
        // The demonstration's tones by 16, 205 Hz between bins: the 70 dB tier's floor, and 200 Hz
        // and 5 kHz unchanged.
        const auto demonstration = [](const round_trip_result& got, const char* profile) {
            EXPECT_LE(got.removal_db(1, 0), -60.0) << profile;
            EXPECT_NEAR(got.removal_db(1, 1), 0.0, 0.01) << profile;
            EXPECT_NEAR(got.removal_db(1, 2), 0.0, 0.01) << profile;
            std::printf("[ measured ] the demonstration by 16 at %s in double: 205 Hz, between bins, removed to "
                        "%.1f dB\n",
                        profile, got.removal_db(1, 0));
        };
        demonstration(round_trip_by<double, 16, catenae::super_economy>(demo(), 276, 284, demo_span), "super_economy");
        demonstration(round_trip_by<double, 16, catenae::economy>(demo(), 276, 284, demo_span), "economy");
        demonstration(round_trip_by<double, 16, catenae::balanced>(demo(), 276, 284, demo_span), "balanced");
#endif
    }

} // namespace
