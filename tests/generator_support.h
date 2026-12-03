/// @file generator_support.h
/// @brief What the generators' batteries share: a toy generator in any format, a run of a
/// generator in chunks, and a level meter over a run.
// Copyright 2026 Timothy Place and the catenae contributors
#ifndef CATENAE_TESTS_GENERATOR_SUPPORT_H
#define CATENAE_TESTS_GENERATOR_SUPPORT_H

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <type_traits>
#include <vector>

#include "catenae/generator_traits.h"
#include "catenae/port.h"
#include "catenae/sample_format.h"
#include "catenae/span.h"

namespace generator_test {

    /// A toy generator: frame n's sample on channel c is start + n x step + c, as the port's
    /// value type (wrapping in a fixed format's storage). It rests by its own reset.
    template <typename S, std::size_t Ch>
    class ramp {
      public:
        using output_port = catenae::port<S, Ch>;
        using value_type  = typename output_port::value_type;

        struct state {
            value_type next;
        };

        constexpr ramp(value_type start, value_type step) noexcept
            : m_start(start)
            , m_step(step) {}

        void reset(state& st) const noexcept { st.next = m_start; }
        void generate(state& st, catenae::span<value_type> out) const noexcept {
            for (std::size_t frame = 0; frame < out.size() / Ch; ++frame) {
                for (std::size_t c = 0; c < Ch; ++c) {
                    out[frame * Ch + c] = static_cast<value_type>(st.next + static_cast<value_type>(c));
                }
                st.next = static_cast<value_type>(st.next + m_step);
            }
        }

      private:
        value_type m_start;
        value_type m_step;
    };

    /// `frames` frames of `generator` from reset, its state's storage garbage before the reset,
    /// in calls of the sizes `sizes` repeats (one call when `sizes` is empty).
    template <typename G>
    std::vector<typename G::output_port::value_type> run(const G& generator, std::size_t frames,
                                                         const std::vector<std::size_t>& sizes = {}) {
        using contract                     = catenae::generator_traits<G>;
        using value_type                   = typename G::output_port::value_type;
        constexpr std::size_t    per_frame = G::output_port::values_per_frame;
        typename contract::state st;
        std::memset(&st, 0x5A, sizeof(st)); // reset must not read it
        if constexpr (contract::rests_at_zero) {
            std::memset(&st, 0, sizeof(st));
        }
        else {
            generator.reset(st);
        }
        std::vector<value_type> out(frames * per_frame);
        std::size_t             done = 0;
        std::size_t             call = 0;
        while (done < frames) {
            const std::size_t n = sizes.empty() ? frames : std::min(sizes[call++ % sizes.size()], frames - done);
            generator.generate(st, catenae::span<value_type>(out.data() + done * per_frame, n * per_frame));
            done += n;
        }
        return out;
    }

    /// The level of one channel of a run, taken a block at a time so that a long run needs no
    /// long buffer.
    struct level {
        double mean;     ///< the mean sample
        double rms;      ///< the root of the mean square
        double peak;     ///< the largest magnitude
        double crest_db; ///< 20 log10(peak / rms)
    };

    template <typename G>
    level level_of(const G& generator, std::size_t frames, std::size_t channel = 0) {
        using value_type                = typename G::output_port::value_type;
        constexpr std::size_t per_frame = G::output_port::values_per_frame;
        constexpr std::size_t block     = 1024;
        typename G::state     st;
        generator.reset(st);
        std::vector<value_type> out(block * per_frame);
        double                  sum = 0.0;
        double                  sq  = 0.0;
        double                  pk  = 0.0;
        for (std::size_t done = 0; done < frames; done += block) {
            const std::size_t n = std::min(block, frames - done);
            generator.generate(st, catenae::span<value_type>(out.data(), n * per_frame));
            for (std::size_t f = 0; f < n; ++f) {
                const auto v = static_cast<double>(out[f * per_frame + channel]);
                sum += v;
                sq += v * v;
                pk = std::max(pk, std::fabs(v));
            }
        }
        const double rms = std::sqrt(sq / static_cast<double>(frames));
        return {sum / static_cast<double>(frames), rms, pk, 20.0 * std::log10(pk / rms)};
    }

} // namespace generator_test

namespace catenae {
    template <typename S, std::size_t Ch>
    struct is_generator<generator_test::ramp<S, Ch>> : std::true_type {};
} // namespace catenae

#endif // CATENAE_TESTS_GENERATOR_SUPPORT_H
