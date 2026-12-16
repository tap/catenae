/// @file detect_support.h
/// @brief What the dynamics stages' detector batteries share: a programme and speech in any
/// format, a stage run over them in calls of any sizes, with a key or without, the reductions its
/// detector holds, and two filters that change no level.
//
// Copyright 2026 Timothy Place
//
// For tests/test_detect.cpp and tests/test_keyed_dynamics.cpp.

#ifndef CATENAE_TESTS_DETECT_SUPPORT_H
#define CATENAE_TESTS_DETECT_SUPPORT_H

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <random>
#include <type_traits>
#include <vector>

#include "catenae/compressor.h"
#include "catenae/expander.h"
#include "catenae/one_to_one.h"
#include "catenae_test/harness.h"

namespace detect_test {

    using catenae::compressor_spec;
    using catenae::expander_spec;

    inline constexpr double k_pi   = 3.14159265358979323846;
    inline constexpr double k_rate = 48000.0;

    template <typename S>
    using raw = catenae::storage_t<S>;

    /// A filter that changes nothing, in place.
    template <typename S, std::size_t Ch>
    struct pass : catenae::one_to_one_immediate {
        using input_port                    = catenae::port<S, Ch>;
        using output_port                   = catenae::port<S, Ch>;
        static constexpr bool is_in_place   = true;
        static constexpr bool rests_at_zero = true;
        struct state {};
        using workspace = catenae::no_workspace;

        std::size_t run(state&, workspace&, catenae::span<const raw<S>> in, catenae::span<raw<S>> out) const noexcept {
            std::copy(in.begin(), in.end(), out.begin());
            return in.size() / Ch;
        }
    };

    /// A filter that exchanges a frame's first and last channels, not in place: it changes no
    /// frame's largest magnitude.
    template <typename S, std::size_t Ch>
    struct exchange : catenae::one_to_one_immediate {
        using input_port                    = catenae::port<S, Ch>;
        using output_port                   = catenae::port<S, Ch>;
        static constexpr bool is_in_place   = false;
        static constexpr bool rests_at_zero = true;
        struct state {};
        using workspace = catenae::no_workspace;

        std::size_t run(state&, workspace&, catenae::span<const raw<S>> in, catenae::span<raw<S>> out) const noexcept {
            const std::size_t frames = in.size() / Ch;
            for (std::size_t f = 0; f < frames; ++f) {
                for (std::size_t c = 0; c < Ch; ++c) {
                    out[f * Ch + c] = in[f * Ch + (Ch - 1 - c)];
                }
            }
            return frames;
        }
    };

    /// What a filter runs over: the sample where it floats, Q4.27 in fixed point.
    template <typename S>
    using detected_t = std::conditional_t<catenae::format_traits<S>::is_fixed_point, catenae::q4_27, S>;

    /// v (full scale 1) in S, rounded and saturated.
    template <typename S>
    raw<S> in_format(double v) {
        if constexpr (catenae::format_traits<S>::is_fixed_point) {
            const double scale = std::ldexp(1.0, catenae::format_traits<S>::fraction_bits);
            const double lo    = static_cast<double>(std::numeric_limits<raw<S>>::min());
            const double hi    = static_cast<double>(std::numeric_limits<raw<S>>::max());
            return static_cast<raw<S>>(std::min(hi, std::max(lo, std::round(v * scale))));
        }
        else {
            return static_cast<raw<S>>(v);
        }
    }

    /// x in full scales.
    template <typename S>
    double in_full_scales(raw<S> x) {
        if constexpr (catenae::format_traits<S>::is_fixed_point) {
            return std::ldexp(static_cast<double>(x), -catenae::format_traits<S>::fraction_bits);
        }
        else {
            return static_cast<double>(x);
        }
    }

    /// A stereo programme: bursts of noise at falling and rising levels, the channels unlike, with
    /// the format's most negative word and its largest among them.
    template <typename S>
    std::vector<raw<S>> programme(std::size_t frames, std::uint32_t seed) {
        std::mt19937                           gen(seed);
        std::uniform_real_distribution<double> u(-1.0, 1.0);
        const double                           levels[] = {-6.0, -40.0, -18.0, -70.0, -3.0, -30.0, -110.0, -12.0};
        std::vector<raw<S>>                    x(frames * 2);
        for (std::size_t f = 0; f < frames; ++f) {
            const double a = std::pow(10.0, levels[(f / 700) % 8] / 20.0);
            x[2 * f]       = in_format<S>(a * u(gen));
            x[2 * f + 1]   = in_format<S>(0.5 * a * u(gen));
        }
        x[2 * 333]     = std::numeric_limits<raw<S>>::lowest();
        x[2 * 334 + 1] = std::numeric_limits<raw<S>>::max();
        return x;
    }

    /// `stage` from reset over `x`, `Ch` channels, in calls of the sizes `seed` draws, in place or not.
    template <typename Stage, typename V>
    std::vector<V> run_over(const Stage& stage, const std::vector<V>& x, std::size_t ch, std::uint32_t seed,
                            bool in_place = false) {
        using traits = catenae::stage_traits<Stage>;
        auto st      = std::make_unique<typename traits::state>();
        auto ws      = std::make_unique<typename traits::workspace>();
        traits::reset(stage, *st);
        std::vector<V> y  = in_place ? x : std::vector<V>(x.size(), V{});
        std::size_t    at = 0;
        for (const std::size_t n : catenae_test::splits(x.size() / ch, 211, seed)) {
            const V* from = (in_place ? y.data() : x.data()) + at * ch;
            static_cast<void>(stage.run(*st, *ws, catenae::span<const V>(from, n * ch),
                                        catenae::span<V>(y.data() + at * ch, n * ch)));
            at += n;
        }
        return y;
    }

    /// The reductions a stage's detector holds after each frame, from reset, a frame a call.
    template <typename Stage, typename V>
    std::vector<double> reductions(const Stage& stage, const std::vector<V>& x, std::size_t ch) {
        using traits = catenae::stage_traits<Stage>;
        auto st      = std::make_unique<typename traits::state>();
        auto ws      = std::make_unique<typename traits::workspace>();
        traits::reset(stage, *st);
        std::vector<V>      y(ch);
        std::vector<double> r;
        for (std::size_t f = 0; f < x.size() / ch; ++f) {
            static_cast<void>(
                stage.run(*st, *ws, catenae::span<const V>(x.data() + f * ch, ch), catenae::span<V>(y.data(), ch)));
            r.push_back(static_cast<double>(st->reduced));
        }
        return r;
    }

    inline compressor_spec deesser_spec() {
        return compressor_spec{-30.0, 4.0, 6.0, 48.0, 2400.0, 0.0};
    }

    inline expander_spec gate_spec() {
        return expander_spec{-45.0, 3.0, 6.0, 40.0, 24.0, 480u, 2400.0};
    }


    /// `stage` from reset over `x`, `ch` channels, and its key `k`, `kch` channels a frame (or
    /// silence by its held run where `k` is empty), in calls of the sizes `seed` draws, in place or
    /// not.
    template <typename Stage, typename V>
    std::vector<V> run_keyed(const Stage& stage, const std::vector<V>& x, std::size_t ch, const std::vector<V>& k,
                             std::size_t kch, std::uint32_t seed, bool in_place = false) {
        using traits = catenae::stage_traits<Stage>;
        auto st      = std::make_unique<typename traits::state>();
        auto ws      = std::make_unique<typename traits::workspace>();
        traits::reset(stage, *st);
        std::vector<V> y  = in_place ? x : std::vector<V>(x.size(), V{});
        std::size_t    at = 0;
        for (const std::size_t n : catenae_test::splits(x.size() / ch, 211, seed)) {
            const V* from = (in_place ? y.data() : x.data()) + at * ch;
            if (k.empty()) {
                static_cast<void>(stage.run_held(*st, *ws, catenae::span<const V>(from, n * ch),
                                                 catenae::span<V>(y.data() + at * ch, n * ch)));
            }
            else {
                static_cast<void>(stage.run(*st, *ws, catenae::span<const V>(from, n * ch),
                                            catenae::span<V>(y.data() + at * ch, n * ch),
                                            catenae::span<const V>(k.data() + at * kch, n * kch)));
            }
            at += n;
        }
        return y;
    }

} // namespace detect_test


/// The two filters are stages in any format and of any width.
template <typename S, std::size_t Ch>
struct catenae::is_stage<detect_test::pass<S, Ch>> : std::true_type {};
template <typename S, std::size_t Ch>
struct catenae::is_stage<detect_test::exchange<S, Ch>> : std::true_type {};

#endif // CATENAE_TESTS_DETECT_SUPPORT_H
