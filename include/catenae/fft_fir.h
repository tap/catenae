/// @file fft_fir.h
/// @brief `fft_fir`: an FIR by fast convolution (overlap-save), a hop at a time; `fft_fir_any`, any FIR.
///
/// `fft_fir` runs an FIR of `Taps` taps by overlap-save (Oppenheim and Schafer, 3rd ed., 8.7.3;
/// Stockham 1966): per channel, the segment of the hop before and this one, N = 2 Hop samples,
/// goes through the forward transform, times the design's spectrum and through the inverse, and its
/// last `Hop` samples are the linear convolution, since Hop is at least Taps - 1. A hop is
/// written whole when its last frame arrives, so all of its work, 2 Ch transforms of N and Ch
/// products of Hop + 1 bins, is on the call that completes it; `steady<>` makes the stage
/// frame-synchronous, `Hop - 1` frames later. The transforms and the product by the spectrum are
/// in the compiled core (`detail/fft_fir_kernel.h`), at contraction off, and the header only copies
/// and, in fixed point, shifts, so on the own engines the output's bits are a function of the input
/// and the design alone, on every target, float included. In q31 and Q4.27 each product is shifted
/// by the hop's least shift and each output by the inverse's exponent and that shift. On a
/// Cortex-M33 (Bench run 46028066821), 255 taps in hops of 256, stereo, in `steady<>` in
/// callbacks of 64, take 195 instructions an output and 89,817 in the worst callback, where the
/// direct form takes 1,050 an output. `fft_fir_any` runs any FIR, its latency its design's. The
/// stage views its design's spectrum, so a spectrum made into a caller's storage must outlive it. A
/// control thread replaces that design while the stage runs through an `exchange`
/// (`catenae/exchange.h`), which says when the spectrum before may be written again.
///
/// | Contract    |                                                                                                  |
/// |-------------|--------------------------------------------------------------------------------------------------|
/// | Ports       | `port<S, Ch>` in and out                                                                         |
/// | Ratio       | 1:1, input group `Hop`, up to `Hop - 1` frames behind, never ahead, quantum `Hop`                |
/// | Configured  | an `fft_fir_design<S, Taps, Hop, Phase>`, a view (`holds_view`); `set_design()` between calls    |
/// | State       | per channel the hop before; the hop so far, interleaved; its count; rests at zero                |
/// | Workspace   | one frame of `Hop + 1` bins, one channel at a time, and the engine's scratch, if any             |
/// | Latency     | `fft_fir`: exactly (Taps - 1)/2 frames, the waiting for a hop apart; `fft_fir_any`: its design's |
/// | Tail        | 2 Hop - 1 frames, exact and practical, no residue                                                |
/// | Formats     | float, double, q31 and Q4.27                                                                     |
/// | Fixed point | q31 and Q4.27, one set of integers: a Q2.29 spectrum, a shift per hop, no exponent out           |
/// | Cost        | all of a hop's work on the call that completes it; the other calls only copy                     |
/// | Limits      | a non-finite input spoils its channel's output in the two hops whose segments hold it            |
///
/// Its requirements, @reqref{CAT-FFT-FIR-001} to @reqref{CAT-FFT-FIR-008}, are in
/// `requirements/fft_fir.sdoc`, its limit @reqref{CAT-FFT-FIR-007}.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_FFT_FIR_H
#define CATENAE_FFT_FIR_H

#include "catenae/detail/fft_fir_kernel.h"
#include "catenae/fft.h"
#include "catenae/fft_fir_design.h"
#include "catenae/fir_design.h"
#include "catenae/stage.h"

CATENAE_BEGIN_NAMESPACE


namespace detail {

    CATENAE_BEGIN_FFT_NAMESPACE

    /// An FFT FIR's workspace: the frame, and the transforms' scratch where the engine takes
    /// some (a zero-length array is no plain member on every library).
    template <typename C, std::size_t Frame, typename Scratch, std::size_t ScratchSize>
    struct fft_fir_workspace {
        std::array<C, Frame>             frame;   ///< the segment, then its bins, then its samples
        std::array<Scratch, ScratchSize> scratch; ///< the transforms' (`fft_scratch_size`)
    };

    template <typename C, std::size_t Frame, typename Scratch>
    struct fft_fir_workspace<C, Frame, Scratch, 0> {
        std::array<C, Frame> frame; ///< the segment, then its bins, then its samples
    };

    CATENAE_END_FFT_NAMESPACE

} // namespace detail


CATENAE_BEGIN_FFT_NAMESPACE


/// An FIR of `Taps` taps by overlap-save in hops of `Hop` frames over a
/// `port<S, Ch>`, from the spectrum its design holds.
template <typename S, std::size_t Ch, std::size_t Taps, std::size_t Hop = fft_fir_hop_for(Taps),
          fir_phase Phase = fir_phase::linear>
class fft_fir {
    static_assert(Ch >= 1, "catenae: an FFT FIR has at least one channel");

  public:
    using input_port  = port<S, Ch>;                         ///< what it reads
    using output_port = port<S, Ch>;                         ///< what it writes
    using design_type = fft_fir_design<S, Taps, Hop, Phase>; ///< what it runs

  private:
    using value_type   = storage_t<S>;
    using complex_type = complex<value_type>;

    /// The format of its transforms: q31's for Q4.27 too, the same integers.
    using fft_format = std::conditional_t<std::is_same<S, q4_27>::value, q31, S>;

    /// The transforms' scratch entries: none on the own engines.
    static constexpr std::size_t k_scratch = fft_scratch_size<fft_format>(2 * Hop);

  public:
    static constexpr ratio       rate_ratio{1, 1};                                      ///< 1:1
    static constexpr std::size_t input_group = Hop;                                     ///< a hop
    static constexpr ratio       max_shortfall{static_cast<std::uint32_t>(Hop - 1), 1}; ///< waiting
    static constexpr ratio       max_lead{0, 1};                                        ///< never ahead
    static constexpr std::size_t output_quantum    = Hop;                               ///< a hop whole
    static constexpr bool        is_in_place       = false;                             ///< it bursts
    static constexpr bool        has_exact_latency = Phase == fir_phase::linear;        ///< linear phase only

    /// (Taps - 1) / 2 frames for linear phase, reduced; 0 otherwise.
    static constexpr ratio exact_latency =
        has_exact_latency ? reduce(ratio{static_cast<std::uint32_t>(Taps - 1), 2}) : ratio{0, 1};
    static constexpr bool rests_at_zero = true; ///< silence before, nothing gathered

    /// What one instance remembers.
    struct state {
        std::array<value_type, Ch * Hop> held;     ///< this hop's frames so far, interleaved
        std::array<value_type, Ch * Hop> previous; ///< the hop before, channel after channel
        std::uint32_t                    count;    ///< the frames in `held`, below Hop
    };

    /// What a call needs: one channel's frame at a time, and the transforms' scratch where the
    /// engine takes some.
    using workspace =
        detail::fft_fir_workspace<complex_type, Hop + 1, typename fft_plan<fft_format>::scratch_type, k_scratch>;

    /// An FFT FIR running `design`.
    explicit constexpr fft_fir(const design_type& design) noexcept
    : m_design(design) {}

    /// The stage of the design `design_type::from_taps(taps, table, workspace)` makes, the
    /// spectrum of `taps` written into `table`, which the stage views; or the designer's
    /// status. Outside the audio path.
    static expected<fft_fir, status> from_taps(const typename design_type::taps_type&                  taps,
                                               span<typename design_type::bin_type, design_type::bins> table,
                                               span<complex<double>, design_type::workspace_size> workspace) noexcept {
        return made<fft_fir>(design_type::from_taps(taps, table, workspace));
    }

    /// The design it runs.
    constexpr const design_type& design() const noexcept {
        return m_design;
    }

    /// A new design, applied from the next hop to the segment as it stands. Between
    /// calls only; it cannot fail.
    constexpr void set_design(const design_type& design) noexcept {
        m_design = design;
    }

    /// Always: no state holds a design, so once another is set the one before is read no more. What
    /// an `exchange` asks before it gives a design's table back.
    static constexpr bool settled(const state&) noexcept {
        return true;
    }

    /// The frames into the hop; each hop, when its last frame arrives, out whole.
    std::size_t run(state& st, workspace& ws, span<const value_type> in, span<value_type> out) const noexcept {
        const std::size_t frames = in.size() / Ch;
        if constexpr (detail::k_audit_level) {
            check_audit(st.count < Hop, check::invariant);
            check_audit(out.size() >= outputs_for(st, frames) * Ch, check::index_out_of_range);
        }
        const value_type* from    = in.data();
        value_type* const to      = out.data();
        std::size_t       count   = st.count;
        std::size_t       left    = frames;
        std::size_t       written = 0;
        while (left > 0) {
            const std::size_t take = std::min(left, Hop - count);
            std::copy(from, from + take * Ch, st.held.data() + count * Ch);
            from += take * Ch;
            left -= take;
            count += take;
            if (count == Hop) {
                block(st, ws, to + written * Ch);
                written += Hop;
                count = 0;
            }
        }
        st.count = narrow<std::uint32_t>(count);
        return written;
    }

    /// Whole hops: what the frames so far and n more complete.
    static constexpr std::size_t outputs_for(const state& st, std::size_t n) noexcept {
        return (st.count + n) / Hop * Hop;
    }

    /// The frames that complete enough hops for k.
    static constexpr std::size_t frames_needed(const state& st, std::size_t k) noexcept {
        return k == 0 ? 0 : (k + Hop - 1) / Hop * Hop - st.count;
    }

    /// From any state: up to Hop - 1 frames gathered, then n.
    static constexpr std::size_t max_outputs_for(std::size_t n) noexcept {
        return (Hop - 1 + n) / Hop * Hop;
    }

    /// From rest, a hop is written when its last frame arrives.
    static constexpr std::size_t outputs_from_rest(std::size_t n) noexcept {
        return n / Hop * Hop;
    }

    /// The design's `{nominal, deviation}`: (Taps - 1) / 2 and 0 for linear phase.
    stage_latency latency() const noexcept {
        return m_design.latency();
    }

    /// 2 Hop - 1: the last segment holding a sample written, the rest are zeros.
    std::size_t tail_frames() const noexcept {
        return 2 * Hop - 1;
    }

    /// 2 Hop - 1, as exact.
    std::size_t practical_tail_frames() const noexcept {
        return 2 * Hop - 1;
    }

    /// None: a segment of zeros transforms to zero.
    float flush_residue() const noexcept {
        return 0.0f;
    }

  private:
    /// The forward over the workspace's frame, with its scratch where the engine takes some.
    template <typename Plan>
    static void forward(const Plan& plan, workspace& ws) noexcept {
        if constexpr (k_scratch > 0) {
            plan.forward(ws.frame, ws.scratch);
        }
        else {
            plan.forward(ws.frame);
        }
    }

    /// The inverse, likewise. @return its exponent.
    template <typename Plan>
    static int inverse(const Plan& plan, workspace& ws) noexcept {
        if constexpr (k_scratch > 0) {
            return plan.inverse(ws.frame, ws.scratch);
        }
        else {
            return plan.inverse(ws.frame);
        }
    }

    /// The hop just completed, each channel through its segment, out interleaved.
    void block(state& st, workspace& ws, value_type* to) const noexcept {
        constexpr std::size_t half = Hop / 2;
        constexpr auto        plan = fft_plan<fft_format>::template of<2 * Hop>();
        complex_type* const   f    = ws.frame.data();
        for (std::size_t c = 0; c < Ch; ++c) {
            value_type* const       before = st.previous.data() + c * Hop;
            const value_type* const now    = st.held.data() + c; // every Ch-th
            for (std::size_t n = 0; n < half; ++n) {             // {x[2n], x[2n + 1]}, the segment
                f[n]        = complex_type{before[2 * n], before[2 * n + 1]};
                f[half + n] = complex_type{now[2 * n * Ch], now[(2 * n + 1) * Ch]};
            }
            for (std::size_t i = 0; i < Hop; ++i) {
                before[i] = now[i * Ch];
            }
            forward(plan, ws);
            if constexpr (format_traits<S>::is_fixed_point) {
                // The forward's 2^-(log2 N + 1), the spectrum's Q2.29, the product's 2^-s
                // and the inverse's 2^e: the output is the inverse's frame x 2^(e + s - 28).
                const int s = detail::fft_fir_product(f, m_design.data(), Hop + 1);
                const int e = inverse(plan, ws);
                const int k = e + s - 28;
                for (std::size_t n = 0; n < half; ++n) { // the segment's last Hop samples
                    to[2 * n * Ch + c]       = detail::fft_fir_out(f[half + n].re, k);
                    to[(2 * n + 1) * Ch + c] = detail::fft_fir_out(f[half + n].im, k);
                }
            }
            else {
                detail::fft_fir_product(f, m_design.data(), Hop + 1);
                const int e = inverse(plan, ws); // 2/N, so 2^-e, is in the spectrum
                check_audit(e == 1, check::invariant);
                for (std::size_t n = 0; n < half; ++n) { // the segment's last Hop samples
                    to[2 * n * Ch + c]       = f[half + n].re;
                    to[(2 * n + 1) * Ch + c] = f[half + n].im;
                }
            }
        }
    }

    design_type m_design;
};


template <typename S, std::size_t Ch, std::size_t Taps, std::size_t Hop = fft_fir_hop_for(Taps)>
using fft_fir_any = fft_fir<S, Ch, Taps, Hop, fir_phase::any>; ///< any FIR


CATENAE_END_FFT_NAMESPACE


template <typename S, std::size_t Ch, std::size_t Taps, std::size_t Hop, fir_phase Phase>
struct is_stage<fft_fir<S, Ch, Taps, Hop, Phase>> : std::true_type {};

/// An FFT FIR views its design's spectrum.
template <typename S, std::size_t Ch, std::size_t Taps, std::size_t Hop, fir_phase Phase>
struct holds_view<fft_fir<S, Ch, Taps, Hop, Phase>> : std::true_type {};


CATENAE_END_NAMESPACE

#endif // CATENAE_FFT_FIR_H
