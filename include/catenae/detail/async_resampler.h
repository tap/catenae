/// @file async_resampler.h
/// @brief The asynchronous converter's fractional resampler: a read position that creeps by a
/// rate deviation over a polyphase bank, as a plain state and kernels over it (PLAN.md 12).
///
/// | Contract   |                                                                              |
/// |------------|------------------------------------------------------------------------------|
/// | Ratio      | each output frame advances the read position 1 + eps input frames           |
/// | Phase      | an unsigned Q0.64 fraction; eps a signed Q0.64 step, set once a call. A step |
/// |            | that wraps past 1 takes two input frames (a forward slip), one that wraps   |
/// |            | below 0 takes none (a backward slip); so a slip is exact, never a rounding  |
/// | Row        | the top log2 L bits of the phase pick row p, the bits below blend rows p and |
/// |            | p + 1 once a frame into a row in the state, which every channel's dot reads |
/// | Blend      | float: 24 bits, (frac >> 40) 2^-24, a + f (b - a) in float; double: 53 bits;|
/// |            | q15: Q15, a + floor(f (b - a) / 2^15); q31 and Q4.27: Q20, likewise          |
/// | Dot        | the row against the newest `Taps` frames, oldest first, per channel: four    |
/// |            | partial sums over t mod 4, (s0 + s1) + (s2 + s3), in a floating format (D36);|
/// |            | `sample_traits`' mac chain and its one rounding in a fixed one               |
/// | History    | one frame-major line of `Taps` + `Chunk` frames; when full, the newest       |
/// |            | `Taps` - 1 move to its front. Input arrives `Chunk` frames a pop, staged    |
/// | Ripple     | a constant at half scale through every phase, fast and balanced banks:     |
/// |            | float 1.9e-6 and 1.2e-7, double 1.8e-6 and 1.2e-9, q15 4.9e-4 and 5.5e-4   |
/// |            | (16 and 18 LSBs: Q15 blend fractions), q31 1.8e-6 and 1.4e-8 of full scale; |
/// |            | `ctest -R AConstantComesOut -V`, x86-64, GCC 13, contraction off            |
/// | State      | plain storage, all zero at rest: unprimed, at phase 0, nothing staged       |
/// | Dry        | a pop that returns nothing ends the call early, the phase not advanced for |
/// |            | that frame; the caller resets and primes again before the next              |
/// | Formats    | float, double, q15, q31, Q4.27                                               |
/// | Method     | SampleRateTap's fractional_resampler, blend_row_phase and blend stratum at  |
/// |            | 4496888 (polyphase_filter.h, sample_traits.h), NOTICE.md; the float dot's   |
/// |            | four sums and the double blend are new                                       |
///
/// @req{CAT-ASYNC-RESAMPLER-001} In q15 and q31, mono and stereo, at a deviation of +5e-3 and -5e-3
/// over every ROM bank, the output is its pin bit for bit; in float within twice its measured error
/// of its pinned values; and a forward and a backward slip each happen within the run.
///
/// @req{CAT-ASYNC-RESAMPLER-002} The output and the phase it reaches are the same, bit for bit,
/// for any split of the output frames into calls (1, 64, 256, and 64, 37, 1, 100) and any pop
/// chunk (1, 16, 64), in every format.
///
/// @req{CAT-ASYNC-RESAMPLER-003} At a deviation of 0 the phase stays at 0: each output frame is
/// row 0 against the newest `Taps` input frames, the frames advancing one for one, exactly; and
/// at any deviation a constant input comes out within the card's ripple of the row sums.
///
/// @req{CAT-ASYNC-RESAMPLER-004} Through the converter at +200 ppm a sine at half scale keeps
/// its bank's floor: balanced over 114, 106 and 100 dB at 6, 12 and 19.5 kHz of 48 kHz (96 at
/// 19.5 kHz in q31 and Q4.27), transparent over 103 dB at 19.5 kHz, and q15 over 73 dB at each.
///
/// @req{CAT-ASYNC-RESAMPLER-005} A slip leaves no step: a 1 kHz sine of amplitude A through
/// +500 ppm has a second difference under 1.5 A w^2, a clean sine's being A w^2, in float and
/// double.
///
/// @req{CAT-ASYNC-RESAMPLER-006} A fixed format saturates and never wraps, in q15, q31 and
/// Q4.27: a sine at 0.99 of the rail keeps that second difference within 4 LSBs; noise at the
/// rails comes out the double model's output clamped, within 1.8e-3 of the rail in q15 and
/// 6.6e-8 in the others; a constant at a rail stays within 2.4e-3 and 5.8e-8 of it.
///
/// @req{CAT-ASYNC-RESAMPLER-007} A burst of NaN and infinities in one channel makes non-finite
/// only the outputs whose window holds it, a span of at most the burst, `Taps` and 1 frames; the
/// other channel and the converter's report are those of a twin given no burst, bit for bit.
///
/// @req{CAT-ASYNC-RESAMPLER-008} Each of 12 channels in float and of 16 in q15 comes out with
/// its own tone, over 100 and 72 dB, and under -100 and -72 dB of any other channel's; beside a
/// tone a silent channel stays exactly zero.
///
/// @req{CAT-ASYNC-RESAMPLER-009} At every phase a sine comes out the sine delayed by the bank's
/// group delay: through balanced its error is under -95 dB of it to 10 kHz and -65 dB at 19 kHz
/// of 48 kHz, through transparent under -104 dB at 997 Hz and -80 dB at 19 kHz.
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
    template <typename T, std::size_t Ch, std::size_t Taps, std::size_t Chunk>
    struct async_resampler_state {
        T                                history[(Taps + Chunk) * Ch]; ///< frame-major, oldest first
        T                                staged[Chunk * Ch];           ///< popped, not yet in the history
        typename sample_traits<T>::coeff row[Taps];                    ///< this frame's blended row
        std::uint64_t                    phase;                        ///< the position, Q0.64
        std::uint32_t                    end;                          ///< frames in the history
        std::uint32_t                    staged_frames;                ///< frames in `staged`
        std::uint32_t                    staged_read;                  ///< of which read
        std::uint32_t                    primed;                       ///< 1 once primed
    };

    /// The resampler's kernels over `Phases` x `Taps` rows, for `Ch` channels of T
    /// (a storage type), popping `Chunk` frames at a time.
    template <typename T, std::size_t Ch, std::size_t Phases, std::size_t Taps, std::size_t Chunk>
    struct async_resampler {
        static_assert(Ch >= 1 && Chunk >= 1, "catenae: a resampler has a channel and a chunk");
        using coeff                            = typename sample_traits<T>::coeff;
        using state                            = async_resampler_state<T, Ch, Taps, Chunk>;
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
                st.staged_frames = static_cast<std::uint32_t>(pop(static_cast<T*>(st.staged), Chunk));
                st.staged_read   = 0;
                if (st.staged_frames == 0) {
                    return false;
                }
            }
            if (st.end == Taps + Chunk) { // the newest Taps - 1 frames to the front
                constexpr std::size_t keep = Taps - 1;
                std::memmove(st.history, st.history + (Taps + Chunk - keep) * Ch, keep * Ch * sizeof(T));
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
