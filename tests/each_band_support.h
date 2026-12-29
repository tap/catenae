/// @file each_band_support.h
/// @brief What the batteries of `each_band` and the multiband share: nested `parallel`s of any depth,
/// stages for a band in every format, a chain run in calls and to the end of its flush, crossovers
/// whose frequencies are spread evenly in octaves, one stage in every band, and a chain's response.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_TESTS_EACH_BAND_SUPPORT_H
#define CATENAE_TESTS_EACH_BAND_SUPPORT_H

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <type_traits>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/chain.h"
#include "catenae/crossover.h"
#include "catenae/delay.h"
#include "catenae/each_band.h"
#include "catenae/gain.h"
#include "catenae/mix.h"
#include "catenae/multiband.h"
#include "catenae/parallel.h"
#include "catenae/stage.h"
#include "catenae_test/harness.h"
#include "crossover_support.h"

namespace each_band_support {

    /// A planar stage that runs in place, which the library has none of: every channel times one level.
    template <std::size_t Ch>
    class planar_scale : public catenae::one_to_one_immediate {
      public:
        using input_port                    = catenae::port<float, Ch, catenae::layout::planar>;
        using output_port                   = input_port;
        static constexpr bool is_in_place   = true;
        static constexpr bool rests_at_zero = true;

        struct state {};

        using workspace = catenae::no_workspace;

        explicit constexpr planar_scale(float level) noexcept
        : m_level(level) {}

        std::size_t run(state&, workspace&, const std::array<catenae::span<const float>, Ch>& in,
                        const std::array<catenae::span<float>, Ch>& out) const noexcept {
            for (std::size_t c = 0; c < Ch; ++c) {
                for (std::size_t f = 0; f < in[c].size(); ++f) {
                    out[c][f] = in[c][f] * m_level;
                }
            }
            return in[0].size();
        }

      private:
        float m_level;
    };

    /// A delay of 4 frames that writes its latency as 8/2.
    template <std::size_t Ch>
    struct written_unreduced : catenae::delay<float, Ch, 4> {
        static constexpr catenae::ratio exact_latency{8, 2};
    };

} // namespace each_band_support


namespace catenae {

    template <std::size_t Ch>
    struct is_stage<each_band_support::planar_scale<Ch>> : std::true_type {};

    template <std::size_t Ch>
    struct is_stage<each_band_support::written_unreduced<Ch>> : std::true_type {};

} // namespace catenae


namespace each_band_support {

    // --- Nested parallels ------------------------------------------------------------------------

    /// What `each_band{a, b, c}` is held against: `parallel{a, parallel{b, c}}`, aligned by type.
    template <typename A>
    constexpr A nested(const A& a) noexcept {
        return a;
    }

    template <typename A, typename... Rest>
    constexpr auto nested(const A& a, const Rest&... rest) noexcept {
        const auto inner = nested(rest...);
        return catenae::parallel<A, std::remove_const_t<decltype(inner)>>(a, inner);
    }

    /// The same aligned by the caller, which no level delays.
    template <typename A>
    constexpr A nested_by_caller(const A& a) noexcept {
        return a;
    }

    template <typename A, typename... Rest>
    constexpr auto nested_by_caller(const A& a, const Rest&... rest) noexcept {
        const auto inner = nested_by_caller(rest...);
        return catenae::parallel<A, std::remove_const_t<decltype(inner)>, catenae::align::by_caller>(a, inner);
    }

    // --- Stages for a band -----------------------------------------------------------------------

    /// A gain of `g`, a number in floating point and Q4.27 in fixed point.
    template <typename S, std::size_t Ch>
    constexpr catenae::gain<S, Ch> level(double g) {
        using level_type = typename catenae::gain<S, Ch>::level_type;
        if constexpr (std::is_same<level_type, std::int32_t>::value) {
            return catenae::gain<S, Ch>(static_cast<level_type>(g * 134217728.0), 0);
        }
        else {
            return catenae::gain<S, Ch>(static_cast<level_type>(g), 0);
        }
    }

    /// A matrix with a different weight at every place, none of them 0, each below 1.
    template <typename S, std::size_t In, std::size_t Out>
    constexpr catenae::mix<S, In, Out> matrix() {
        using coefficient = typename catenae::mix<S, In, Out>::coefficient_type;
        std::array<coefficient, In * Out> m{};
        for (std::size_t i = 0; i < In * Out; ++i) {
            const double w = (i % 2 == 0 ? 1.0 : -1.0) * static_cast<double>(i + 1) / static_cast<double>(In * Out + 1);
            if constexpr (std::is_floating_point<coefficient>::value) {
                m[i] = static_cast<coefficient>(w);
            }
            else {
                m[i] = static_cast<coefficient>(w * (sizeof(coefficient) == 2 ? 16384.0 : 1073741824.0));
            }
        }
        return catenae::mix<S, In, Out>(m, 0);
    }

    // --- Signals and their channels --------------------------------------------------------------

    /// `frames` frames of `width` values, pseudo-random on [-1, 1), or over an integer's whole range.
    template <typename S>
    std::vector<S> noise(std::size_t frames, std::size_t width, std::uint32_t seed = 0x9E3779B9u) {
        catenae_test::signal source(seed);
        std::vector<S>       v(frames * width);
        for (S& s : v) {
            s = source.next<S>();
        }
        return v;
    }

    /// Whether two runs are the same bits.
    template <typename S>
    bool same_bits(const std::vector<S>& a, const std::vector<S>& b) {
        return catenae_test::bit_equal(a, b);
    }

    /// Channels [first, first + count) of interleaved frames of `width` values.
    template <typename S>
    std::vector<S> channels(const std::vector<S>& v, std::size_t width, std::size_t first, std::size_t count) {
        std::vector<S> part;
        part.reserve(v.size() / width * count);
        for (std::size_t f = 0; f < v.size() / width; ++f) {
            for (std::size_t c = 0; c < count; ++c) {
                part.push_back(v[f * width + first + c]);
            }
        }
        return part;
    }

    /// `v`, `frames` frames of `width` values later, after silence; as long as `v`.
    template <typename S>
    std::vector<S> later(const std::vector<S>& v, std::size_t width, std::size_t frames) {
        std::vector<S> moved(v.size(), S{});
        for (std::size_t i = frames * width; i < v.size(); ++i) {
            moved[i] = v[i - frames * width];
        }
        return moved;
    }

    // --- A chain run -----------------------------------------------------------------------------

    /// A chain over interleaved `in` from reset, in calls of `call` frames; `between(chain, frame)` is
    /// called before each. The backings, where it takes any, after it.
    template <typename C, typename S, typename Between, typename... Bs>
    std::vector<S> run_between(const C& configured, const std::vector<S>& in, std::size_t call, Between between,
                               const Bs&... backings) {
        constexpr std::size_t in_ch  = C::input_port::values_per_frame;
        constexpr std::size_t out_ch = C::output_port::values_per_frame;
        C                     c      = configured;
        auto                  m      = std::make_unique<catenae::memory_of<C>>();
        c.reset(m->state, backings...);
        std::vector<S>    out;
        const std::size_t frames = in.size() / in_ch;
        for (std::size_t at = 0; at < frames; at += call) {
            between(c, at);
            const std::size_t n = std::min(call, frames - at);
            std::vector<S>    part(C::max_outputs_for(n) * out_ch);
            const std::size_t made =
                c.process(*m, catenae::span<const S>(in.data() + at * in_ch, n * in_ch), catenae::span<S>(part));
            out.insert(out.end(), part.begin(), part.begin() + static_cast<std::ptrdiff_t>(made * out_ch));
        }
        return out;
    }

    template <typename C, typename S, typename... Bs>
    std::vector<S> run(const C& c, const std::vector<S>& in, std::size_t call, const Bs&... backings) {
        return run_between(c, in, call, [](C&, std::size_t) {}, backings...);
    }

    /// A chain over interleaved `in` from storage full of 0xA5, in calls of 0 to `most` frames that
    /// `seed` draws, and then flushed to its end.
    template <typename C, typename S>
    std::vector<S> run_to_the_end(const C& c, const std::vector<S>& in, std::uint32_t seed, std::size_t most) {
        constexpr std::size_t in_ch  = C::input_port::values_per_frame;
        constexpr std::size_t out_ch = C::output_port::values_per_frame;
        auto                  m      = std::make_unique<catenae::memory_of<C>>();
        std::memset(static_cast<void*>(m.get()), 0xA5, sizeof *m);
        c.reset(m->state);
        std::vector<S> out;
        std::size_t    at = 0;
        for (const std::size_t n : catenae_test::splits(in.size() / in_ch, most, seed)) {
            std::vector<S>    part(C::max_outputs_for(n) * out_ch);
            const std::size_t made =
                c.process(*m, catenae::span<const S>(in.data() + at * in_ch, n * in_ch), catenae::span<S>(part));
            out.insert(out.end(), part.begin(), part.begin() + static_cast<std::ptrdiff_t>(made * out_ch));
            at += n;
        }
        std::vector<S> part(97 * out_ch);
        for (;;) {
            const std::size_t made = c.flush(*m, catenae::span<S>(part));
            if (made == 0) {
                return out;
            }
            out.insert(out.end(), part.begin(), part.begin() + static_cast<std::ptrdiff_t>(made * out_ch));
        }
    }

    /// A stage or a chain as a chain of its own.
    template <typename T, typename S, typename... Bs>
    std::vector<S> run_stage(const T& stage, const std::vector<S>& in, std::size_t call, const Bs&... backings) {
        return run(catenae::chain<T>(stage), in, call, backings...);
    }

    // --- Crossovers and multibands ---------------------------------------------------------------

    /// Crossovers at `lowest` Hz and every `ratio` up from it, at 48 kHz.
    template <typename S, std::size_t Bands>
    catenae::crossover_spec<S, Bands> splits(double lowest, double ratio) {
        std::vector<double> hertz(Bands - 1);
        double              at = lowest;
        for (double& hz : hertz) {
            hz = at;
            at *= ratio;
        }
        return crossover_support::spec_of<S, Bands>(hertz);
    }

    /// A crossover of either form, 120 Hz and each octave above it unless the test says otherwise. The
    /// moving form's ramp is of 0 frames.
    template <typename Crossover>
    Crossover crossed(double lowest = 120.0, double ratio = 2.0) {
        using sample = typename Crossover::input_port::value_type;
        return crossover_support::stage_of<Crossover>(splits<sample, Crossover::bands>(lowest, ratio));
    }

    /// A multiband of one stage in every band: how a library's own maker over a count of bands is written.
    template <catenae::align Align, typename Crossover, typename Stage, std::size_t... I>
    constexpr auto alike(const Crossover& crossover, const Stage& stage, std::index_sequence<I...>) noexcept {
        return catenae::multiband_of<Align>(crossover, (static_cast<void>(I), stage)...);
    }

    template <catenae::align Align = catenae::align::by_type, typename Crossover, typename Stage>
    constexpr auto alike(const Crossover& crossover, const Stage& stage) noexcept {
        return alike<Align>(crossover, stage, std::make_index_sequence<Crossover::bands>{});
    }

    // --- Responses -------------------------------------------------------------------------------

    /// A chain's response to an impulse on channel 0, read on channel `heard`, `frames` frames of it.
    template <typename C>
    std::vector<double> impulse(const C& c, std::size_t frames, std::size_t heard = 0) {
        using value                 = typename C::input_port::value_type;
        constexpr std::size_t in_ch = C::input_port::values_per_frame;
        std::vector<value>    in(frames * in_ch, value{});
        if (!in.empty()) {
            in.front() = value{1};
        }
        std::vector<double> h;
        for (const value v : channels(run(c, in, 64), C::output_port::values_per_frame, heard, 1)) {
            h.push_back(static_cast<double>(v));
        }
        return h;
    }

    /// The transform of an impulse response at `hz`, at 48 kHz.
    inline std::complex<double> response(const std::vector<double>& h, double hz) {
        const double               turn = -2.0 * crossover_support::pi * hz / crossover_support::rate;
        const std::complex<double> step = std::polar(1.0, turn);
        std::complex<double>       z    = 1.0;
        std::complex<double>       sum  = 0.0;
        for (std::size_t n = 0; n < h.size(); ++n) {
            sum += h[n] * z;
            z = n % 1024 == 1023 ? std::polar(1.0, turn * static_cast<double>(n + 1)) : z * step;
        }
        return sum;
    }

} // namespace each_band_support

#endif // CATENAE_TESTS_EACH_BAND_SUPPORT_H
