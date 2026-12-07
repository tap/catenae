// Copyright 2026 Timothy Place
//
// Throwaway evidence for P1 (docs/design/svf.md section 15): the state-variable filter's q15
// column with its two states in an int32, where the library's are int64. It is section 10.3's
// kernel with the word 2^31 in place of 2^63: words Q5.26, a1 and a2 Q1.30, every rounding half
// up, the states saturating at 180/256 of the word and the joint at 64/256 of it, v2 clamped to
// the word. H is the bits above the format's full scale, so a state holds 16 - H bits below the
// sample's last. The limits are the same words for every H (180 * 2^23 and 2^29); H moves only
// where the sample sits. Not library code: nothing includes it but the sketch's own sources.

#ifndef CATENAE_SKETCH_SVF_Q15_32_KERNEL32_H
#define CATENAE_SKETCH_SVF_Q15_32_KERNEL32_H

#include <array>
#include <cstddef>
#include <cstdint>

#include "catenae/svf.h"

namespace sketch {

    using catenae::detail::shift_left;
    using catenae::detail::shift_right;
    using row_t  = catenae::detail::svf_row<std::int32_t>;
    using pair_t = catenae::detail::svf_pair<std::int32_t>;

    /// A state's limit and a joint's, in the int32 word: 180/256 and 64/256 of 2^31.
    constexpr std::int32_t k_state_limit = 180 * 8388608;
    constexpr std::int32_t k_joint_limit = 64 * 8388608;
    constexpr std::int64_t k_word_most   = 2147483647;

    /// v / 2^n rounded half up.
    inline std::int64_t rnd(std::int64_t v, int n) noexcept {
        return shift_right(v + shift_left(std::int64_t{1}, n - 1), n);
    }

    inline std::int32_t clamp(std::int64_t v, std::int64_t limit) noexcept {
        return static_cast<std::int32_t>(v > limit ? limit : (v < -limit ? -limit : v));
    }

    /// One frame of one section, for an input within the joint's limit and states within
    /// theirs: the states moved on, and m0 v0 + m1 v1 + m2 v2, exact in an int64 (each product
    /// is 32 x 32 bits; with the mixes the library accepts the sum is below 2^63).
    inline std::int64_t frame(const row_t& w, const pair_t& d, pair_t& ic, std::int32_t v0) noexcept {
        // |v3| <= 64/256 + 180/256 of the word, and v1 within 241.6/256 of it (10.3): each an int32.
        const auto v3 = static_cast<std::int32_t>(std::int64_t{v0} - ic[1]);
        const auto v1 = static_cast<std::int32_t>(
            rnd(static_cast<std::int64_t>(d[0]) * ic[0] + static_cast<std::int64_t>(d[1]) * v3, 30));
        const std::int32_t v2 = clamp(std::int64_t{ic[1]} + rnd(static_cast<std::int64_t>(w[0]) * v1, 26), k_word_most);
        ic[0]                 = clamp(2 * std::int64_t{v1} - ic[0], k_state_limit);
        ic[1]                 = clamp(2 * std::int64_t{v2} - ic[1], k_state_limit);
        return static_cast<std::int64_t>(w[2]) * v0 + static_cast<std::int64_t>(w[3]) * v1
               + static_cast<std::int64_t>(w[4]) * v2;
    }

    /// One frame of one channel through the sections: the sample shifted up by 16 - H bits, a
    /// joint saturated at its limit, the output rounded and saturated to q15.
    template <int H, std::size_t Sections>
    inline std::int16_t through(const std::array<row_t, Sections>& rows, const std::array<pair_t, Sections>& derived,
                                std::array<pair_t, Sections>& ic, std::int16_t x) noexcept {
        constexpr int up = 16 - H;
        std::int32_t  v  = shift_left(static_cast<std::int32_t>(x), up);
        std::int64_t  acc{};
        for (std::size_t s = 0; s < Sections; ++s) {
            acc = frame(rows[s], derived[s], ic[s], v);
            if (s + 1 < Sections) {
                v = clamp(rnd(acc, 26), k_joint_limit);
            }
        }
        const std::int64_t y = rnd(acc, 26 + up);
        return static_cast<std::int16_t>(y > 32767 ? 32767 : (y < -32768 ? -32768 : y));
    }

    /// The stage's shape, as svf.h runs a fixed format: a design of words, ramped to over
    /// `ramp` frames from the words the last frame applied, the row and a1 shared by the
    /// channels on a ramp frame, a channel at a time with its states in locals when steady.
    template <std::size_t Ch, std::size_t Sections, int H>
    class stage {
      public:
        using rows_t = std::array<row_t, Sections>;

        struct state {
            std::array<std::array<pair_t, Sections>, Ch>                    ic;
            rows_t                                                          goal;
            std::array<catenae::detail::svf_row<std::int64_t>, Sections>   step;
            std::array<pair_t, Sections>                                    derived;
            std::array<std::uint64_t, Sections>                             divisor;
            std::uint32_t                                                   remaining;
        };

        constexpr stage(const rows_t& rows, std::uint32_t ramp) noexcept
        : m_rows(rows), m_derived(derived_of_rows(rows)), m_ramp(ramp) {}

        void set_rows(const rows_t& rows) noexcept {
            m_rows    = rows;
            m_derived = derived_of_rows(rows);
        }

        void reset(state& st) const noexcept {
            st           = state{};
            st.goal      = m_rows;
            st.derived   = m_derived;
            st.remaining = 0;
        }

        void process(state& st, const std::int16_t* from, std::int16_t* to, std::size_t frames) const noexcept {
            if (st.goal != m_rows) {
                start(st);
            }
            std::size_t frame = 0;
            for (; frame < frames && st.remaining > 0; ++frame) {
                --st.remaining;
                rows_t rows{};
                for (std::size_t s = 0; s < Sections; ++s) {
                    rows[s]       = catenae::detail::svf_ramp_row(st.goal[s], st.step[s], st.remaining);
                    st.derived[s] = st.remaining == 0 ? m_derived[s] : ramp_derived(st, s, rows[s]);
                }
                for (std::size_t c = 0; c < Ch; ++c) {
                    to[frame * Ch + c] = through<H>(rows, st.derived, st.ic[c], from[frame * Ch + c]);
                }
            }
            if (frame < frames) {
                steady(st, from + frame * Ch, to + frame * Ch, frames - frame);
            }
        }

      private:
        static std::array<pair_t, Sections> derived_of_rows(const rows_t& rows) noexcept {
            std::array<pair_t, Sections> d{};
            for (std::size_t s = 0; s < Sections; ++s) {
                d[s] = catenae::detail::svf_derived(rows[s][0], rows[s][1]);
            }
            return d;
        }

        static pair_t ramp_derived(state& st, std::size_t s, const row_t& row) noexcept {
            const std::uint64_t d      = catenae::detail::svf_divisor(row[0], row[1]);
            const std::uint64_t before = st.divisor[s];
            const std::uint64_t moved  = d > before ? d - before : before - d;
            const auto          seed   = static_cast<std::uint32_t>(st.derived[s][0]);
            const std::uint32_t a1 = moved <= (before >> 8u) ? catenae::detail::svf_newton(catenae::detail::svf_newton(seed, d), d)
                                                             : catenae::detail::svf_reciprocal(d);
            st.divisor[s] = d;
            return {static_cast<std::int32_t>(a1), catenae::detail::svf_a2(row[0], a1)};
        }

        void start(state& st) const noexcept {
            rows_t now{};
            for (std::size_t s = 0; s < Sections; ++s) {
                now[s] = catenae::detail::svf_ramp_row(st.goal[s], st.step[s], st.remaining);
            }
            st.goal = m_rows;
            if (m_ramp == 0) {
                st.derived   = m_derived;
                st.remaining = 0;
                return;
            }
            for (std::size_t s = 0; s < Sections; ++s) {
                for (std::size_t j = 0; j < 5; ++j) {
                    st.step[s][j] = catenae::detail::svf_ramp_step(now[s][j], st.goal[s][j], m_ramp);
                }
                st.divisor[s] = catenae::detail::svf_divisor(now[s][0], now[s][1]);
            }
            st.remaining = m_ramp;
        }

        void steady(state& st, const std::int16_t* from, std::int16_t* to, std::size_t frames) const noexcept {
            const rows_t                       rows    = st.goal;
            const std::array<pair_t, Sections> derived = st.derived;
            for (std::size_t c = 0; c < Ch; ++c) {
                std::array<pair_t, Sections> ic = st.ic[c];
                for (std::size_t f = 0; f < frames; ++f) {
                    to[f * Ch + c] = through<H>(rows, derived, ic, from[f * Ch + c]);
                }
                st.ic[c] = ic;
            }
        }

        rows_t                       m_rows;
        std::array<pair_t, Sections> m_derived;
        std::uint32_t                m_ramp;
    };

} // namespace sketch

#endif // CATENAE_SKETCH_SVF_Q15_32_KERNEL32_H
