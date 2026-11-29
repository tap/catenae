/// @file stft.h
/// @brief `stft` and `istft`: a time-domain port into frames of spectra and back, windowed,
/// overlapped and resynthesized by Griffin and Lim's least-squares rule (PLAN.md 5.2, 9.5: C5).
///
/// | Contract   |                                                                              |
/// |------------|------------------------------------------------------------------------------|
/// | Ports      | `stft`: `port<S, Ch>` into `spectrum<S, Ch, N/2 + 1>`; `istft` the reverse   |
/// | Geometry   | frames of N, a power of two from 16 to 65536, every `Hop` frames; Hop       |
/// |            | divides N and is at most N/2, so every sample is in two frames at least      |
/// | Analysis   | per channel, the last N samples times the window w, through the forward     |
/// |            | transform (D25): frame k's window is the samples k Hop + Hop - N to k Hop +  |
/// |            | Hop - 1 since reset, samples before reset being 0. It is stamped by its     |
/// |            | first sample: so its exact latency is (N - Hop) / Hop of its frames         |
/// | Synthesis  | per channel, each frame through the inverse, times w, overlap-added, and   |
/// |            | each sample divided by sum_m w(n - m Hop)^2 (Griffin and Lim, "Signal       |
/// |            | estimation from modified short-time Fourier transform", IEEE Trans. ASSP    |
/// |            | 32(2), 1984): the least-squares signal of a modified spectrum, and the      |
/// |            | input itself of an unmodified one. A frame's first Hop samples are complete |
/// |            | when it arrives, so they are written then: latency 0                        |
/// | Pair       | `stft | istft` is 1:1, its input group Hop, and its output the input N -     |
/// |            | Hop frames later: for noise within [-1, 1], at most 4.2e-7 apart in float and |
/// |            | 8.9e-16 in double over every window at 512 by hops of 256, 128 and 64 and   |
/// |            | 4096 by 1024 (the battery pins 6e-7 and 1.2e-15); q31 its floor in dBFS     |
/// | Ratio      | `stft`: 1/Hop, input group Hop, up to (Hop - 1) / Hop of a frame behind, a  |
/// |            | frame at a time; `istft`: Hop/1, frame by frame, Hop frames at a time        |
/// | Configured | a `window_design<S, N>`, which views its table, so both hold a view (D54);  |
/// |            | `stft{window::hann}` takes a named window's constant                        |
/// | State      | `stft`: per channel the window's samples and the hop's count, at rest all   |
/// |            | zero; `istft`: per channel the overlap-add, and the Hop divisors, scaled by |
/// |            | 2/N, that its `reset` computes in S from the window (q31: each a mantissa    |
/// |            | and a shift, in integer arithmetic)                                         |
/// | Workspace  | `stft`: none, each channel transformed in its place (q15: the forward's    |
/// |            | scratch, N/2 complex<int32_t>); `istft`: one frame of N/2 + 1 bins          |
/// | Tail       | `stft` N - 1 frames, `istft` N/Hop - 1 frames; exact, no residue: zeros in   |
/// |            | transform to zeros                                                           |
/// | Formats    | float, double, q31; q15 `stft` only: a Q15 spectrum is for analysis (D38)   |
/// | Fixed point| a sample times its window, rounded once half up; the spectrum the FFT's.   |
/// |            | `istft` in q31: the block-floating inverse's e applied as a shift of the    |
/// |            | product with the window, rounded once, into an overlap-add in Q(g).(31 - g), |
/// |            | g = log2(N / Hop); each sample times its divisor, rounded once, saturated. A |
/// |            | phase whose squared windows sum below 2^(g - 31) (only from a caller's      |
/// |            | table) is not reconstructed: its samples come out zero or at full scale    |
/// | Contraction| pinned at contraction off: the transforms are the core's, and the windowing |
/// |            | and overlap-add are header templates under the caller's flags               |
/// | Rationale  | D24, D25, D35, D37, D38, D47, D49, D54, PLAN.md 5.2, 9.5                    |
///
/// @req{CAT-STFT-001} From reset, `stft` writes, each Hop frames, every channel's forward of
/// its last N samples times the window (samples before reset 0), bit for bit for any chunking:
/// input group Hop, shortfall (Hop - 1)/Hop, no lead, exact latency (N - Hop)/Hop frames.
/// @req{CAT-STFT-002} `istft` writes, for each frame, Hop samples per channel: the overlap-add of
/// each inverse times the window, each sample divided by its sum of squared windows, bit for bit
/// for any chunking, exact latency 0.
/// @req{CAT-STFT-003} `stft | istft` reproduces its input N - Hop frames later within the floor its
/// battery states, for every window and both formats, and its tails are exact with no residue.
/// @req{CAT-STFT-004} A geometry whose hop does not divide N, or is above N/2, does not compile,
/// and neither does an `istft` in q15 (D38).
/// @req{CAT-STFT-005} In q15 and q31, `stft` writes each frame's forward of its window's samples
/// times the window, each product rounded once; `istft` in q31 writes the overlap-add of each
/// block-floating inverse, shifted by its exponent before the sum and divided by the sum of
/// squared windows, bit for bit for any chunking and within the floor its battery states.
// Copyright 2026 Timothy Place and the catenae contributors
#ifndef CATENAE_STFT_H
#define CATENAE_STFT_H

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <type_traits>

#include "catenae/chain.h" // so that a | b composes what this header declares
#include "catenae/check.h"
#include "catenae/detail/abi.h"
#include "catenae/detail/convert.h"
#include "catenae/detail/shift.h"
#include "catenae/fft.h"
#include "catenae/port.h"
#include "catenae/ratio.h"
#include "catenae/sample_format.h"
#include "catenae/sample_traits.h"
#include "catenae/span.h"
#include "catenae/stage_traits.h"
#include "catenae/table_view.h"
#include "catenae/window.h"

namespace catenae {
    inline namespace CATENAE_ABI {
        namespace detail {
            /// What a frame geometry must be, asserted where a stage is formed: a length the format's
            /// FFT engine takes as a constant plan (`fft_accepts_constant`).
            template <typename S, std::size_t N, std::size_t Hop>
            constexpr bool stft_geometry() noexcept {
                return fft_accepts_constant<S>(N) && N >= window_min_size && Hop >= 1 && N % Hop == 0 && 2 * Hop <= N;
            }

            /// log2 of a power of two.
            constexpr int stft_log2(std::size_t n) noexcept {
                int l = 0;
                while ((std::size_t{1} << static_cast<unsigned>(l)) < n) {
                    ++l;
                }
                return l;
            }

            /// A sample times a window value: in float and double the product; in Q0.15 and Q0.31
            /// the exact product rounded once, half up (a window value is from 0 to the largest, so
            /// nothing saturates).
            template <typename T>
            constexpr T window_product(T x, T w) noexcept {
                if constexpr (std::is_floating_point<T>::value) {
                    return x * w;
                }
                else {
                    constexpr int          f    = sizeof(T) == 2u ? 15 : 31;
                    constexpr std::int64_t half = sizeof(T) == 2u ? 16384 : 1073741824;
                    return narrow<T>(
                        shift_right(static_cast<std::int64_t>(x) * static_cast<std::int64_t>(w) + half, f));
                }
            }

            /// x 2^-k rounded half up and saturated to int32: k from 0 to 62.
            constexpr std::int32_t stft_shr_sat(std::int64_t x, int k) noexcept {
                if (k == 0) {
                    return clamp_sat<std::int32_t>(x);
                }
                const std::int64_t r = shift_left(std::int64_t{1}, k - 1);
                // x + r cannot overflow: |x| is below 2^62 wherever this is called.
                return clamp_sat<std::int32_t>(shift_right(x + r, k));
            }

            /// The forward's scratch, where the format's engine takes some: on the own engines q15's,
            /// its block widened to Q2.29, and on a back end its output (`fft_scratch_size`).
            template <typename S, std::size_t N>
            struct stft_scratch {
                std::array<typename fft_plan<S>::scratch_type, fft_scratch_size<S>(N)> scratch; ///< the forward's
            };
            /// No workspace where the engine takes no scratch.
            template <typename S, std::size_t N>
            struct stft_workspace {
                using type = std::conditional_t<(fft_scratch_size<S>(N) > 0), stft_scratch<S, N>, no_workspace>;
            };

            /// An inverse's workspace: the frame, and the scratch where the engine takes some.
            template <typename C, std::size_t Bins, typename Scratch, std::size_t ScratchSize>
            struct istft_workspace {
                std::array<C, Bins>              frame;   ///< the bins, then the samples
                std::array<Scratch, ScratchSize> scratch; ///< the inverse's (`fft_scratch_size`)
            };
            template <typename C, std::size_t Bins, typename Scratch>
            struct istft_workspace<C, Bins, Scratch, 0> {
                std::array<C, Bins> frame; ///< the bins, then the samples
            };

            /// What an `istft` remembers: each channel's overlap-add and each phase's divisor.
            template <typename V, std::size_t Values, std::size_t Hop, bool Fixed>
            struct istft_state {
                std::array<V, Values> sum;   ///< each channel's overlap-add, its next N samples
                std::array<V, Hop>    scale; ///< 2/N over each phase's sum of squared windows
            };
            /// In fixed point each divisor is a mantissa and a shift: a member the floating state does
            /// without (a zero-length array is no plain member on every library).
            template <typename V, std::size_t Values, std::size_t Hop>
            struct istft_state<V, Values, Hop, true> {
                std::array<V, Values>         sum;   ///< each channel's overlap-add, in Q(g).(31 - g)
                std::array<V, Hop>            scale; ///< each phase's divisor's mantissa
                std::array<std::int32_t, Hop> shift; ///< and its shift
            };

            /// The reciprocal of a phase's sum of squared q31 windows, scaled for an overlap-add
            /// in Q(g).(31 - g): the out = (sum x mantissa) 2^-shift that is sum 2^g / sum w^2.
            struct istft_divisor {
                std::int32_t mantissa;
                std::int32_t shift;
            };
            /// From s, the sum of each square in Q0.62 times 2^-g, rounded: at most 2^62.
            constexpr istft_divisor istft_divisor_of(std::uint64_t s) noexcept {
                if (s == 0u) {
                    return {std::numeric_limits<std::int32_t>::max(), 0}; // only a zero window: saturates
                }
                int l = 63;
                while ((s >> static_cast<unsigned>(l)) == 0u) {
                    --l;
                }
                // t is s normalized to [2^31, 2^32); 2^62 / t is in (2^30, 2^31].
                const std::uint64_t t =
                    l >= 31 ? s >> static_cast<unsigned>(l - 31) : s << static_cast<unsigned>(31 - l);
                std::uint64_t m = ((std::uint64_t{1} << 62u) + t / 2u) / t;
                int           k = l - 31;
                if (m == (std::uint64_t{1} << 31u)) {
                    m = std::uint64_t{1} << 30u;
                    k -= 1;
                }
                if (k < 0) {
                    return {std::numeric_limits<std::int32_t>::max(), 0}; // a gain of 2^31 or more: saturates
                }
                return {static_cast<std::int32_t>(m), k};
            }
        } // namespace detail

        /// @brief Frames of N windowed samples every `Hop`, into spectra, over a `port<S, Ch>`.
        template <typename S, std::size_t N, std::size_t Hop, std::size_t Ch>
        class basic_stft {
            static_assert(Ch >= 1, "catenae: an STFT has at least one channel");
            static_assert(
                detail::stft_geometry<S, N, Hop>(),
                "catenae: an STFT's frame is a power of two from 16 to 65536, its hop dividing it and at most "
                "half of it");

          public:
            static constexpr std::size_t bins = N / 2 + 1;             ///< per channel, DC to Nyquist
            using input_port                  = port<S, Ch>;           ///< what it reads
            using output_port                 = spectrum<S, Ch, bins>; ///< what it writes
            using window_type                 = window_design<S, N>;   ///< what it windows with

          private:
            using value_type   = storage_t<S>;
            using complex_type = complex<value_type>;

          public:
            static constexpr ratio       rate_ratio{1, static_cast<std::uint32_t>(Hop)}; ///< a frame each Hop
            static constexpr std::size_t input_group = Hop;                              ///< a hop
            static constexpr ratio max_shortfall{static_cast<std::uint32_t>(Hop - 1), static_cast<std::uint32_t>(Hop)};
            static constexpr ratio max_lead{0, 1};                  ///< never ahead
            static constexpr std::size_t output_quantum    = 1;     ///< a frame at a time
            static constexpr bool        is_in_place       = false; ///< two port types
            static constexpr bool        has_exact_latency = true;  ///< every frequency alike
            /// (N - Hop) / Hop of its frames: a frame is stamped by its window's first sample.
            static constexpr ratio exact_latency =
                reduce(ratio{static_cast<std::uint32_t>(N - Hop), static_cast<std::uint32_t>(Hop)});
            static constexpr bool rests_at_zero = true; ///< silence before, nothing gathered

            /// What one instance remembers.
            struct state {
                std::array<value_type, Ch * N> history; ///< each channel's window, oldest first
                std::uint32_t                  count;   ///< the hop's frames so far, below Hop
            };
            /// Each channel transforms in its place in the output; q15's forward has its scratch.
            using workspace = typename detail::stft_workspace<S, N>::type;

            /// An STFT windowing with `window`.
            explicit constexpr basic_stft(const window_type& window) noexcept
                : m_window(window) {}
            /// An STFT windowing with a named window's constant.
            template <window_shape Shape>
            explicit constexpr basic_stft(window::named<Shape> shape) noexcept
                : m_window(shape) {}

            /// The window.
            constexpr const window_type& window() const noexcept { return m_window; }

            /// The frames into the hop; each hop, when its last frame arrives, a spectrum frame.
            std::size_t run(state& st, workspace& ws, span<const value_type> in,
                            span<complex_type> out) const noexcept {
                const std::size_t frames = in.size() / Ch;
                if constexpr (detail::k_audit_level) {
                    detail::check_audit(st.count < Hop, check::invariant);
                    detail::check_audit(out.size() >= outputs_for(st, frames) * Ch * bins, check::index_out_of_range);
                }
                const value_type* from    = in.data();
                std::size_t       count   = st.count;
                std::size_t       left    = frames;
                std::size_t       written = 0;
                while (left > 0) {
                    const std::size_t take = std::min(left, Hop - count);
                    for (std::size_t f = 0; f < take; ++f) {
                        for (std::size_t c = 0; c < Ch; ++c) { // de-interleaved as it arrives
                            st.history[c * N + (N - Hop) + count + f] = from[f * Ch + c];
                        }
                    }
                    from += take * Ch;
                    left -= take;
                    count += take;
                    if (count == Hop) {
                        frame(st, ws, out.data() + written * Ch * bins);
                        ++written;
                        count = 0;
                    }
                }
                st.count = detail::narrow<std::uint32_t>(count);
                return written;
            }

            /// Whole hops: the frames the hop so far and n more complete.
            static constexpr std::size_t outputs_for(const state& st, std::size_t n) noexcept {
                return (st.count + n) / Hop;
            }
            /// The frames that complete k hops.
            static constexpr std::size_t frames_needed(const state& st, std::size_t k) noexcept {
                return k == 0 ? 0 : k * Hop - st.count;
            }
            /// From any state: up to Hop - 1 frames gathered, then n.
            static constexpr std::size_t max_outputs_for(std::size_t n) noexcept { return (Hop - 1 + n) / Hop; }
            /// From rest, a frame each whole hop.
            static constexpr std::size_t outputs_from_rest(std::size_t n) noexcept { return n / Hop; }
            /// `{(N - Hop) / Hop, 0}` of its frames.
            stage_latency latency() const noexcept {
                return {static_cast<float>(N - Hop) / static_cast<float>(Hop), 0.0f};
            }
            /// N - 1: then every window still to be written holds only zeros.
            std::size_t tail_frames() const noexcept { return N - 1; }
            /// N - 1, as exact.
            std::size_t practical_tail_frames() const noexcept { return N - 1; }
            /// None: a window of zeros transforms to zero.
            float flush_residue() const noexcept { return 0.0f; }

          private:
            /// Every channel's window, times w, through the forward into its place in `to`; then
            /// the window moves on by a hop.
            void frame(state& st, workspace& ws, complex_type* to) const noexcept {
                constexpr auto        plan    = fft_plan<S>::template of<N>();
                constexpr std::size_t quarter = N / 4;
                const auto&           w       = m_window.half();
                for (std::size_t c = 0; c < Ch; ++c) {
                    value_type* const   h = st.history.data() + c * N;
                    complex_type* const f = to + c * bins;
                    for (std::size_t n = 0; n < quarter; ++n) { // {x[2n], x[2n + 1]}: the half before N/2
                        f[n] = complex_type{detail::window_product(h[2 * n], w[2 * n]),
                                            detail::window_product(h[2 * n + 1], w[2 * n + 1])};
                    }
                    for (std::size_t n = quarter; n < N / 2; ++n) { // and after it, w mirrored
                        f[n] = complex_type{detail::window_product(h[2 * n], w[N - 2 * n]),
                                            detail::window_product(h[2 * n + 1], w[N - 2 * n - 1])};
                    }
                    if constexpr (fft_scratch_size<S>(N) > 0) {
                        using scratch_type = typename fft_plan<S>::scratch_type;
                        plan.forward(span<complex_type, bins>(f, bins),
                                     span<scratch_type, fft_scratch_size<S>(N)>(ws.scratch));
                    }
                    else {
                        static_cast<void>(ws);
                        plan.forward(span<complex_type, bins>(f, bins));
                    }
                    std::copy(h + Hop, h + N, h);
                }
            }

            window_type m_window;
        };

        /// @brief Spectra back into a `port<S, Ch>`: each frame's inverse windowed and overlap-added,
        /// N samples every `Hop`, by the least-squares rule.
        template <typename S, std::size_t N, std::size_t Hop, std::size_t Ch>
        class basic_istft {
            static_assert(Ch >= 1, "catenae: an inverse STFT has at least one channel");
            static_assert(!std::is_same<S, q15>::value,
                          "catenae: a q15 spectrum is for analysis only: there is no istft in q15 (D38)");
            static_assert(
                detail::stft_geometry<S, N, Hop>(),
                "catenae: an STFT's frame is a power of two from 16 to 65536, its hop dividing it and at most "
                "half of it");

          public:
            static constexpr std::size_t bins = N / 2 + 1;             ///< per channel, DC to Nyquist
            using input_port                  = spectrum<S, Ch, bins>; ///< what it reads
            using output_port                 = port<S, Ch>;           ///< what it writes
            using window_type                 = window_design<S, N>;   ///< what it windows with

          private:
            using value_type   = storage_t<S>;
            using complex_type = complex<value_type>;

          public:
            static constexpr ratio       rate_ratio{static_cast<std::uint32_t>(Hop), 1}; ///< Hop frames each
            static constexpr std::size_t input_group = 1;                                ///< frame by frame
            static constexpr ratio       max_shortfall{0, 1};                            ///< never behind
            static constexpr ratio       max_lead{0, 1};                                 ///< never ahead
            static constexpr std::size_t output_quantum    = Hop;                        ///< a hop at a time
            static constexpr bool        is_in_place       = false;                      ///< two port types
            static constexpr bool        has_exact_latency = true;                       ///< every frequency alike
            static constexpr ratio       exact_latency{0, 1}; ///< a frame's first Hop samples, when it arrives

            /// The overlap-add's guard bits in q31: log2(N / Hop), for the sum of N / Hop frames.
            static constexpr int guard_bits = detail::stft_log2(N / Hop);

            /// What one instance remembers.
            using state = detail::istft_state<value_type, Ch * N, Hop, format_traits<S>::is_fixed_point>;
            /// What a call needs: one channel's frame at a time, and the inverse's scratch where the
            /// engine takes some.
            using workspace =
                detail::istft_workspace<complex_type, bins, typename fft_plan<S>::scratch_type, fft_scratch_size<S>(N)>;

            /// An inverse STFT windowing with `window`.
            explicit constexpr basic_istft(const window_type& window) noexcept
                : m_window(window) {}
            /// An inverse STFT windowing with a named window's constant.
            template <window_shape Shape>
            explicit constexpr basic_istft(window::named<Shape> shape) noexcept
                : m_window(shape) {}

            /// The window.
            constexpr const window_type& window() const noexcept { return m_window; }

            /// Silence in the overlap-add, and each phase's divisor from the window, in S: in q31 a
            /// mantissa and a shift from the exact squares, in integer arithmetic.
            void reset(state& st) const noexcept {
                st.sum = {};
                for (std::size_t r = 0; r < Hop; ++r) {
                    if constexpr (format_traits<S>::is_fixed_point) {
                        std::uint64_t squares = 0u; // each Q0.62 square times 2^-g, rounded: at most 2^62
                        for (std::size_t n = r; n < N; n += Hop) {
                            const auto w = static_cast<std::uint64_t>(m_window[n]);
                            squares += (w * w + (std::uint64_t{1} << static_cast<unsigned>(guard_bits - 1)))
                                       >> static_cast<unsigned>(guard_bits);
                        }
                        const detail::istft_divisor d = detail::istft_divisor_of(squares);
                        st.scale[r]                   = d.mantissa;
                        st.shift[r]                   = d.shift;
                    }
                    else {
                        value_type squares = value_type{0};
                        for (std::size_t n = r; n < N; n += Hop) {
                            squares += m_window[n] * m_window[n];
                        }
                        st.scale[r] = (value_type{2} / static_cast<value_type>(N)) / squares;
                    }
                }
            }

            /// Each frame's Hop samples per channel, interleaved.
            std::size_t run(state& st, workspace& ws, span<const complex_type> in,
                            span<value_type> out) const noexcept {
                const std::size_t frames = in.size() / (Ch * bins);
                if constexpr (detail::k_audit_level) {
                    detail::check_audit(out.size() >= frames * Hop * Ch, check::index_out_of_range);
                }
                for (std::size_t k = 0; k < frames; ++k) {
                    frame(st, ws, in.data() + k * Ch * bins, out.data() + k * Hop * Ch);
                }
                return frames * Hop;
            }

            /// n frames in, n Hop out.
            static constexpr std::size_t outputs_for(const state&, std::size_t n) noexcept { return n * Hop; }
            /// The frames that write k.
            static constexpr std::size_t frames_needed(const state&, std::size_t k) noexcept {
                return (k + Hop - 1) / Hop;
            }
            /// n Hop, from any state.
            static constexpr std::size_t max_outputs_for(std::size_t n) noexcept { return n * Hop; }
            /// None: a frame's first Hop samples are written when it arrives.
            stage_latency latency() const noexcept { return {0.0f, 0.0f}; }
            /// N/Hop - 1: then the overlap-add holds only what zero frames added.
            std::size_t tail_frames() const noexcept { return N / Hop - 1; }
            /// N/Hop - 1, as exact.
            std::size_t practical_tail_frames() const noexcept { return N / Hop - 1; }
            /// None: a frame of zeros transforms to zero.
            float flush_residue() const noexcept { return 0.0f; }

          private:
            /// The inverse over the workspace's frame, with its scratch where the engine takes some.
            /// @return its exponent.
            template <typename Plan>
            static int inverse(const Plan& plan, workspace& ws) noexcept {
                if constexpr (fft_scratch_size<S>(N) > 0) {
                    return plan.inverse(ws.frame, ws.scratch);
                }
                else {
                    return plan.inverse(ws.frame);
                }
            }

            /// q31: the sum and one term, the inverse's sample x times w shifted by s rounded
            /// half up, saturated.
            static std::int32_t add_term(std::int32_t sum, std::int32_t x, std::int32_t w, int s) noexcept {
                const std::int32_t t =
                    detail::stft_shr_sat(static_cast<std::int64_t>(x) * static_cast<std::int64_t>(w), s);
                return detail::clamp_sat<std::int32_t>(static_cast<std::int64_t>(sum) + static_cast<std::int64_t>(t));
            }

            /// One frame: per channel its inverse times w into the overlap-add, its first Hop
            /// samples out, divided; then the overlap-add moves on by a hop.
            void frame(state& st, workspace& ws, const complex_type* bins_in, value_type* to) const noexcept {
                constexpr auto      plan = fft_plan<S>::template of<N>();
                complex_type* const f    = ws.frame.data();
                const auto&         w    = m_window.half();
                for (std::size_t c = 0; c < Ch; ++c) {
                    std::copy(bins_in + c * bins, bins_in + (c + 1) * bins, f);
                    const int         e = inverse(plan, ws);
                    value_type* const a = st.sum.data() + c * N;
                    if constexpr (format_traits<S>::is_fixed_point) {
                        // The inverse times 2^(e + 1) is the windowed frame (the forward's 2^-(log2 N
                        // + 1) against the sum's N): the product with w, Q0.62, shifted to the
                        // overlap-add's Q(g).(31 - g) in one rounding.
                        const int s = 30 + guard_bits - e;
                        for (std::size_t n = 0; n < N / 4; ++n) {
                            a[2 * n]     = add_term(a[2 * n], f[n].re, w[2 * n], s);
                            a[2 * n + 1] = add_term(a[2 * n + 1], f[n].im, w[2 * n + 1], s);
                        }
                        for (std::size_t n = N / 4; n < N / 2; ++n) {
                            a[2 * n]     = add_term(a[2 * n], f[n].re, w[N - 2 * n], s);
                            a[2 * n + 1] = add_term(a[2 * n + 1], f[n].im, w[N - 2 * n - 1], s);
                        }
                        for (std::size_t i = 0; i < Hop; ++i) {
                            to[i * Ch + c] = detail::stft_shr_sat(
                                static_cast<std::int64_t>(a[i]) * static_cast<std::int64_t>(st.scale[i]), st.shift[i]);
                        }
                    }
                    else {
                        detail::check_audit(e == 1, check::invariant); // 2/N, so 2^-e, is in the divisor
                        for (std::size_t n = 0; n < N / 4; ++n) {
                            a[2 * n] += f[n].re * w[2 * n];
                            a[2 * n + 1] += f[n].im * w[2 * n + 1];
                        }
                        for (std::size_t n = N / 4; n < N / 2; ++n) {
                            a[2 * n] += f[n].re * w[N - 2 * n];
                            a[2 * n + 1] += f[n].im * w[N - 2 * n - 1];
                        }
                        for (std::size_t i = 0; i < Hop; ++i) {
                            to[i * Ch + c] = a[i] * st.scale[i];
                        }
                    }
                    std::copy(a + Hop, a + N, a);
                    std::fill(a + N - Hop, a + N, value_type{0});
                }
            }

            window_type m_window;
        };

        template <std::size_t N, std::size_t Hop, std::size_t Ch>
        using stft = basic_stft<float, N, Hop, Ch>; ///< in float (D24)
        template <std::size_t N, std::size_t Hop, std::size_t Ch>
        using stft_f64 = basic_stft<double, N, Hop, Ch>; ///< in double
        template <std::size_t N, std::size_t Hop, std::size_t Ch>
        using stft_q15 = basic_stft<q15, N, Hop, Ch>; ///< in Q15: analysis only (D38)
        template <std::size_t N, std::size_t Hop, std::size_t Ch>
        using stft_q31 = basic_stft<q31, N, Hop, Ch>; ///< in Q31
        template <std::size_t N, std::size_t Hop, std::size_t Ch>
        using istft = basic_istft<float, N, Hop, Ch>; ///< in float (D24)
        template <std::size_t N, std::size_t Hop, std::size_t Ch>
        using istft_f64 = basic_istft<double, N, Hop, Ch>; ///< in double
        template <std::size_t N, std::size_t Hop, std::size_t Ch>
        using istft_q31 = basic_istft<q31, N, Hop, Ch>; ///< in Q31, over the block-floating inverse

        template <typename S, std::size_t N, std::size_t Hop, std::size_t Ch>
        struct is_stage<basic_stft<S, N, Hop, Ch>> : std::true_type {};
        template <typename S, std::size_t N, std::size_t Hop, std::size_t Ch>
        struct is_stage<basic_istft<S, N, Hop, Ch>> : std::true_type {};
        /// Both view their window's table.
        template <typename S, std::size_t N, std::size_t Hop, std::size_t Ch>
        struct holds_view<basic_stft<S, N, Hop, Ch>> : std::true_type {};
        template <typename S, std::size_t N, std::size_t Hop, std::size_t Ch>
        struct holds_view<basic_istft<S, N, Hop, Ch>> : std::true_type {};

    } // namespace CATENAE_ABI
} // namespace catenae

#endif // CATENAE_STFT_H
