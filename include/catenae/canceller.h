/// @file canceller.h
/// @brief `canceller`: an adaptive canceller of the paths from its references to its
/// microphones, a partitioned-block frequency-domain filter adapted by a Kalman filter or by
/// NLMS, in blocks.
///
/// Each block of `Block` frames, each reference's last two blocks go through the forward
/// transform into a ring of `Partitions` spectra; each microphone's estimate is the sum over the
/// references and partitions of a spectrum times its filter's, back to time, its second half; the
/// residual is the microphone less it. The filter then adapts by its core, its partitions held to
/// `Block` taps by the gradient constraint. The Kalman core (`kalman`) is the diagonal
/// frequency-domain Kalman filter (Enzner and Vary, "Frequency-domain adaptive Kalman filter for
/// acoustic echo control in hands-free telephones", Signal Processing 86, 2006): per bin and
/// partition a variance P, predicted by A^2 P + (1 - A^2) |W|^2, a gain P over the innovation's
/// power, and W moved by the gain times conj(U) E; with MuTap's near-end spectrum, transient floor,
/// novelty discount, decay prior and narrowband guard, and its chain's latch and rescues, which lift
/// P to its prior once when the path it learned is gone: once the explained ratio, the estimate's
/// power over the microphone's, has stayed above the design's for its hold, a rescue counts
/// receive-active blocks that explain more than the microphone holds, and a shadow of
/// `ShadowPartitions` partitions counts those it cancels better than the main filter. The NLMS core
/// (`nlms`) is the multidelay filter's normalized update (Soo and Pang, "Multidelay block frequency
/// domain adaptive filter", IEEE Trans. ASSP 38(2), 1990): W moved by a step over each bin's
/// regressor power, summed over the references and partitions and smoothed, plus an absolute and a
/// relative regularization; with the IPC (Gil-Cacho, van Waterschoot, Moonen and Jensen, IEEE/ACM
/// TASLP 22(12), 2014), the error's coherence with the references corrected for chance, which can
/// scale the step by its square and below a threshold holds the filter, and a transient gate that
/// holds a block whose error power is past a multiple of its smoothed power. MuTap's arithmetic,
/// carried at c6ce7a7 (NOTICE.md). The transforms are catenae's own; every per-bin loop and sum is
/// in the compiled core at contraction off, so on the own engines the output's bits are a function
/// of the input and the design, on every target in `float` and on every target whose `double`
/// arithmetic rounds correctly in `double`, MuTap's committed bits where it is MuTap's.
///
/// | Contract   |                                                                                                   |
/// |------------|---------------------------------------------------------------------------------------------------|
/// | Ports      | `port<S, Refs + Mics>` in; `port<S, Refs + 2 Mics>` out: the references, residuals, estimates     |
/// | Ratio      | 1:1, input group `Block`, up to `Block - 1` frames behind, never ahead, quantum `Block`           |
/// | Configured | a `canceller_design<S, Refs, Mics, Block, Core>`; `set_design()` between calls, from the next block |
/// | State      | the block so far, each reference's ring, each microphone's filter and its core's state: the        |
/// |            | variance, near-end spectrum, shadow and counters; or the smoothed powers and the IPC's spectra   |
/// | Workspace  | three frames of `Block + 1` bins, two blocks, and the transforms' scratch where the engine takes some
/// | | Latency    | nominal 0, no exact latency: a reference reaches its residual through taps 0 to P Block - 1       |
/// | Tail       | (Partitions + 1) Block - 1 frames, exact and practical, for a finite filter; no residue          |
/// | Readings   | `reading(state)`: per microphone the explained ratio, the uncertainty ratio or the IPC, the two  |
/// |            | powers, the latch, the rescues, the transient gate and whether a block went non-finite; the blocks |
/// | Path       | `path(state, workspace, mic, ref, out)`: one path's `Partitions Block` taps, between calls;        |
/// |            | checked at the boundary, `check::path_out_of_range`                                               |
/// | Refuses    | a block not a power of two from 16 to 2048, no partition, a shadow longer than the filter        |
/// | Formats    | float and double; at q31 its contract compiles and its arithmetic does not                        |
/// | Limits     | identification, a path's change, the IPC and the regularization's scale as measured; G.168's    |
/// |            | path change met without a suppressor; a flush adapts the filter; a non-finite one stays so      |
///
/// Its requirements, @reqref{CAT-CANCELLER-001} to @reqref{CAT-CANCELLER-027}, are in
/// `requirements/canceller.sdoc`, its limits @reqref{CAT-CANCELLER-012} to @reqref{CAT-CANCELLER-016}
/// and @reqref{CAT-CANCELLER-022} to @reqref{CAT-CANCELLER-027}.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_CANCELLER_H
#define CATENAE_CANCELLER_H

#include "catenae/canceller_design.h"
#include "catenae/detail/canceller_kernel.h"
#include "catenae/detail/made.h"
#include "catenae/fft.h"
#include "catenae/stage.h"

CATENAE_BEGIN_NAMESPACE


/// One microphone's reading. A core's own members are 0 or false under the other.
template <typename T>
struct canceller_microphone_reading {
    T             explained;    ///< the last block's estimate power over its microphone power
    T             uncertainty;  ///< Kalman: the variance's sum over its sum at reset
    T             ipc;          ///< NLMS: the IPC of the last block that adapted, in [0, 1]
    T             main_power;   ///< Kalman: the residual's block power, smoothed, where the shadow runs
    T             shadow_power; ///< Kalman: the shadow's, likewise
    std::uint32_t rescues;      ///< Kalman: the lifts so far
    bool          latched;      ///< Kalman: whether the latch has certified convergence
    bool          transient;    ///< NLMS: whether the transient gate held the last block that adapted
    bool          non_finite;   ///< whether a block's sum went non-finite since reset
};


/// What a canceller reports: each microphone's reading and the blocks processed.
template <typename T, std::size_t Mics>
struct canceller_reading {
    std::array<canceller_microphone_reading<T>, Mics> microphones; ///< in channel order
    std::uint64_t                                     blocks;      ///< processed since reset
};


namespace detail {

    /// One microphone's counters and powers.
    template <typename T>
    struct canceller_counters {
        T             explained;      ///< the last block's ratio
        T             main_power;     ///< the residual's smoothed block power
        T             shadow_power;   ///< the shadow's
        T             ipc;            ///< NLMS: the IPC
        T             weight;         ///< NLMS: the error spectrum's smoother's mass, 1 - a^n
        std::uint32_t converge_count; ///< blocks above the latch's ratio
        std::uint32_t drop_count;     ///< the drop rescue's count
        std::uint32_t shadow_count;   ///< the shadow rescue's
        std::uint32_t cooldown;       ///< blocks of cooldown left
        std::uint32_t rescues;        ///< lifts so far
        bool          latched;        ///< certified
        bool          non_finite;     ///< a block's sum went non-finite
        bool          transient;      ///< NLMS: the transient gate held the block
    };

    /// The shadows' filters, `Cells` partitions of `Bins` bins over the microphones and the
    /// references; none at 0.
    template <typename C, typename R, std::size_t Cells, std::size_t Bins>
    struct canceller_shadow {
        std::array<C, Cells * Bins> filter;   ///< W, microphone, reference, partition, bin
        std::array<R, Cells * Bins> variance; ///< P, likewise
    };

    template <typename C, typename R, std::size_t Bins>
    struct canceller_shadow<C, R, 0, Bins> {};

    CATENAE_BEGIN_FFT_NAMESPACE

    /// A canceller's workspace: three frames, two blocks, and the transforms' scratch where the
    /// engine takes some (a zero-length array is no plain member on every library).
    template <typename C, typename R, std::size_t Block, typename Scratch, std::size_t ScratchSize>
    struct canceller_workspace {
        std::array<C, Block + 1>         frame;       ///< a transform's, then the estimate's sum
        std::array<C, Block + 1>         error;       ///< the error block's spectrum, through the update
        std::array<R, Block + 1>         denominator; ///< each bin's innovation power
        std::array<R, Block>             estimate;    ///< the estimate block
        std::array<R, Block>             residual;    ///< the residual block
        std::array<Scratch, ScratchSize> scratch;     ///< the transforms' (`fft_scratch_size`)
    };

    template <typename C, typename R, std::size_t Block, typename Scratch>
    struct canceller_workspace<C, R, Block, Scratch, 0> {
        std::array<C, Block + 1> frame;       ///< a transform's, then the estimate's sum
        std::array<C, Block + 1> error;       ///< the error block's spectrum, through the update
        std::array<R, Block + 1> denominator; ///< each bin's innovation power
        std::array<R, Block>     estimate;    ///< the estimate block
        std::array<R, Block>     residual;    ///< the residual block
    };

    CATENAE_END_FFT_NAMESPACE

} // namespace detail


CATENAE_BEGIN_FFT_NAMESPACE


/// An adaptive canceller of the paths from `Refs` references to `Mics` microphones over a
/// filter of `Partitions` blocks of `Block` frames, by the Kalman core or by NLMS.
template <typename S, std::size_t Refs, std::size_t Mics, std::size_t Block, std::size_t Partitions,
          typename Core = kalman, typename Prewhitening = no_prewhitening, typename Guard = no_guard,
          std::size_t ShadowPartitions = (Partitions < 2 ? Partitions : 2)>
class canceller {
    static_assert(Refs >= 1 && Mics >= 1, "catenae: a canceller has a reference and a microphone at least");
    static_assert(Block >= 16 && Block <= 2048 && (Block & (Block - 1)) == 0,
                  "catenae: a canceller's block is a power of two from 16 to 2048, so that every back end "
                  "transforms 2 Block");
    static_assert(Partitions >= 1, "catenae: a canceller's filter has a partition at least");
    static_assert(ShadowPartitions <= Partitions, "catenae: a canceller's shadow has at most its partitions");

  public:
    using input_port   = port<S, Refs + Mics>;     ///< refs, then mics
    using output_port  = port<S, Refs + 2 * Mics>; ///< refs, residuals, estimates
    using design_type  = canceller_design<S, Refs, Mics, Block, Core, Prewhitening, Guard>; ///< what it runs
    using spec_type    = typename design_type::spec_type;                                   ///< what make() takes
    using real         = detail::canceller_real_t<S>;                                       ///< its arithmetic
    using reading_type = canceller_reading<real, Mics>;                                     ///< what it reports

  private:
    using value_type   = storage_t<S>;
    using complex_type = complex<real>;

    static constexpr std::size_t k_in      = Refs + Mics;       // channels in
    static constexpr std::size_t k_out     = Refs + 2 * Mics;   // channels out
    static constexpr std::size_t k_bins    = Block + 1;         // a spectrum's
    static constexpr std::size_t k_half    = Block / 2;         // a frame's complex values per block
    static constexpr std::size_t k_cells   = Refs * Partitions; // a microphone's filter's partitions
    static constexpr std::size_t k_shadows = Refs * ShadowPartitions;
    static constexpr std::size_t k_scratch = fft_scratch_size<real>(2 * Block);
    static constexpr bool        k_kalman  = std::is_same<Core, kalman>::value; // else NLMS

    // What each core keeps, none of the other's: an array it does not use holds one value, since a
    // zero-length array is no plain member on every library (the shadow's struct has none at 0).
    static constexpr std::size_t k_variance     = k_kalman ? Mics * k_cells * k_bins : 1;
    static constexpr std::size_t k_novelty      = k_kalman ? Refs * k_bins : 1;
    static constexpr std::size_t k_shadow_cells = k_kalman ? Mics * k_shadows : 0;
    static constexpr std::size_t k_shadow_noise = k_kalman && ShadowPartitions > 0 ? Mics* k_bins : 1;
    static constexpr std::size_t k_power        = k_kalman ? 1 : k_bins;
    static constexpr std::size_t k_spectra      = k_kalman ? 1 : k_cells * k_bins;
    static constexpr std::size_t k_cross        = k_kalman ? 1 : Mics * k_cells * k_bins;

  public:
    static constexpr ratio       rate_ratio{1, 1};                                        ///< 1:1
    static constexpr std::size_t input_group = Block;                                     ///< a block
    static constexpr ratio       max_shortfall{static_cast<std::uint32_t>(Block - 1), 1}; ///< waiting
    static constexpr ratio       max_lead{0, 1};                                          ///< never ahead
    static constexpr std::size_t output_quantum    = Block;                               ///< a block whole
    static constexpr bool        is_in_place       = false;                               ///< it bursts
    static constexpr bool        has_exact_latency = false;                               ///< a path of any phase
    static constexpr ratio       exact_latency{0, 1};                                     ///< none stated

    /// What one instance remembers.
    struct state {
        std::array<value_type, k_in * Block>              held;     ///< this block's frames so far, interleaved
        std::array<real, Refs * Block>                    previous; ///< each reference's last block
        std::array<complex_type, k_cells * k_bins>        ring;     ///< each reference's spectra, by slot
        std::array<complex_type, Mics * k_cells * k_bins> filter;   ///< W: microphone, reference, partition, bin
        std::array<real, k_variance>                      variance; ///< Kalman: P, likewise
        std::array<real, Mics * k_bins>     noise; ///< each microphone's near-end spectrum, or NLMS's error spectrum
        std::array<complex_type, k_novelty> coherence; ///< Kalman: the discount's numerator
        std::array<real, k_novelty>         magnitude; ///< its denominator
        std::array<real, k_novelty>         discount;  ///< this block's discount
        detail::canceller_shadow<complex_type, real, k_shadow_cells, k_bins>
                                          shadow;       ///< Kalman: the comparator's filters
        std::array<real, k_shadow_noise>  shadow_noise; ///< their near-end spectra
        std::array<real, k_power>         power;        ///< NLMS: each bin's regressor power, smoothed
        std::array<real, k_spectra>       spectra;      ///< NLMS: each reference's and lag's |U|^2, smoothed
        std::array<complex_type, k_cross> cross;        ///< NLMS: each microphone's conj(U) E, likewise
        std::array<detail::canceller_counters<real>, Mics> counters;   ///< each microphone's latch and rescues
        real                                               floor;      ///< the receive tracker's floor
        real                                               prior_sum;  ///< a microphone's variance summed at reset
        std::uint64_t                                      blocks;     ///< processed since reset
        std::uint32_t                                      count;      ///< frames in `held`, below Block
        std::uint32_t                                      head;       ///< the ring's newest slot
        std::uint32_t                                      narrowband; ///< the narrowband guard's count
    };

    /// What a call needs.
    using workspace =
        detail::canceller_workspace<complex_type, real, Block, typename fft_plan<real>::scratch_type, k_scratch>;

    /// A canceller running `design`.
    explicit constexpr canceller(const design_type& design) noexcept
    : m_design(design) {}

    /// The canceller of `design_type::make(spec)`, or its status. Outside the audio path.
    static expected<canceller, status> make(const spec_type& spec) noexcept {
        return detail::made<canceller>(design_type::make(spec));
    }

    /// The design it runs.
    constexpr const design_type& design() const noexcept {
        return m_design;
    }

    /// A new design, applied from the next block. Between calls only; it cannot fail.
    constexpr void set_design(const design_type& design) noexcept {
        m_design = design;
    }

    /// Everything to its start: filters at 0, each variance at the design's prior or each
    /// smoothed spectrum at 0, nothing gathered, no latch.
    void reset(state& st) const noexcept {
        static_assert(!format_traits<S>::is_fixed_point, "catenae: a canceller's arithmetic is float or double");
        // Member by member, so that no temporary of the state's size is made on the stack.
        std::fill(st.held.begin(), st.held.end(), value_type{});
        std::fill(st.previous.begin(), st.previous.end(), real(0));
        std::fill(st.ring.begin(), st.ring.end(), complex_type{real(0), real(0)});
        std::fill(st.filter.begin(), st.filter.end(), complex_type{real(0), real(0)});
        std::fill(st.noise.begin(), st.noise.end(), real(0));
        std::fill(st.coherence.begin(), st.coherence.end(), complex_type{real(0), real(0)});
        std::fill(st.magnitude.begin(), st.magnitude.end(), real(0));
        std::fill(st.discount.begin(), st.discount.end(), real(1));
        std::fill(st.shadow_noise.begin(), st.shadow_noise.end(), real(0));
        std::fill(st.power.begin(), st.power.end(), real(0));
        std::fill(st.spectra.begin(), st.spectra.end(), real(0));
        std::fill(st.cross.begin(), st.cross.end(), complex_type{real(0), real(0)});
        std::fill(st.counters.begin(), st.counters.end(), detail::canceller_counters<real>{});
        st.floor      = real(0);
        st.prior_sum  = real(0);
        st.blocks     = 0;
        st.count      = 0;
        st.head       = static_cast<std::uint32_t>(Partitions - 1);
        st.narrowband = 0;
        if constexpr (k_kalman) {
            const canceller_numbers<real>& n = m_design.numbers();
            for (std::size_t m = 0; m < Mics; ++m) {
                detail::canceller_reset_variance(st.variance.data() + m * k_cells * k_bins, Refs, Partitions, k_bins,
                                                 n.initial_uncertainty, n.uncertainty_decay);
            }
            st.prior_sum = detail::canceller_sum(st.variance.data(), k_cells * k_bins);
            if constexpr (ShadowPartitions > 0) {
                std::fill(st.shadow.filter.begin(), st.shadow.filter.end(), complex_type{real(0), real(0)});
                for (std::size_t m = 0; m < Mics; ++m) {
                    detail::canceller_reset_variance(st.shadow.variance.data() + m * k_shadows * k_bins, Refs,
                                                     ShadowPartitions, k_bins, n.initial_uncertainty,
                                                     n.uncertainty_decay);
                }
            }
        }
    }

    /// The frames into the block; each block, when its last frame arrives, out whole.
    std::size_t run(state& st, workspace& ws, span<const value_type> in, span<value_type> out) const noexcept {
        static_assert(!format_traits<S>::is_fixed_point, "catenae: a canceller's arithmetic is float or double");
        const std::size_t frames = in.size() / k_in;
        if constexpr (detail::k_audit_level) {
            detail::check_audit(st.count < Block, check::invariant);
            detail::check_audit(out.size() >= outputs_for(st, frames) * k_out, check::index_out_of_range);
        }
        const value_type* from    = in.data();
        value_type* const to      = out.data();
        std::size_t       count   = st.count;
        std::size_t       left    = frames;
        std::size_t       written = 0;
        while (left > 0) {
            const std::size_t take = std::min(left, Block - count);
            std::copy(from, from + take * k_in, st.held.data() + count * k_in);
            from += take * k_in;
            left -= take;
            count += take;
            if (count == Block) {
                block(st, ws, to + written * k_out);
                written += Block;
                count = 0;
            }
        }
        st.count = narrow<std::uint32_t>(count);
        return written;
    }

    /// Whole blocks: what the frames so far and n more complete.
    static constexpr std::size_t outputs_for(const state& st, std::size_t n) noexcept {
        return (st.count + n) / Block * Block;
    }

    /// The frames that complete enough blocks for k.
    static constexpr std::size_t frames_needed(const state& st, std::size_t k) noexcept {
        return k == 0 ? 0 : (k + Block - 1) / Block * Block - st.count;
    }

    /// From any state: up to Block - 1 frames gathered, then n.
    static constexpr std::size_t max_outputs_for(std::size_t n) noexcept {
        return (Block - 1 + n) / Block * Block;
    }

    /// From rest, a block is written when its last frame arrives.
    static constexpr std::size_t outputs_from_rest(std::size_t n) noexcept {
        return n / Block * Block;
    }

    /// `{0, Partitions Block - 1}`: a microphone reaches its residual at once, a reference
    /// through the filter's taps.
    stage_latency latency() const noexcept {
        return {0.0f, static_cast<float>(Partitions * Block - 1)};
    }

    /// (Partitions + 1) Block - 1: the last block whose ring holds a frame written, for a
    /// finite filter.
    std::size_t tail_frames() const noexcept {
        return (Partitions + 1) * Block - 1;
    }

    /// The same, as exact.
    std::size_t practical_tail_frames() const noexcept {
        return (Partitions + 1) * Block - 1;
    }

    /// None: a finite filter over a ring of zeros estimates zeros.
    float flush_residue() const noexcept {
        return 0.0f;
    }

    /// Each microphone's reading and the blocks processed: between calls, or from a copy.
    static reading_type reading(const state& st) noexcept {
        reading_type r{};
        for (std::size_t m = 0; m < Mics; ++m) {
            const detail::canceller_counters<real>& c = st.counters[m];
            canceller_microphone_reading<real>&     o = r.microphones[m];
            o.explained                               = c.explained;
            if constexpr (k_kalman) {
                o.uncertainty =
                    detail::canceller_sum(st.variance.data() + m * k_cells * k_bins, k_cells * k_bins) / st.prior_sum;
            }
            o.ipc          = c.ipc;
            o.transient    = c.transient;
            o.main_power   = c.main_power;
            o.shadow_power = c.shadow_power;
            o.rescues      = c.rescues;
            o.latched      = c.latched;
            o.non_finite   = c.non_finite;
        }
        r.blocks = st.blocks;
        return r;
    }

    /// The taps of the path from reference `ref` to microphone `mic`, `Partitions Block` of them
    /// into `out`, by an inverse transform of each partition in the workspace's frame. Between
    /// calls. A microphone or a reference it does not have, or an output of any other length,
    /// fails `check::path_out_of_range`.
    static void path(const state& st, workspace& ws, std::size_t mic, std::size_t ref, span<value_type> out) noexcept {
        static_assert(!format_traits<S>::is_fixed_point, "catenae: a canceller's arithmetic is float or double");
        detail::check_always(mic < Mics && ref < Refs && out.size() == Partitions * Block, check::path_out_of_range);
        for (std::size_t p = 0; p < Partitions; ++p) {
            const complex_type* w = st.filter.data() + ((mic * Refs + ref) * Partitions + p) * k_bins;
            std::copy(w, w + k_bins, ws.frame.data());
            inverse(ws);
            for (std::size_t n = 0; n < k_half; ++n) { // the first half: the partition's taps
                out[p * Block + 2 * n]     = ws.frame[n].re;
                out[p * Block + 2 * n + 1] = ws.frame[n].im;
            }
        }
    }

  private:
    /// 2/N, MuTap's transform's inverse scale, an exact power of two.
    static constexpr real k_scale = real(2) / real(2 * Block);

    /// The forward over the frame, its bins then held as MuTap's: conjugated, DC and Nyquist
    /// real.
    static void forward(complex_type* frame, workspace& ws) noexcept {
        constexpr auto                   plan = fft_plan<real>::template of<2 * Block>();
        const span<complex_type, k_bins> bins(frame, k_bins);
        if constexpr (k_scratch > 0) {
            plan.forward(bins, span<typename fft_plan<real>::scratch_type, k_scratch>(ws.scratch));
        }
        else {
            static_cast<void>(ws);
            plan.forward(bins);
        }
        frame[0].im     = real(0);
        frame[Block].im = real(0);
        for (std::size_t k = 1; k < Block; ++k) {
            frame[k].im = -frame[k].im;
        }
    }

    /// The inverse of the workspace's frame, held as MuTap's, to its N samples times 2/N.
    static void inverse(workspace& ws) noexcept {
        constexpr auto plan  = fft_plan<real>::template of<2 * Block>();
        complex_type*  frame = ws.frame.data();
        frame[0].im          = real(0);
        frame[Block].im      = real(0);
        for (std::size_t k = 1; k < Block; ++k) {
            frame[k].im = -frame[k].im;
        }
        int e = 0;
        if constexpr (k_scratch > 0) {
            e = plan.inverse(ws.frame, ws.scratch);
        }
        else {
            e = plan.inverse(ws.frame);
        }
        detail::check_audit(e == 1, check::invariant);
        static_cast<void>(e);
        for (std::size_t n = 0; n < Block; ++n) {
            frame[n].re *= k_scale;
            frame[n].im *= k_scale;
        }
    }

    /// The ring's slot of partition p, the newest being p = 0.
    static std::size_t slot(const state& st, std::size_t p) noexcept {
        return (st.head + Partitions - p) % Partitions;
    }

    /// Microphone `mic`'s estimate by a filter of `Parts` partitions per reference over the ring,
    /// and its residual, into the workspace.
    template <std::size_t Parts>
    static void estimate(const state& st, workspace& ws, const complex_type* w, std::size_t mic) noexcept {
        complex_type* const f = ws.frame.data();
        std::fill(f, f + k_bins, complex_type{real(0), real(0)});
        for (std::size_t r = 0; r < Refs; ++r) {
            for (std::size_t p = 0; p < Parts; ++p) {
                detail::canceller_mac(f, st.ring.data() + (r * Partitions + slot(st, p)) * k_bins,
                                      w + (r * Parts + p) * k_bins, Block);
            }
        }
        inverse(ws);
        const value_type* desired = st.held.data() + Refs + mic;
        for (std::size_t i = 0; i < k_half; ++i) { // the second half: the estimate
            ws.estimate[2 * i]     = f[k_half + i].re;
            ws.estimate[2 * i + 1] = f[k_half + i].im;
        }
        for (std::size_t i = 0; i < Block; ++i) {
            ws.residual[i] = desired[i * k_in] - ws.estimate[i];
        }
    }

    /// The residual's error block, Block zeros and then it, into the workspace's error spectrum.
    static void error_spectrum(workspace& ws) noexcept {
        complex_type* const e = ws.error.data();
        for (std::size_t i = 0; i < k_half; ++i) {
            e[i]          = complex_type{real(0), real(0)};
            e[k_half + i] = complex_type{ws.residual[2 * i], ws.residual[2 * i + 1]};
        }
        e[Block] = complex_type{real(0), real(0)};
        forward(e, ws);
    }

    /// The gradient constraint on one partition: back to time through the workspace's frame, its
    /// second half to zero, and forward again.
    static void constrain(workspace& ws, complex_type* wp) noexcept {
        complex_type* const f = ws.frame.data();
        std::copy(wp, wp + k_bins, f);
        inverse(ws);
        for (std::size_t i = k_half; i < Block; ++i) { // the second half to zero
            f[i] = complex_type{real(0), real(0)};
        }
        f[Block] = complex_type{real(0), real(0)};
        forward(f, ws);
        std::copy(f, f + k_bins, wp);
    }

    /// One Kalman filter of `Parts` partitions per reference over the ring: the estimate, the
    /// residual, and, where it adapts, its update. @return the error spectrum's DC, or the
    /// residual's power where it does not adapt, for the non-finite test.
    template <std::size_t Parts>
    real filter_block(state& st, workspace& ws, complex_type* w, real* variance, real* noise, real transition,
                      std::size_t mic, bool adapting, bool discounted) const noexcept {
        const canceller_numbers<real>& n = m_design.numbers();
        estimate<Parts>(st, ws, w, mic);
        if (!adapting) {
            return detail::canceller_energy(ws.residual.data(), Block);
        }
        error_spectrum(ws);
        const complex_type* const e  = ws.error.data();
        const real                a2 = transition * transition;
        const real                q  = real(1) - a2;
        detail::canceller_floor(ws.denominator.data(), noise, e, Block, n);
        for (std::size_t r = 0; r < Refs; ++r) {
            for (std::size_t p = 0; p < Parts; ++p) {
                detail::canceller_predict(variance + (r * Parts + p) * k_bins, ws.denominator.data(),
                                          st.ring.data() + (r * Partitions + slot(st, p)) * k_bins,
                                          w + (r * Parts + p) * k_bins, Block, a2, q);
            }
        }
        const real* discount = discounted ? st.discount.data() : nullptr;
        for (std::size_t r = 0; r < Refs; ++r) {
            for (std::size_t p = 0; p < Parts; ++p) {
                complex_type* const wp = w + (r * Parts + p) * k_bins;
                detail::canceller_correct(wp, variance + (r * Parts + p) * k_bins, ws.denominator.data(),
                                          st.ring.data() + (r * Partitions + slot(st, p)) * k_bins, e, discount, Block);
                if (n.constrained) {
                    constrain(ws, wp);
                }
            }
        }
        detail::canceller_smooth_noise(noise, e, Block, n.noise_smoothing);
        return e[0].re;
    }

    /// The NLMS core's statistics of the references, before the microphones: each bin's
    /// regressor power, summed over the ring's slots in their order and smoothed, and each lag's
    /// auto-spectrum. @return the regressor power's mean over the bins.
    real regressors(state& st, workspace& ws) const noexcept {
        const canceller_numbers<real, nlms>& n    = m_design.numbers();
        real* const                          norm = ws.denominator.data();
        std::fill(norm, norm + k_bins, real(0));
        for (std::size_t cell = 0; cell < k_cells; ++cell) { // each reference's slots, in the ring's order
            detail::canceller_nlms_norm(norm, st.ring.data() + cell * k_bins, Block);
        }
        const real mean = detail::canceller_nlms_power(st.power.data(), norm, Block, n.power_smoothing);
        for (std::size_t r = 0; r < Refs; ++r) {
            for (std::size_t p = 0; p < Partitions; ++p) {
                detail::canceller_nlms_auto(st.spectra.data() + (r * Partitions + p) * k_bins,
                                            st.ring.data() + (r * Partitions + slot(st, p)) * k_bins, Block,
                                            n.ipc_smoothing);
            }
        }
        return mean;
    }

    /// Microphone m's NLMS filter: the estimate, the residual, and, where it adapts, the
    /// transient gate, the IPC and, unless either holds it, the update. @return the error
    /// spectrum's DC, or the residual's power where it does not adapt, for the non-finite test.
    real nlms_block(state& st, workspace& ws, std::size_t m, bool adapting, real mean) const noexcept {
        const canceller_numbers<real, nlms>& n = m_design.numbers();
        detail::canceller_counters<real>&    c = st.counters[m];
        complex_type* const                  w = st.filter.data() + m * k_cells * k_bins;
        estimate<Partitions>(st, ws, w, m);
        if (!adapting) {
            return detail::canceller_energy(ws.residual.data(), Block);
        }
        error_spectrum(ws);
        const complex_type* const e        = ws.error.data();
        real* const               smoothed = st.noise.data() + m * k_bins;
        c.transient =
            detail::canceller_nlms_transient(smoothed, c.weight, e, Block, n.ipc_smoothing, n.transient_freeze_ratio);
        real explained = real(0);
        for (std::size_t r = 0; r < Refs; ++r) {
            for (std::size_t p = 0; p < Partitions; ++p) {
                detail::canceller_nlms_cross(st.cross.data() + (m * k_cells + r * Partitions + p) * k_bins,
                                             st.spectra.data() + (r * Partitions + p) * k_bins,
                                             st.ring.data() + (r * Partitions + slot(st, p)) * k_bins, e, Block,
                                             n.ipc_smoothing, explained);
            }
        }
        c.ipc = detail::canceller_nlms_ipc(explained, smoothed, Block, c.weight, n.ipc_smoothing, k_cells);
        if (c.transient || c.ipc < n.ipc_freeze_threshold) { // the statistics went on; the filter holds
            return e[0].re;
        }
        detail::canceller_nlms_factor(ws.denominator.data(), st.power.data(), Block, n, c.ipc, mean);
        for (std::size_t r = 0; r < Refs; ++r) {
            for (std::size_t p = 0; p < Partitions; ++p) {
                complex_type* const wp = w + (r * Partitions + p) * k_bins;
                detail::canceller_nlms_update(wp, ws.denominator.data(),
                                              st.ring.data() + (r * Partitions + slot(st, p)) * k_bins, e, Block);
                if (n.constrained) {
                    constrain(ws, wp);
                }
            }
        }
        return e[0].re;
    }

    /// The block just completed: the references into the ring, then each microphone.
    void block(state& st, workspace& ws, value_type* to) const noexcept {
        st.head    = static_cast<std::uint32_t>((st.head + 1) % Partitions);
        real power = real(0);
        for (std::size_t r = 0; r < Refs; ++r) { // the segment: the block before and this one
            real* const         before = st.previous.data() + r * Block;
            complex_type* const u      = st.ring.data() + (r * Partitions + st.head) * k_bins;
            const value_type*   now    = st.held.data() + r;
            for (std::size_t i = 0; i < k_half; ++i) {
                u[i]          = complex_type{before[2 * i], before[2 * i + 1]};
                u[k_half + i] = complex_type{now[2 * i * k_in], now[(2 * i + 1) * k_in]};
            }
            u[Block] = complex_type{real(0), real(0)};
            for (std::size_t i = 0; i < Block; ++i) {
                before[i] = now[i * k_in];
            }
            forward(u, ws);
            if constexpr (k_kalman) {
                power += detail::canceller_energy(before, Block);
            }
        }
        if constexpr (k_kalman) {
            kalman_microphones(st, ws, power, to);
        }
        else {
            const canceller_numbers<real, nlms>& n    = m_design.numbers();
            const real                           mean = n.adapt ? regressors(st, ws) : real(0);
            for (std::size_t m = 0; m < Mics; ++m) {
                microphone(st, ws, m, !n.adapt, false, mean, to);
            }
        }
        ++st.blocks;
    }

    /// The Kalman core's block after the ring: the novelty discount, the narrowband guard and the
    /// receive tracker, then each microphone.
    void kalman_microphones(state& st, workspace& ws, real power, value_type* to) const noexcept {
        const canceller_numbers<real>& n = m_design.numbers();
        // The novelty discount and the narrowband guard read the one reference (the design
        // refuses either at more than one).
        const complex_type* newest = st.ring.data() + st.head * k_bins;
        if (Partitions >= 2 && n.novelty_smoothing > real(0)) {
            detail::canceller_novelty(newest, st.ring.data() + slot(st, 1) * k_bins, st.coherence.data(),
                                      st.magnitude.data(), st.discount.data(), Block, n);
        }
        bool frozen = !n.adapt;
        if (n.adapt && n.narrowband_guard > real(0)) {
            if (detail::canceller_concentrated(newest, Block, n.narrowband_guard, n.regularization)) {
                if (st.narrowband < n.narrowband_hold) {
                    ++st.narrowband;
                }
            }
            else {
                st.narrowband /= 2;
            }
            frozen = st.narrowband >= n.narrowband_hold;
        }
        const bool active = detail::canceller_receive(st.floor, power, n.activity_ratio);
        for (std::size_t m = 0; m < Mics; ++m) {
            microphone(st, ws, m, frozen, active, real(0), to);
        }
    }

    /// One microphone's block: its filter, its outputs, and the Kalman core's shadow, latch and
    /// rescues.
    void microphone(state& st, workspace& ws, std::size_t m, bool frozen, bool active, real mean,
                    value_type* to) const noexcept {
        detail::canceller_counters<real>& c      = st.counters[m];
        real                              tested = real(0);
        if constexpr (k_kalman) {
            const canceller_numbers<real>& n = m_design.numbers();
            static_cast<void>(mean);
            tested =
                filter_block<Partitions>(st, ws, st.filter.data() + m * k_cells * k_bins,
                                         st.variance.data() + m * k_cells * k_bins, st.noise.data() + m * k_bins,
                                         n.transition, m, !frozen, Partitions >= 2 && n.novelty_smoothing > real(0));
        }
        else {
            tested = nlms_block(st, ws, m, !frozen, mean);
        }
        c.non_finite = c.non_finite || !detail::canceller_finite(tested);
        write_frames(st, ws, m, to);
        const real estimated  = detail::canceller_energy(ws.estimate.data(), Block);
        const real microphone = detail::canceller_energy_strided(st.held.data() + Refs + m, Block, k_in);
        c.explained           = detail::canceller_explained(estimated, microphone);
        if constexpr (k_kalman) {
            rescue(st, ws, m, frozen, active);
        }
        else {
            static_cast<void>(active);
        }
    }

    /// The Kalman core's shadow, latch and rescues of microphone m, after its block.
    void rescue(state& st, workspace& ws, std::size_t m, bool frozen, bool active) const noexcept {
        const canceller_numbers<real>&    n          = m_design.numbers();
        detail::canceller_counters<real>& c          = st.counters[m];
        const bool                        shadowed   = ShadowPartitions > 0 && n.rescue_drop_ratio > real(0);
        real                              main_power = real(0);
        if (shadowed) {
            main_power = detail::canceller_energy(ws.residual.data(), Block);
            shadow_block(st, ws, m, frozen);
        }
        // The latch, then the drop rescue, then the shadow rescue, as MuTap's chain orders them.
        latch(c);
        drop_rescue(st, m, active);
        if (shadowed) {
            shadow_rescue(st, ws, m, main_power, active);
        }
    }

    /// Microphone m's residual and estimate into the block's frames, and the references with the
    /// first microphone.
    static void write_frames(const state& st, const workspace& ws, std::size_t m, value_type* to) noexcept {
        for (std::size_t i = 0; i < Block; ++i) {
            value_type* const frame = to + i * k_out;
            if (m == 0) {
                for (std::size_t r = 0; r < Refs; ++r) {
                    frame[r] = st.held[i * k_in + r];
                }
            }
            frame[Refs + m]        = ws.residual[i];
            frame[Refs + Mics + m] = ws.estimate[i];
        }
    }

    /// The latch: set once the explained ratio has stood above its threshold for its count.
    void latch(detail::canceller_counters<real>& c) const noexcept {
        const canceller_numbers<real>& n = m_design.numbers();
        if (c.latched) {
            return;
        }
        if (c.explained > n.converge_ratio) {
            if (++c.converge_count >= n.converge_hold) {
                c.latched = true;
            }
        }
        else {
            c.converge_count = 0;
        }
    }

    /// The drop rescue of a latched filter: a lift once the explained ratio has stood below the
    /// drop's threshold for its count of receive-active blocks, then the cooldown.
    void drop_rescue(state& st, std::size_t m, bool active) const noexcept {
        const canceller_numbers<real>&    n = m_design.numbers();
        detail::canceller_counters<real>& c = st.counters[m];
        if (!(n.rescue_drop_ratio > real(0)) || !c.latched) {
            return;
        }
        if (c.cooldown > 0) {
            --c.cooldown;
            c.drop_count = 0;
        }
        else if (active) {
            if (c.explained <= real(1) / n.rescue_drop_ratio) {
                c.drop_count /= 2;
            }
            else if (++c.drop_count >= n.rescue_hold) {
                lift(st, m);
                c.drop_count = 0;
                c.cooldown   = n.rescue_cooldown;
            }
        }
    }

    /// The shadow rescue: both residuals' powers smoothed, and a lift once the shadow's has stood
    /// below the main filter's by its ratio for its count of receive-active blocks.
    void shadow_rescue(state& st, const workspace& ws, std::size_t m, real main_power, bool active) const noexcept {
        const canceller_numbers<real>&    n            = m_design.numbers();
        detail::canceller_counters<real>& c            = st.counters[m];
        const real                        shadow_power = detail::canceller_energy(ws.residual.data(), Block);
        detail::canceller_smooth_power(c.main_power, main_power, n.noise_smoothing);
        detail::canceller_smooth_power(c.shadow_power, shadow_power, n.noise_smoothing);
        if (!c.latched || c.cooldown != 0 || !active) {
            return;
        }
        if (!detail::canceller_shadow_wins(c.main_power, c.shadow_power, n.shadow_ratio, n.regularization)) {
            c.shadow_count /= 2;
        }
        else if (++c.shadow_count >= n.shadow_hold) {
            lift(st, m);
            c.shadow_count = 0;
            c.drop_count   = 0;
            c.cooldown     = n.rescue_cooldown;
        }
    }

    /// The shadow of microphone m over the newest `ShadowPartitions` slots of the ring: its
    /// residual into the workspace.
    void shadow_block(state& st, workspace& ws, std::size_t m, bool frozen) const noexcept {
        if constexpr (ShadowPartitions > 0) {
            const canceller_numbers<real>& n = m_design.numbers();
            static_cast<void>(filter_block<ShadowPartitions>(
                st, ws, st.shadow.filter.data() + m * k_shadows * k_bins,
                st.shadow.variance.data() + m * k_shadows * k_bins, st.shadow_noise.data() + m * k_bins,
                n.shadow_transition, m, !frozen, ShadowPartitions >= 2 && n.novelty_smoothing > real(0)));
        }
        else {
            static_cast<void>(st);
            static_cast<void>(ws);
            static_cast<void>(m);
            static_cast<void>(frozen);
        }
    }

    /// The uncertainty lift of microphone m's filter, and its count.
    void lift(state& st, std::size_t m) const noexcept {
        const canceller_numbers<real>& n = m_design.numbers();
        detail::canceller_reinflate(st.variance.data() + m * k_cells * k_bins, Refs, Partitions, k_bins,
                                    n.initial_uncertainty, n.uncertainty_decay);
        ++st.counters[m].rescues;
    }

    design_type m_design;
};


CATENAE_END_FFT_NAMESPACE


template <typename S, std::size_t Refs, std::size_t Mics, std::size_t Block, std::size_t Partitions, typename Core,
          typename Prewhitening, typename Guard, std::size_t ShadowPartitions>
struct is_stage<canceller<S, Refs, Mics, Block, Partitions, Core, Prewhitening, Guard, ShadowPartitions>>
: std::true_type {};


CATENAE_END_NAMESPACE

#endif // CATENAE_CANCELLER_H
