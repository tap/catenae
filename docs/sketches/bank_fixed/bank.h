// Copyright 2026 Timothy Place

/// @file bank.h
/// @brief The filter bank and the band meter in q15, q31 and Q4.27 as a stage of the library would hold them:
/// catenae's filter_bank_kernel.h over the fixed kernel, and the mean square in integers.
///
/// Throwaway (docs/sketches/bank_fixed). Over `catenae/detail/svf_kernel.h`'s own `svf_advance`, `svf_sum`,
/// `svf_derived` and `svf_ramp_step`. A section's output is `m1 v1`, exact and rounded once: held at 64/256 of a
/// state's word between sections, and at the sample after the last, which is `svf` of the row {g, k, 0, m1, 0}.
/// Beside it stands `direct`, the same band as a difference equation over 32-bit joints, in Q4.27 alone.

#ifndef CATENAE_SKETCH_BANK_FIXED_BANK_H
#define CATENAE_SKETCH_BANK_FIXED_BANK_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>

#include "catenae/compiler.h"
#include "catenae/detail/svf_kernel.h"
#include "catenae/filter_bank_design.h"
#include "catenae/sample_format.h"
#include "catenae/shift.h"

namespace sketch {

    namespace d = catenae::detail;

    using word    = std::int32_t;
    using fixed_5 = catenae::band_section<word>;

    template <typename S, std::size_t Sections>
    using memory = std::array<d::svf_pair<d::svf_state_t<S>>, Sections>;

    /// One frame of one band of format S, from its input in a state's format to its sample.
    template <typename S, std::size_t Sections>
    CATENAE_ALWAYS_INLINE catenae::storage_t<S> band_frame(const std::array<fixed_5, Sections>& w,
                                                           memory<S, Sections>& ic, d::svf_state_t<S> x) noexcept {
        using value             = d::svf_state_t<S>;
        using sample            = catenae::storage_t<S>;
        constexpr int   k_below = d::k_svf_below<S>;
        constexpr value k_joint = d::k_svf_joint_limit<value>;
        sample          out     = 0;
        for (std::size_t s = 0; s < Sections; ++s) {
            const d::svf_nodes<value> v = d::svf_advance(w[s].g, d::svf_pair<word>{w[s].a1, w[s].a2}, ic[s], x);
            d::svf_sum_t<value>       sum{};
            sum.add(w[s].m1, v.v1);
            if (s + 1 < Sections) {
                x = static_cast<value>(sum.rounded(26, -k_joint, k_joint));
            }
            else {
                out = static_cast<sample>(
                    sum.rounded(26 + k_below, std::numeric_limits<sample>::min(), std::numeric_limits<sample>::max()));
            }
        }
        return out;
    }

    /// A sample of S as the kernel of K takes it: K's state holds S's full scale exactly.
    template <typename K, typename S>
    CATENAE_ALWAYS_INLINE constexpr d::svf_state_t<K> taken_up(catenae::storage_t<S> x) noexcept {
        constexpr int up =
            d::k_svf_below<K> + catenae::format_traits<K>::fraction_bits - catenae::format_traits<S>::fraction_bits;
        return catenae::shift_left(static_cast<d::svf_state_t<K>>(x), up);
    }

    /// Every frame of a bank at rest, a band and in it a channel at a time.
    template <typename S, std::size_t Ch, std::size_t Bands, std::size_t Sections>
    CATENAE_NOINLINE void bank_rest(const fixed_5* rows, std::array<std::array<memory<S, Sections>, Ch>, Bands>& ic,
                                    const catenae::storage_t<S>* in, catenae::storage_t<S>* out,
                                    std::size_t frames) noexcept {
        for (std::size_t b = 0; b < Bands; ++b) {
            std::array<fixed_5, Sections> w{};
            for (std::size_t s = 0; s < Sections; ++s) {
                w[s] = rows[b * Sections + s];
            }
            for (std::size_t c = 0; c < Ch; ++c) {
                memory<S, Sections> m = ic[b][c];
                for (std::size_t f = 0; f < frames; ++f) {
                    out[f * (Bands * Ch) + b * Ch + c] = band_frame<S, Sections>(w, m, taken_up<S, S>(in[f * Ch + c]));
                }
                ic[b][c] = m;
            }
        }
    }

    /// The moving form: `g`, `k` and `m1` by svf's ramp law in integers, `a1` the static form's quotient each frame.
    template <typename S, std::size_t Ch, std::size_t Bands, std::size_t Sections>
    struct moving {
        using sample = catenae::storage_t<S>;

        struct ramp_of {
            std::array<word, 3>         goal;
            std::array<std::int64_t, 3> step;
        };

        struct state {
            std::array<ramp_of, Bands * Sections>                  ramp;
            std::uint32_t                                          remaining;
            std::array<std::array<memory<S, Sections>, Ch>, Bands> ic;
        };

        std::array<fixed_5, Bands * Sections> rows;
        std::uint32_t                         length;

        static constexpr std::array<word, 3> moves(const fixed_5& w) noexcept {
            return {w.g, w.k, w.m1};
        }

        static CATENAE_ALWAYS_INLINE word at(const ramp_of& r, std::size_t j, std::uint32_t left) noexcept {
            return static_cast<word>(r.goal[j] - catenae::shift_right(r.step[j] * static_cast<std::int64_t>(left), 30));
        }

        void reset(state& st) const noexcept {
            st = {};
            for (std::size_t i = 0; i < rows.size(); ++i) {
                st.ramp[i].goal = moves(rows[i]);
            }
        }

        void run(state& st, const sample* in, sample* out, std::size_t frames) const noexcept {
            if (frames == 0) {
                return;
            }
            bool is_new = false;
            for (std::size_t i = 0; i < rows.size() && !is_new; ++i) {
                is_new = st.ramp[i].goal != moves(rows[i]);
            }
            if (is_new) {
                for (std::size_t i = 0; i < rows.size(); ++i) {
                    ramp_of&                  r    = st.ramp[i];
                    const std::array<word, 3> goal = moves(rows[i]);
                    for (std::size_t j = 0; j < 3; ++j) {
                        const word now = at(r, j, st.remaining);
                        r.goal[j]      = goal[j];
                        r.step[j]      = length == 0 ? 0 : d::svf_ramp_step(now, goal[j], length);
                    }
                }
                st.remaining = length;
            }
            std::size_t moved = 0;
            if (st.remaining > 1) {
                const std::size_t most = st.remaining - 1;
                moved                  = frames < most ? frames : most;
                ramping(st, in, out, moved);
                st.remaining -= static_cast<std::uint32_t>(moved);
            }
            if (moved < frames) {
                st.remaining = 0;
                bank_rest<S, Ch, Bands, Sections>(rows.data(), st.ic, in + moved * Ch, out + moved * Bands * Ch,
                                                  frames - moved);
            }
        }

        static void ramping(state& st, const sample* in, sample* out, std::size_t frames) noexcept {
            for (std::size_t b = 0; b < Bands; ++b) {
                std::array<ramp_of, Sections> r{};
                for (std::size_t s = 0; s < Sections; ++s) {
                    r[s] = st.ramp[b * Sections + s];
                }
                std::array<memory<S, Sections>, Ch> m    = st.ic[b];
                std::uint32_t                       left = st.remaining;
                for (std::size_t f = 0; f < frames; ++f) {
                    --left;
                    std::array<fixed_5, Sections> w{};
                    for (std::size_t s = 0; s < Sections; ++s) {
                        const word              g = at(r[s], 0, left);
                        const word              k = at(r[s], 1, left);
                        const d::svf_pair<word> a = d::svf_derived(g, k);
                        w[s]                      = {g, k, at(r[s], 2, left), a[0], a[1]};
                    }
                    for (std::size_t c = 0; c < Ch; ++c) {
                        out[f * (Bands * Ch) + b * Ch + c] =
                            band_frame<S, Sections>(w, m[c], taken_up<S, S>(in[f * Ch + c]));
                    }
                }
                st.ic[b] = m;
            }
        }
    };

    // --- The meter -----------------------------------------------------------------------------

    /// A mean square: `high` in units of 2^-54, a Q4.27 sample's last bit squared, and the 32 bits below it.
    struct level {
        std::int64_t  high;
        std::uint32_t low;
    };

    /// One frame: `level += (y^2 - high) a`, `a` in Q0.32, exactly, nothing rounded.
    CATENAE_ALWAYS_INLINE void weigh(level& m, std::int32_t y, std::uint32_t a) noexcept {
        const std::int64_t  gap = static_cast<std::int64_t>(y) * y - m.high; // both within [0, 2^62]
        const auto          low = static_cast<std::uint32_t>(static_cast<std::uint64_t>(gap));
        const std::uint64_t sum = static_cast<std::uint64_t>(low) * a + m.low;
        m.low                   = static_cast<std::uint32_t>(sum);
        m.high += catenae::shift_right(gap, 32) * static_cast<std::int64_t>(a) + static_cast<std::int64_t>(sum >> 32u);
    }

    /// The same with the step rounded to the unit, half up, and nothing carried: what `low` is for.
    CATENAE_ALWAYS_INLINE void weigh_rounded(std::int64_t& m, std::int32_t y, std::uint32_t a) noexcept {
        const std::int64_t gap = static_cast<std::int64_t>(y) * y - m;
        const auto         low = static_cast<std::uint32_t>(static_cast<std::uint64_t>(gap));
        m += catenae::shift_right(gap, 32) * static_cast<std::int64_t>(a)
             + static_cast<std::int64_t>((static_cast<std::uint64_t>(low) * a + 0x80000000u) >> 32u);
    }

    /// The analyzer: the bank's band in Q4.27's own kernel, whatever format S its input is in, and its mean square.
    /// `K` is q15 for one in q15's kernel, and `Carried` false for a level whose step is rounded.
    template <typename S, std::size_t Ch, std::size_t Bands, std::size_t Sections, std::size_t Hop = 480,
              typename K = catenae::q4_27, bool Carried = true>
    struct meter {
        using kernel = K;

        struct state {
            std::array<std::array<memory<kernel, Sections>, Ch>, Bands> ic;
            std::array<level, Bands * Ch>                               levels;
            std::array<std::int64_t, Bands * Ch>                        latest;
            std::uint32_t                                               frames;
        };

        std::array<fixed_5, Bands * Sections> rows;
        std::uint32_t                         a;

        void analyze(state& st, const catenae::storage_t<S>* in, std::size_t frames) const noexcept {
            std::size_t done = 0;
            while (done < frames) {
                const std::size_t n = frames - done < Hop - st.frames ? frames - done : Hop - st.frames;
                follow(st, in + done * Ch, n);
                done += n;
                st.frames += static_cast<std::uint32_t>(n);
                if (st.frames == Hop) {
                    for (std::size_t i = 0; i < Bands * Ch; ++i) {
                        st.latest[i] = st.levels[i].high;
                    }
                    st.frames = 0;
                }
            }
        }

        void follow(state& st, const catenae::storage_t<S>* in, std::size_t frames) const noexcept {
            for (std::size_t b = 0; b < Bands; ++b) {
                std::array<fixed_5, Sections> w{};
                for (std::size_t s = 0; s < Sections; ++s) {
                    w[s] = rows[b * Sections + s];
                }
                for (std::size_t c = 0; c < Ch; ++c) {
                    memory<kernel, Sections> m = st.ic[b][c];
                    level                    l = st.levels[b * Ch + c];
                    for (std::size_t f = 0; f < frames; ++f) {
                        constexpr int      up = 27 - catenae::format_traits<kernel>::fraction_bits;
                        const std::int32_t y  = catenae::shift_left(
                            std::int32_t{band_frame<kernel, Sections>(w, m, taken_up<kernel, S>(in[f * Ch + c]))}, up);
                        if constexpr (Carried) {
                            weigh(l, y, a);
                        }
                        else {
                            weigh_rounded(l.high, y, a);
                        }
                    }
                    st.ic[b][c]           = m;
                    st.levels[b * Ch + c] = l;
                }
            }
        }
    };

    // --- The other form ------------------------------------------------------------------------

    /// A section as a difference equation, `y = b (x - x2) + c1 y1 - c2 y2`, its three words in Q2.30. What rounding
    /// leaves below a joint's last bit is fed back by `z e1 - e2`, z the integer nearest `2 cos(w)` at the corner, so
    /// the rounding has a double zero near the band.
    struct direct {
        std::int32_t b, c1, c2, z;
    };

    /// A section's last two outputs and what their rounding down left, in 2^-30 of a last bit.
    struct direct_memory {
        std::int32_t y1, y2;
        std::int32_t e1, e2;
    };

    /// One frame of one band: 32-bit joints in and out, each held to its word, `x2` the band's input two frames ago.
    /// The sum of a section's products is within an int64 where 2 b + |c1| + |c2| is at most 4.
    template <std::size_t Sections>
    CATENAE_ALWAYS_INLINE std::int32_t direct_frame(const std::array<direct, Sections>&  w,
                                                    std::array<direct_memory, Sections>& m, std::int32_t x,
                                                    std::int32_t x2) noexcept {
        constexpr auto k_most = std::numeric_limits<std::int32_t>::max();
        for (std::size_t s = 0; s < Sections; ++s) {
            const direct&  r  = w[s];
            direct_memory& at = m[s];
            // Each product added, a word negated and not its product, so that a core with a 64-bit
            // multiply-accumulate runs one a term.
            std::int64_t sum = static_cast<std::int64_t>(r.b) * x;
            sum += static_cast<std::int64_t>(-r.b) * x2;
            sum += static_cast<std::int64_t>(r.c1) * at.y1;
            sum += static_cast<std::int64_t>(-r.c2) * at.y2;
            sum += static_cast<std::int64_t>(r.z) * at.e1;
            sum -= at.e2;
            // Rounded down to an int32, and held to it: told by the high word alone.
            const auto high = static_cast<std::int32_t>(catenae::shift_right(sum, 32));
            const auto low  = static_cast<std::uint32_t>(sum);
            auto       y    = static_cast<std::int32_t>(static_cast<std::uint32_t>(high) << 2u | low >> 30u);
            if (static_cast<std::uint32_t>(high) + 0x20000000u >= 0x40000000u) {
                y = high < 0 ? -k_most - 1 : k_most;
            }
            x     = y;
            x2    = at.y2;
            at.y2 = at.y1;
            at.y1 = y;
            at.e2 = at.e1;
            at.e1 = static_cast<std::int32_t>(low & 0x3fffffffu);
        }
        return x;
    }

    /// The bank and the meter of that form, in Q4.27, a channel's last two inputs kept once for every band.
    template <std::size_t Ch, std::size_t Bands, std::size_t Sections, std::size_t Hop = 480>
    struct direct_bank {
        struct state {
            std::array<std::array<std::array<direct_memory, Sections>, Ch>, Bands> bands;
            std::array<std::array<std::int32_t, 2>, Ch>                            last; ///< the newer first
            std::array<level, Bands * Ch>                                          levels;
            std::array<std::int64_t, Bands * Ch>                                   latest;
            std::uint32_t                                                          frames;
        };

        std::array<direct, Bands * Sections> rows;
        std::uint32_t                        a;

        /// Every band of every frame to `took(band, channel, frame, sample)`.
        template <typename F>
        CATENAE_ALWAYS_INLINE void run(state& st, const std::int32_t* in, std::size_t frames, F&& took) const noexcept {
            for (std::size_t b = 0; b < Bands; ++b) {
                std::array<direct, Sections> w{};
                for (std::size_t s = 0; s < Sections; ++s) {
                    w[s] = rows[b * Sections + s];
                }
                for (std::size_t c = 0; c < Ch; ++c) {
                    std::array<direct_memory, Sections> m  = st.bands[b][c];
                    std::int32_t                        x1 = st.last[c][0], x2 = st.last[c][1];
                    for (std::size_t f = 0; f < frames; ++f) {
                        const std::int32_t x = in[f * Ch + c];
                        took(b, c, f, direct_frame<Sections>(w, m, x, x2));
                        x2 = x1;
                        x1 = x;
                    }
                    st.bands[b][c] = m;
                }
            }
            for (std::size_t c = 0; c < Ch; ++c) {
                for (std::size_t f = frames < 2 ? 0 : frames - 2; f < frames; ++f) {
                    st.last[c][1] = st.last[c][0];
                    st.last[c][0] = in[f * Ch + c];
                }
            }
        }

        CATENAE_NOINLINE void split(state& st, const std::int32_t* in, std::int32_t* out,
                                    std::size_t frames) const noexcept {
            run(st, in, frames, [out](std::size_t b, std::size_t c, std::size_t f, std::int32_t y) {
                out[f * (Bands * Ch) + b * Ch + c] = y;
            });
        }

        void analyze(state& st, const std::int32_t* in, std::size_t frames) const noexcept {
            std::size_t done = 0;
            while (done < frames) {
                const std::size_t n = frames - done < Hop - st.frames ? frames - done : Hop - st.frames;
                run(st, in + done * Ch, n, [&st, this](std::size_t b, std::size_t c, std::size_t, std::int32_t y) {
                    weigh(st.levels[b * Ch + c], y, a);
                });
                done += n;
                st.frames += static_cast<std::uint32_t>(n);
                if (st.frames == Hop) {
                    for (std::size_t i = 0; i < Bands * Ch; ++i) {
                        st.latest[i] = st.levels[i].high;
                    }
                    st.frames = 0;
                }
            }
        }
    };

} // namespace sketch

#endif // CATENAE_SKETCH_BANK_FIXED_BANK_H
