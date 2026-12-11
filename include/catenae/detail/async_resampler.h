/// @file async_resampler.h
/// @brief The asynchronous converter's fractional resampler: a read position that creeps over a polyphase bank.
///
/// Each output frame advances a read position 1 + eps input frames. Its fraction is an unsigned
/// Q0.64 phase and eps a signed Q0.64 step, set once a call: a step that wraps past 1 takes two
/// input frames (a forward slip), one that wraps below 0 takes none (a backward slip), so a slip is
/// exact, never a rounding. The phase's top log2 L bits pick row p of the bank, and the bits below
/// blend rows p and p + 1, once a frame, into a row in the state that every channel's dot reads: in
/// float by 24 bits, (frac >> 40) 2^-24, as a + f (b - a); in double by 53; in q15 by a Q15
/// fraction, as a + floor(f (b - a) / 2^15); in q31 and Q4.27 by a Q20 one, likewise. The dot is
/// the row against the newest `Taps` frames, oldest first, per channel: four partial sums over
/// t mod 4, then (s0 + s1) + (s2 + s3), in a floating format, and `sample_traits`' mac chain with
/// its one rounding in a fixed one. The history is one frame-major line of `Taps` + `Staged` frames;
/// when it is full, the newest `Taps` - 1 move to its front, and input arrives `Staged` frames a
/// pop, staged.
///
/// It is SampleRateTap's `fractional_resampler`, `blend_row_phase` and blend stratum at 4496888
/// (`polyphase_filter.h`, `sample_traits.h`), `NOTICE.md`; the float dot's four sums and the double
/// blend are new. It assumes that after a pop that returns nothing, which ends the call early, the
/// caller resets and primes it again before the next call.
///
/// | Contract |                                                                                                 |
/// |----------|-------------------------------------------------------------------------------------------------|
/// | Ratio    | each output frame advances the read position 1 + eps input frames                               |
/// | Phase    | an unsigned Q0.64 fraction; eps a signed Q0.64 step, set once a call; a slip is exact           |
/// | Row      | the phase's top log2 L bits pick row p; the bits below blend rows p and p + 1 once a frame      |
/// | Blend    | float: 24 bits; double: 53 bits; q15: Q15; q31 and Q4.27: Q20                                   |
/// | Dot      | per channel, oldest first: four partial sums in a floating format, the mac chain in a fixed one |
/// | History  | one frame-major line of `Taps` + `Staged` frames; input staged `Staged` frames a pop            |
/// | Ripple   | a constant comes out within the rows' sums' ripple, measured per bank and format                |
/// | State    | plain storage, all zero at rest: unprimed, at phase 0, nothing staged                           |
/// | Dry      | a pop that returns nothing ends the call early, the phase not advanced for that frame           |
/// | Formats  | float, double, q15, q31, Q4.27                                                                  |
/// | Limits   | a non-finite input reaches the outputs whose window holds it, on its own channel                |
///
/// Its requirements, @reqref{CAT-ASYNC-RESAMPLER-001} to @reqref{CAT-ASYNC-RESAMPLER-009}, are in
/// `requirements/async_resampler.sdoc`, its limit @reqref{CAT-ASYNC-RESAMPLER-007}.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_DETAIL_ASYNC_RESAMPLER_H
#define CATENAE_DETAIL_ASYNC_RESAMPLER_H

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <type_traits>

#include "catenae/detail/shift.h"
#include "catenae/namespace.h"
#include "catenae/sample_traits.h"

CATENAE_BEGIN_NAMESPACE


namespace detail {

    /// The blend between adjacent rows, for each storage type.
    template <typename T>
    struct async_blend;

    template <>
    struct async_blend<float> {
        using factor = float; ///< the fraction, 24 bits

        static factor from_q64(std::uint64_t frac) noexcept {
            return static_cast<float>(static_cast<std::uint32_t>(frac >> 40u)) * 0x1p-24f;
        }

        static float blend(float a, float b, factor f) noexcept {
            return a + f * (b - a);
        }
    };

    template <>
    struct async_blend<double> {
        using factor = double; ///< the fraction, 53 bits

        static factor from_q64(std::uint64_t frac) noexcept {
            return static_cast<double>(frac >> 11u) * 0x1p-53;
        }

        static double blend(double a, double b, factor f) noexcept {
            return a + f * (b - a);
        }
    };

    template <>
    struct async_blend<std::int16_t> {
        using factor = std::int32_t; ///< the fraction in Q15

        static factor from_q64(std::uint64_t frac) noexcept {
            return static_cast<factor>(frac >> 49u);
        }

        static std::int16_t blend(std::int16_t a, std::int16_t b, factor f) noexcept {
            const std::int64_t diff = static_cast<std::int64_t>(b) - a;
            return static_cast<std::int16_t>(a + shift_right<std::int64_t>(f * diff, 15));
        }
    };

    template <>
    struct async_blend<std::int32_t> {
        using factor = std::int32_t; ///< the fraction in Q20

        static factor from_q64(std::uint64_t frac) noexcept {
            return static_cast<factor>(frac >> 44u);
        }

        static std::int32_t blend(std::int32_t a, std::int32_t b, factor f) noexcept {
            const std::int64_t diff = static_cast<std::int64_t>(b) - a;
            return static_cast<std::int32_t>(a + shift_right<std::int64_t>(f * diff, 20));
        }
    };

    /// What the resampler remembers: plain storage, all zero at rest.
    template <typename T, std::size_t Ch, std::size_t Taps, std::size_t Staged>
    struct async_resampler_state {
        T                                history[(Taps + Staged) * Ch]; ///< frame-major, oldest first
        T                                staged[Staged * Ch];           ///< popped, not yet in the history
        typename sample_traits<T>::coeff row[Taps];                     ///< this frame's blended row
        std::uint64_t                    phase;                         ///< the position, Q0.64
        std::uint32_t                    end;                           ///< frames in the history
        std::uint32_t                    staged_frames;                 ///< frames in `staged`
        std::uint32_t                    staged_read;                   ///< of which read
        std::uint32_t                    primed;                        ///< 1 once primed
    };

    /// The resampler's kernels over `Phases` x `Taps` rows, for `Ch` channels of T
    /// (a storage type), popping `Staged` frames at a time.
    template <typename T, std::size_t Ch, std::size_t Phases, std::size_t Taps, std::size_t Staged>
    struct async_resampler {
        static_assert(Ch >= 1 && Staged >= 1, "catenae: a resampler has a channel and a chunk");
        using coeff                            = typename sample_traits<T>::coeff;
        using state                            = async_resampler_state<T, Ch, Taps, Staged>;
        static constexpr unsigned k_phase_bits = [] {
            unsigned b = 0;
            for (std::size_t x = Phases; x > 1; x >>= 1u) {
                ++b;
            }
            return b;
        }();

        /// Unprimed at phase 0, nothing staged: what all zero is.
        static void reset(state& st) noexcept {
            st.phase         = 0;
            st.end           = 0;
            st.staged_frames = 0;
            st.staged_read   = 0;
            st.primed        = 0;
        }

        /// Frames popped and not yet in the history: part of the backlog a servo reads.
        static std::size_t buffered_frames(const state& st) noexcept {
            return std::size_t{st.staged_frames} - st.staged_read;
        }

        /// The window's first `Taps` frames from `pop`; false, and not primed, if it ran dry.
        template <typename Pop>
        static bool prime(state& st, Pop&& pop) noexcept {
            for (std::size_t i = 0; i < Taps; ++i) {
                if (!append_one(st, pop)) {
                    return false;
                }
            }
            st.primed = 1;
            return true;
        }

        /// Up to `frames` frames into `out` (interleaved) over `table`, the position moving
        /// 1 + `eps` (signed Q0.64) input frames a frame. The frames made; fewer means `pop`
        /// ran dry. Precondition: primed.
        template <typename Pop>
        static std::size_t process(state& st, const coeff* table, T* out, std::size_t frames, std::int64_t eps,
                                   Pop&& pop) noexcept {
            const auto step = static_cast<std::uint64_t>(eps);
            for (std::size_t n = 0; n < frames; ++n) {
                const std::uint64_t m       = st.phase + step; // modulo 2^64
                std::size_t         advance = 1;
                if (eps >= 0) {
                    if (m < st.phase) {
                        advance = 2; // past 1: a forward slip
                    }
                }
                else if (m > st.phase) {
                    advance = 0; // below 0: a backward slip
                }
                for (std::size_t a = 0; a < advance; ++a) {
                    if (!append_one(st, pop)) {
                        return n;
                    }
                }
                st.phase = m;
                write_frame(st, table, m, out + n * Ch);
            }
            return frames;
        }

      private:
        /// The rows about phase `m` blended into the state's row, then a dot a channel.
        static void write_frame(state& st, const coeff* table, std::uint64_t m, T* frame) noexcept {
            using blend           = async_blend<T>;
            const std::size_t p   = static_cast<std::uint32_t>(m >> (64u - k_phase_bits)); // below Phases
            const auto        f   = blend::from_q64(m << k_phase_bits);
            const coeff*      c0  = table + p * Taps;
            const coeff*      c1  = c0 + Taps;
            coeff* const      row = st.row;
            for (std::size_t t = 0; t < Taps; ++t) {
                row[t] = blend::blend(c0[t], c1[t], f);
            }
            const T* window = st.history + (std::size_t{st.end} - Taps) * Ch;
            for (std::size_t c = 0; c < Ch; ++c) {
                frame[c] = dot(row, window + c);
            }
        }

        /// The row against one channel of the window, its stride `Ch`.
        static T dot(const coeff* row, const T* x) noexcept {
            using traits = sample_traits<T>;
            if constexpr (traits::is_fixed_point) {
                typename traits::accum acc{};
                for (std::size_t t = 0; t < Taps; ++t) {
                    acc = traits::mac(acc, x[t * Ch], row[t]);
                }
                return traits::finalize(acc);
            }
            else {
                T           s[4] = {};
                std::size_t t    = 0;
                for (; t + 4 <= Taps; t += 4) {
                    s[0] += row[t] * x[t * Ch];
                    s[1] += row[t + 1] * x[(t + 1) * Ch];
                    s[2] += row[t + 2] * x[(t + 2) * Ch];
                    s[3] += row[t + 3] * x[(t + 3) * Ch];
                }
                // The taps past a multiple of 4, at most three, and the loop says so: counting to
                // `Taps` by t alone, GCC 13 at -O3 warns that a fifth sum would be reached where a
                // one-frame pull is inlined (-Waggressive-loop-optimizations, on by default:
                // `g++ -std=c++17 -O3` with no other flag, 13.3.0, over a function that pushes one
                // local and pulls into another through `async<double, 1, 256, 48, 1,
                // async_balanced>`). The loop stays a loop: written out, counted to `Taps % 4`, or
                // left out by `if constexpr` where no tap is past a multiple of 4, GCC 13 compiles
                // the float converter to 31 % more instructions on x86-64
                // (`scripts/icount.py --key host`, async_f32).
                for (std::size_t k = 0; k < 3 && t < Taps; ++t, ++k) {
                    s[k] += row[t] * x[t * Ch];
                }
                return (s[0] + s[1]) + (s[2] + s[3]);
            }
        }

        /// One frame from the staged chunk into the history, popping a chunk when empty.
        template <typename Pop>
        static bool append_one(state& st, Pop& pop) noexcept {
            if (st.staged_read == st.staged_frames) {
                st.staged_frames = static_cast<std::uint32_t>(pop(static_cast<T*>(st.staged), Staged));
                st.staged_read   = 0;
                if (st.staged_frames == 0) {
                    return false;
                }
            }
            if (st.end == Taps + Staged) { // the newest Taps - 1 frames to the front
                constexpr std::size_t keep = Taps - 1;
                std::memmove(st.history, st.history + (Taps + Staged - keep) * Ch, keep * Ch * sizeof(T));
                st.end = static_cast<std::uint32_t>(keep);
            }
            std::memcpy(st.history + std::size_t{st.end} * Ch, st.staged + std::size_t{st.staged_read} * Ch,
                        Ch * sizeof(T));
            ++st.end;
            ++st.staged_read;
            return true;
        }
    };

} // namespace detail


CATENAE_END_NAMESPACE

#endif // CATENAE_DETAIL_ASYNC_RESAMPLER_H
