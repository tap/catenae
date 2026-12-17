/// @file canceller.h
/// @brief `canceller`: an adaptive canceller of the paths from its references to its
/// microphones, a partitioned-block frequency-domain filter adapted by a Kalman filter, over two
/// references coupled or not, or by NLMS, behind a prewhitening or none, with a howl guard or none,
/// a hop at a time.
///
/// Each hop of `Hop` frames, each reference's last two hops go through the forward
/// transform into a ring of `Partitions` spectra; each microphone's estimate is the sum over the
/// references and partitions of a spectrum times its filter's, back to time, its second half; the
/// residual is the microphone less it. The filter then adapts by its core, its partitions held to
/// `Hop` taps by the gradient constraint. The Kalman core (`kalman`) is the diagonal
/// frequency-domain Kalman filter (Enzner and Vary, Signal Processing 86(6), 2006): per bin and
/// partition a variance P, predicted by A^2 P + (1 - A^2) |W|^2, a gain P over the innovation's
/// power, and W moved by the gain times conj(U) E; with MuTap's near-end spectrum, transient floor,
/// novelty discount, decay prior and narrowband guard, and its chain's latch and rescues, which
/// lift P to its prior once when the path it learned is gone (the explained ratio held above the
/// design's, then receive-active hops that explain more than the microphone holds, or a shadow
/// of `ShadowPartitions` partitions that cancels better). Over several references each reference's
/// discount is its own, and the guard reads their power summed bin by bin and holds them all. The
/// coupled core (`coupled_kalman`, of two references at most) is the Kalman core with each partition
/// and bin's covariance between the two references' values (Zhu, Yang, Li and Shang, Interspeech
/// 2021, after Malik and Enzner), predicted by A^2, in the innovation's power, the gains and the
/// downdate, which the references' least discount scales; a covariance past its variances' product
/// is scaled to it and a power below its floor held at it. At one reference it is the Kalman core. The
/// NLMS core (`nlms`) is the multidelay filter's normalized update (Soo and Pang, IEEE Trans. ASSP
/// 38(2), 1990), with the IPC (Gil-Cacho, van Waterschoot, Moonen and Jensen, IEEE/ACM TASLP 22(12),
/// 2014), which can scale the step by its square and below a threshold holds the filter, and a
/// transient gate. A prewhitening (Rombouts, van Waterschoot and Moonen's PEM-AFROW, J. AES 55(11),
/// 2007) fits each microphone a model of its residual's last window by linear prediction, each hop
/// it adapts:
/// `lpc_prewhitening`; `speech_prewhitening`, with a pitch tap; or `warped_prewhitening`, over
/// allpass sections (Harma and others, J. AES 48(11), 2000). The core adapts on the pair whitened
/// by it; the cancellation is the raw pair's. A howl guard (`howl_guard.h`, the Kalman core's alone)
/// reads each microphone's residual, A' and the ratio D of its residual's smoothed power to a
/// default shadow's adapted on the same pair, and scales the residual by its gain; its three events
/// are the canceller's. MuTap's arithmetic, carried at c6ce7a7 (NOTICE.md).
/// Every per-bin loop and sum is in the compiled core at contraction off, so on the own engines
/// the output's bits are a function of the input and the design, in `float` on every target and
/// in `double` where its arithmetic rounds correctly, MuTap's where it is MuTap's.
///
/// | Contract   |                                                                                                   |
/// |------------|---------------------------------------------------------------------------------------------------|
/// | Ports      | `port<S, Refs + Mics>` in; `port<S, Refs + 2 Mics>` out: the references, residuals, estimates     |
/// | Ratio      | 1:1, input group `Hop`, up to `Hop - 1` frames behind, never ahead, quantum `Hop`                 |
/// | Configured | a `canceller_design<S, Refs, Mics, Hop, Core, Prewhitening, Guard>`; `set_design()` between calls |
/// | Size       | at most 512 bytes; with a guard, whose policy, thresholds and detector its design holds, exempt   |
/// | State      | the hop so far, each reference's ring, each microphone's filter and its core's state, the coupled |
/// |            | core's with its covariances; with a prewhitening each microphone's ring of whitened spectra, its  |
/// |            | residual's window, its histories; with a guard its shadow, its detectors, modes, gains and        |
/// |            | soundcheck                                                                                        |
/// | Workspace  | three frames of `Hop + 1` bins, two hops, the transforms' scratch, the model's fit                |
/// | Latency    | nominal 0, no exact latency: a reference reaches its residual through taps 0 to P Hop - 1         |
/// | Tail       | (Partitions + 1) Hop - 1 frames, exact and practical, for a finite filter; no residue             |
/// | Readings   | `reading(state)`: per microphone the explained ratio, the uncertainty ratio or the IPC, the two   |
/// |            | powers, the latch, the rescues, the transient gate, whether a hop went non-finite and the         |
/// |            | guard's; the hops; `bus_gain(state)`, the guard's last hop's                                      |
/// | Events     | with a guard: `clear`, `begin_soundcheck`, `end_soundcheck`, between calls, from the next hop     |
/// | Path       | `path(state, workspace, mic, ref, out)`: one path's `Partitions Hop` taps, between calls;         |
/// |            | checked at the boundary, `check::path_out_of_range`                                               |
/// | Refuses    | a hop not a power of two from 16 to 2048, no partition, a shadow longer than the filter,          |
/// |            | a prewhitening of another format or whose window holds less than two hops, a guard without        |
/// |            | `kalman` or a shadow, `coupled_kalman` over three references                                      |
/// | Formats    | float and double; at q31 its contract compiles and its arithmetic does not                        |
/// | Limits     | identification, a path's change, the IPC and the regularization's scale as measured; G.168's      |
/// |            | path change met without a suppressor; a flush adapts; a non-finite filter stays so; in a loop,    |
/// |            | the stable gain each core adds behind each prewhitening, a burst and double talk as measured;     |
/// |            | over two references, the guard and the discount on two far ends, a stereo far end unidentified    |
/// |            | by the Kalman core; the coupled core's on a stereo far end, two far ends and alike references     |
///
/// Its requirements, @reqref{CAT-CANCELLER-001} to @reqref{CAT-CANCELLER-066}, are in
/// `requirements/canceller.sdoc`, its limits @reqref{CAT-CANCELLER-012} to @reqref{CAT-CANCELLER-016},
/// @reqref{CAT-CANCELLER-022} to @reqref{CAT-CANCELLER-027}, @reqref{CAT-CANCELLER-030} to
/// @reqref{CAT-CANCELLER-045}, @reqref{CAT-CANCELLER-050}, @reqref{CAT-CANCELLER-053} to
/// @reqref{CAT-CANCELLER-059} and @reqref{CAT-CANCELLER-063} to @reqref{CAT-CANCELLER-066}.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_CANCELLER_H
#define CATENAE_CANCELLER_H

#include "catenae/canceller_design.h"
#include "catenae/detail/canceller_kernel.h"
#include "catenae/detail/pitch_search.h"
#include "catenae/detail/prewhitening_kernel.h"
#include "catenae/fft.h"
#include "catenae/howl_guard.h"
#include "catenae/stage.h"

CATENAE_BEGIN_NAMESPACE


/// One microphone's reading. A core's own members are 0 or false under the other.
template <typename T>
struct canceller_microphone_reading {
    T                     explained;    ///< the last hop's estimate power over its microphone power
    T                     uncertainty;  ///< Kalman: the variance's sum over its sum at reset
    T                     ipc;          ///< NLMS: the IPC of the last hop that adapted, in [0, 1]
    T                     main_power;   ///< Kalman: the residual's hop power, smoothed, where the shadow runs
    T                     shadow_power; ///< Kalman: the shadow's, likewise
    std::uint32_t         rescues;      ///< Kalman: the lifts so far
    bool                  latched;      ///< Kalman: whether the latch has certified convergence
    bool                  transient;    ///< NLMS: whether the transient gate held the last hop that adapted
    bool                  non_finite;   ///< whether a hop's sum went non-finite since reset
    howl_guard_reading<T> guard;        ///< the howl guard's, where there is one
};


/// What a canceller reports: each microphone's reading and the hops processed.
template <typename T, std::size_t Mics>
struct canceller_reading {
    std::array<canceller_microphone_reading<T>, Mics> microphones;   ///< in channel order
    std::uint64_t                                     hops;          ///< processed since reset
    std::uint32_t                                     fallbacks;     ///< the howl guard's attribution's
    bool                                              soundchecking; ///< whether its soundcheck samples
};


namespace detail {

    /// One microphone's counters and powers.
    template <typename T>
    struct canceller_counters {
        T             explained;      ///< the last hop's ratio
        T             main_power;     ///< the residual's smoothed hop power
        T             shadow_power;   ///< the shadow's
        T             ipc;            ///< NLMS: the IPC
        T             weight;         ///< NLMS: the error spectrum's smoother's mass, 1 - a^n
        std::uint32_t converge_count; ///< hops above the latch's ratio
        std::uint32_t drop_count;     ///< the drop rescue's count
        std::uint32_t shadow_count;   ///< the shadow rescue's
        std::uint32_t cooldown;       ///< hops of cooldown left
        std::uint32_t rescues;        ///< lifts so far
        bool          latched;        ///< certified
        bool          non_finite;     ///< a hop's sum went non-finite
        bool          transient;      ///< NLMS: the transient gate held the hop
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

    /// What a prewhitened canceller's call needs beside the core's: a reference's prewhitened
    /// hop and the microphone's, the model's coefficients and its fit's sums, the pitch search's
    /// residual and transform or the warped analysis's passes.
    template <typename R, typename C, std::size_t Hop, std::size_t Coefficients, std::size_t First, std::size_t Second,
              std::size_t Bins>
    struct canceller_whitening {
        std::array<R, Hop>          whitened;     ///< a reference's prewhitened hop
        std::array<R, Hop>          desired;      ///< the microphone's
        std::array<R, Coefficients> coefficients; ///< A(z)'s, a[0] = 1
        std::array<R, Coefficients> correlation;  ///< r[0] to r[order]
        std::array<R, Coefficients> levinson;     ///< the recursion's scratch
        std::array<R, First>        first;        ///< the short-term residual, or the warped analysis's pass
        std::array<R, Second>       second;       ///< the warped analysis's other pass
        std::array<C, Bins>         spectrum;     ///< the pitch search's transform
    };

    /// Nothing, without prewhitening.
    struct canceller_no_whitening {};

    /// Nothing, without a howl guard.
    struct canceller_no_guard_state {};

    /// A canceller's guard's state over hops of `Hop` frames, or nothing.
    template <typename Guard, std::size_t Hop>
    struct canceller_guard_state {
        using type = typename Guard::template state<Hop>;
    };

    template <std::size_t Hop>
    struct canceller_guard_state<no_guard, Hop> {
        using type = canceller_no_guard_state;
    };

    CATENAE_BEGIN_FFT_NAMESPACE

    /// A canceller's workspace: three frames, two hops, the transforms' scratch where the engine
    /// takes some (a zero-length array is no plain member on every library), and the
    /// prewhitening's.
    template <typename C, typename R, std::size_t Hop, typename Scratch, std::size_t ScratchSize, typename Whitening>
    struct canceller_workspace {
        std::array<C, Hop + 1>           frame;       ///< a transform's, then the estimate's sum
        std::array<C, Hop + 1>           error;       ///< the error hop's spectrum, through the update
        std::array<R, Hop + 1>           denominator; ///< each bin's innovation power
        std::array<R, Hop>               estimate;    ///< the estimate hop
        std::array<R, Hop>               residual;    ///< the residual hop
        std::array<Scratch, ScratchSize> scratch;     ///< the transforms' (`fft_scratch_size`)
        Whitening                        whitening;   ///< the prewhitening's
    };

    template <typename C, typename R, std::size_t Hop, typename Scratch, typename Whitening>
    struct canceller_workspace<C, R, Hop, Scratch, 0, Whitening> {
        std::array<C, Hop + 1> frame;       ///< a transform's, then the estimate's sum
        std::array<C, Hop + 1> error;       ///< the error hop's spectrum, through the update
        std::array<R, Hop + 1> denominator; ///< each bin's innovation power
        std::array<R, Hop>     estimate;    ///< the estimate hop
        std::array<R, Hop>     residual;    ///< the residual hop
        Whitening              whitening;   ///< the prewhitening's
    };

    CATENAE_END_FFT_NAMESPACE

} // namespace detail


CATENAE_BEGIN_FFT_NAMESPACE


/// An adaptive canceller of the paths from `Refs` references to `Mics` microphones over a
/// filter of `Partitions` hops of `Hop` frames, by the Kalman core or by NLMS.
template <typename S, std::size_t Refs, std::size_t Mics, std::size_t Hop, std::size_t Partitions,
          typename Core = kalman, typename Prewhitening = no_prewhitening, typename Guard = no_guard,
          std::size_t ShadowPartitions = (Partitions < 2 ? Partitions : 2)>
class canceller {
    static_assert(Refs >= 1 && Mics >= 1, "catenae: a canceller has a reference and a microphone at least");
    static_assert(Hop >= 16 && Hop <= 2048 && (Hop & (Hop - 1)) == 0,
                  "catenae: a canceller's hop is a power of two from 16 to 2048, so that every back end "
                  "transforms 2 Hop");
    static_assert(Partitions >= 1, "catenae: a canceller's filter has a partition at least");
    static_assert(ShadowPartitions <= Partitions, "catenae: a canceller's shadow has at most its partitions");
    static constexpr bool k_guarded = !std::is_same<Guard, no_guard>::value;
    static_assert(!k_guarded || ShadowPartitions >= 1,
                  "catenae: a howl guard reads the shadow ratio: a canceller with one has a shadow");

  public:
    using input_port   = port<S, Refs + Mics>;     ///< refs, then mics
    using output_port  = port<S, Refs + 2 * Mics>; ///< refs, residuals, estimates
    using design_type  = canceller_design<S, Refs, Mics, Hop, Core, Prewhitening, Guard>; ///< what it runs
    using spec_type    = typename design_type::spec_type;                                 ///< what from_spec() takes
    using real         = detail::canceller_real_t<S>;                                     ///< its arithmetic
    using reading_type = canceller_reading<real, Mics>;                                   ///< what it reports
    using guard_type   = Guard;                                                           ///< its howl guard
    static constexpr std::size_t references  = Refs;                                      ///< its references
    static constexpr std::size_t microphones = Mics;                                      ///< its microphones
    static constexpr std::size_t hop_frames  = Hop;                                       ///< its hop

  private:
    using value_type   = storage_t<S>;
    using complex_type = complex<real>;

    static constexpr std::size_t k_in          = Refs + Mics;       // channels in
    static constexpr std::size_t k_out         = Refs + 2 * Mics;   // channels out
    static constexpr std::size_t k_bins        = Hop + 1;           // a spectrum's
    static constexpr std::size_t k_half        = Hop / 2;           // a frame's complex values per hop
    static constexpr std::size_t k_cells       = Refs * Partitions; // a microphone's filter's partitions
    static constexpr std::size_t k_shadows     = Refs * ShadowPartitions;
    static constexpr std::size_t k_hop_scratch = fft_scratch_size<real>(2 * Hop);          // a hop's transforms'
    static constexpr bool        k_kalman      = detail::canceller_is_kalman<Core>::value; // else NLMS
    static constexpr bool        k_coupled     = std::is_same<Core, coupled_kalman>::value && Refs >= 2;

    // The prewhitening: its kind and storage. With it each microphone adapts on a ring of its
    // own, so a statistic of the ring the core reads is kept per microphone.
    using whitening_traits                  = detail::prewhitening_traits<Prewhitening>;
    static constexpr auto        k_kind     = whitening_traits::k_kind;
    static constexpr bool        k_whitened = k_kind != detail::prewhitening_kind::none;
    static constexpr bool        k_speech   = k_kind == detail::prewhitening_kind::speech;
    static constexpr bool        k_warped   = k_kind == detail::prewhitening_kind::warped;
    static constexpr std::size_t k_rings    = k_whitened ? Mics : 1;
    static constexpr std::size_t k_streams  = Refs + 1; // a microphone's filters: each reference's, then its own
    static constexpr std::size_t k_order    = k_whitened ? whitening_traits::k_order : 1;
    static constexpr std::size_t k_window   = k_whitened ? whitening_traits::k_window : 1;
    static constexpr std::size_t k_lag      = k_speech ? whitening_traits::k_max_lag : 1;

    // The pitch search's transforms: a power of two past the window and its longest lag, and the
    // workspace's scratch the larger of theirs and a hop's.
    static constexpr std::size_t k_pitch_length  = k_speech ? detail::pitch_transform_length(k_window, k_lag) : 32;
    static constexpr std::size_t k_pitch_bins    = k_speech ? k_pitch_length / 2 + 1 : 1;
    static constexpr std::size_t k_pitch_scratch = k_speech ? fft_scratch_size<real>(k_pitch_length) : 0;
    static constexpr std::size_t k_scratch       = k_pitch_scratch > k_hop_scratch ? k_pitch_scratch : k_hop_scratch;
    static_assert(!k_speech || fft_accepts_constant<real>(k_pitch_length),
                  "catenae: a speech prewhitening's pitch search transforms the window and its longest lag, "
                  "padded to a power of two this build's FFT takes");

    // What each core keeps, none of the other's, and what prewhitening keeps: an array one does not
    // use holds one value, since a zero-length array is no plain member on every library (the
    // shadow's struct has none at 0).
    static constexpr std::size_t k_variance     = k_kalman ? Mics * k_cells * k_bins : 1;
    static constexpr std::size_t k_novelty      = k_kalman ? k_rings * Refs * k_bins : 1;
    static constexpr std::size_t k_shadow_cells = k_kalman ? Mics * k_shadows : 0;
    static constexpr std::size_t k_shadow_noise = k_kalman && ShadowPartitions > 0 ? Mics* k_bins : 1;
    static constexpr std::size_t k_power        = k_kalman ? 1 : k_rings * k_bins;
    static constexpr std::size_t k_spectra      = k_kalman ? 1 : k_rings * k_cells * k_bins;
    static constexpr std::size_t k_coupling     = k_coupled ? Mics * Partitions * k_bins : 1;
    static constexpr std::size_t k_cross        = k_kalman ? k_coupling : Mics * k_cells * k_bins;
    static constexpr std::size_t k_white_ring   = k_whitened ? Mics * k_cells * k_bins : 1;
    static constexpr std::size_t k_white_last   = k_whitened ? Mics * Refs * Hop : 1;
    static constexpr std::size_t k_analysis     = k_whitened ? Mics * k_window : 1;
    static constexpr std::size_t k_history      = k_whitened ? Mics * k_streams * k_order : 1;
    static constexpr std::size_t k_pitch_ring   = k_speech ? Mics * k_streams * k_lag : 1;
    static constexpr std::size_t k_pitch_at     = k_speech ? Mics * k_streams : 1;
    using whitening_type                        = std::conditional_t<
                               k_whitened,
                               detail::canceller_whitening<real, complex_type, Hop, k_order + 1, (k_speech || k_warped) ? k_window : 1,
                                    k_warped ? k_window : 1, k_pitch_bins>,
                               detail::canceller_no_whitening>;

  public:
    static constexpr ratio       rate_ratio{1, 1};                                      ///< 1:1
    static constexpr std::size_t input_group = Hop;                                     ///< a hop
    static constexpr ratio       max_shortfall{static_cast<std::uint32_t>(Hop - 1), 1}; ///< waiting
    static constexpr ratio       max_lead{0, 1};                                        ///< never ahead
    static constexpr std::size_t output_quantum    = Hop;                               ///< a hop whole
    static constexpr bool        is_in_place       = false;                             ///< it bursts
    static constexpr bool        has_exact_latency = false;                             ///< a path of any phase
    static constexpr ratio       exact_latency{0, 1};                                   ///< none stated

    /// What one instance remembers.
    struct state {
        std::array<value_type, k_in * Hop>                held;     ///< this hop's frames so far, interleaved
        std::array<real, Refs * Hop>                      previous; ///< each reference's last hop
        std::array<complex_type, k_cells * k_bins>        ring;     ///< each reference's spectra, by slot
        std::array<complex_type, Mics * k_cells * k_bins> filter;   ///< W: microphone, reference, partition, bin
        std::array<real, k_variance>                      variance; ///< Kalman: P, likewise
        std::array<real, Mics * k_bins>     noise; ///< each microphone's near-end spectrum, or NLMS's error spectrum
        std::array<complex_type, k_novelty> coherence; ///< Kalman: the discount's numerator
        std::array<real, k_novelty>         magnitude; ///< its denominator
        std::array<real, k_novelty>         discount;  ///< this hop's discount
        detail::canceller_shadow<complex_type, real, k_shadow_cells, k_bins>
                                               shadow;       ///< Kalman: the comparator's filters
        std::array<real, k_shadow_noise>       shadow_noise; ///< their near-end spectra
        std::array<real, k_power>              power;        ///< NLMS: each bin's regressor power, smoothed
        std::array<real, k_spectra>            spectra;      ///< NLMS: each reference's and lag's |U|^2, smoothed
        std::array<complex_type, k_cross>      cross;        ///< NLMS: conj(U) E, likewise; coupled: P_01
        std::array<complex_type, k_white_ring> whitened;     ///< prewhitened: each microphone's ring, as `ring`
        std::array<real, k_white_last>         white_last;   ///< its references' last prewhitened hops
        std::array<real, k_analysis>           analysis;     ///< each microphone's window of its residual
        std::array<real, k_history>            history;      ///< each filter's last inputs or sections
        std::array<real, k_pitch_ring>         pitch_ring;   ///< speech: each filter's short-term residuals
        std::array<std::uint32_t, k_pitch_at>  pitch_at;     ///< their next slots
        std::array<std::uint32_t, k_rings>     narrowband;   ///< the narrowband guard's count, by ring
        std::array<detail::canceller_counters<real>, Mics>       counters;  ///< each microphone's latch and rescues
        real                                                     floor;     ///< the receive tracker's floor
        real                                                     prior_sum; ///< a microphone's variance summed at reset
        std::uint64_t                                            hops;      ///< processed since reset
        std::uint32_t                                            count;     ///< frames in `held`, below Hop
        std::uint32_t                                            head;      ///< the ring's newest slot
        std::uint32_t                                            white_head; ///< the prewhitened rings' newest slot
        typename detail::canceller_guard_state<Guard, Hop>::type guard;      ///< the howl guard's
    };

    /// What a call needs.
    using workspace = detail::canceller_workspace<complex_type, real, Hop, typename fft_plan<real>::scratch_type,
                                                  k_scratch, whitening_type>;

    /// A canceller running `design`.
    explicit constexpr canceller(const design_type& design) noexcept
    : m_design(design) {}

    /// The canceller of `design_type::from_spec(spec)`, or its status. Outside the audio path.
    static expected<canceller, status> from_spec(const spec_type& spec) noexcept {
        return made<canceller>(design_type::from_spec(spec));
    }

    /// The design it runs.
    constexpr const design_type& design() const noexcept {
        return m_design;
    }

    /// A new design, applied from the next hop. Between calls only; it cannot fail.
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
        std::fill(st.whitened.begin(), st.whitened.end(), complex_type{real(0), real(0)});
        std::fill(st.white_last.begin(), st.white_last.end(), real(0));
        std::fill(st.analysis.begin(), st.analysis.end(), real(0));
        std::fill(st.history.begin(), st.history.end(), real(0));
        std::fill(st.pitch_ring.begin(), st.pitch_ring.end(), real(0));
        std::fill(st.pitch_at.begin(), st.pitch_at.end(), 0u);
        std::fill(st.narrowband.begin(), st.narrowband.end(), 0u);
        std::fill(st.counters.begin(), st.counters.end(), detail::canceller_counters<real>{});
        st.floor      = real(0);
        st.prior_sum  = real(0);
        st.hops       = 0;
        st.count      = 0;
        st.head       = static_cast<std::uint32_t>(Partitions - 1);
        st.white_head = static_cast<std::uint32_t>(Partitions - 1);
        if constexpr (k_kalman) {
            const canceller_numbers<real>& n = m_design.numbers();
            for (std::size_t m = 0; m < Mics; ++m) {
                detail::canceller_reset_variance(st.variance.data() + m * k_cells * k_bins, Refs, Partitions, k_bins,
                                                 n.initial_uncertainty, n.uncertainty_decay);
            }
            st.prior_sum = detail::canceller_sum(st.variance.data(), k_cells * k_bins);
            if constexpr (ShadowPartitions > 0) {
                // The guard's shadow is MuTap's at its defaults, the comparator the core's clone.
                const real initial = k_guarded ? real(1) : n.initial_uncertainty;
                const real decay   = k_guarded ? real(1) : n.uncertainty_decay;
                std::fill(st.shadow.filter.begin(), st.shadow.filter.end(), complex_type{real(0), real(0)});
                for (std::size_t m = 0; m < Mics; ++m) {
                    detail::canceller_reset_variance(st.shadow.variance.data() + m * k_shadows * k_bins, Refs,
                                                     ShadowPartitions, k_bins, initial, decay);
                }
            }
        }
        if constexpr (k_guarded) {
            m_design.guard().reset(st.guard);
        }
    }

    /// The frames into the hop; each hop, when its last frame arrives, out whole.
    std::size_t run(state& st, workspace& ws, span<const value_type> in, span<value_type> out) const noexcept {
        static_assert(!format_traits<S>::is_fixed_point, "catenae: a canceller's arithmetic is float or double");
        const std::size_t frames = in.size() / k_in;
        if constexpr (detail::k_audit_level) {
            check_audit(st.count < Hop, check::invariant);
            check_audit(out.size() >= outputs_for(st, frames) * k_out, check::index_out_of_range);
        }
        const value_type* from    = in.data();
        value_type* const to      = out.data();
        std::size_t       count   = st.count;
        std::size_t       left    = frames;
        std::size_t       written = 0;
        while (left > 0) {
            const std::size_t take = std::min(left, Hop - count);
            std::copy(from, from + take * k_in, st.held.data() + count * k_in);
            from += take * k_in;
            left -= take;
            count += take;
            if (count == Hop) {
                hop(st, ws, to + written * k_out);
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

    /// `{0, Partitions Hop - 1}`: a microphone reaches its residual at once, a reference
    /// through the filter's taps.
    stage_latency latency() const noexcept {
        return {0.0f, static_cast<float>(Partitions * Hop - 1)};
    }

    /// (Partitions + 1) Hop - 1: the last hop whose ring holds a frame written, for a
    /// finite filter.
    std::size_t tail_frames() const noexcept {
        return (Partitions + 1) * Hop - 1;
    }

    /// The same, as exact.
    std::size_t practical_tail_frames() const noexcept {
        return (Partitions + 1) * Hop - 1;
    }

    /// None: a finite filter over a ring of zeros estimates zeros.
    float flush_residue() const noexcept {
        return 0.0f;
    }

    /// Each microphone's reading and the hops processed: between calls, or from a copy.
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
            if constexpr (k_guarded) {
                o.guard = Guard::reading(st.guard, m);
            }
        }
        r.hops = st.hops;
        if constexpr (k_guarded) {
            r.fallbacks     = Guard::fallbacks(st.guard);
            r.soundchecking = Guard::soundchecking(st.guard);
        }
        return r;
    }

    /// The last hop's bus gain, `Hop` values, the deepest duck among the microphones; none
    /// without a guard.
    static const real* bus_gain(const state& st) noexcept {
        if constexpr (k_guarded) {
            return Guard::bus(st.guard);
        }
        else {
            static_cast<void>(st);
            return nullptr;
        }
    }

    /// The howl guard's back-off cleared: no strike, a level of 0 dB, the latch released. An
    /// event: between calls, acting from the next hop.
    void clear(state& st) const noexcept {
        static_assert(k_guarded, "catenae: a canceller without a howl guard has no events");
        m_design.guard().clear(st.guard);
    }

    /// The howl guard's soundcheck starts sampling each microphone's D and A' from the next hop.
    /// An event.
    void begin_soundcheck(state& st) const noexcept {
        static_assert(k_guarded, "catenae: a canceller without a howl guard has no events");
        m_design.guard().begin_soundcheck(st.guard);
    }

    /// The soundcheck ends: its statistics and suggested thresholds into each microphone's reading.
    /// An event.
    void end_soundcheck(state& st) const noexcept {
        static_assert(k_guarded, "catenae: a canceller without a howl guard has no events");
        m_design.guard().end_soundcheck(st.guard);
    }

    /// The taps of the path from reference `ref` to microphone `mic`, `Partitions Hop` of them
    /// into `out`, by an inverse transform of each partition in the workspace's frame. Between
    /// calls. A microphone or a reference it does not have, or an output of any other length,
    /// fails `check::path_out_of_range`.
    static void path(const state& st, workspace& ws, std::size_t mic, std::size_t ref, span<value_type> out) noexcept {
        static_assert(!format_traits<S>::is_fixed_point, "catenae: a canceller's arithmetic is float or double");
        check_always(mic < Mics && ref < Refs && out.size() == Partitions * Hop, check::path_out_of_range);
        for (std::size_t p = 0; p < Partitions; ++p) {
            const complex_type* w = st.filter.data() + ((mic * Refs + ref) * Partitions + p) * k_bins;
            std::copy(w, w + k_bins, ws.frame.data());
            inverse(ws);
            for (std::size_t n = 0; n < k_half; ++n) { // the first half: the partition's taps
                out[p * Hop + 2 * n]     = ws.frame[n].re;
                out[p * Hop + 2 * n + 1] = ws.frame[n].im;
            }
        }
    }

  private:
    /// 2/N, MuTap's transform's inverse scale, an exact power of two.
    static constexpr real k_scale = real(2) / real(2 * Hop);

    /// The forward over the frame, its bins then held as MuTap's: conjugated, DC and Nyquist
    /// real.
    static void forward(complex_type* frame, workspace& ws) noexcept {
        constexpr auto                   plan = fft_plan<real>::template of<2 * Hop>();
        const span<complex_type, k_bins> bins(frame, k_bins);
        if constexpr (k_hop_scratch > 0) {
            plan.forward(bins,
                         span<typename fft_plan<real>::scratch_type, k_hop_scratch>(ws.scratch.data(), k_hop_scratch));
        }
        else {
            static_cast<void>(ws);
            plan.forward(bins);
        }
        frame[0].im   = real(0);
        frame[Hop].im = real(0);
        for (std::size_t k = 1; k < Hop; ++k) {
            frame[k].im = -frame[k].im;
        }
    }

    /// The inverse of the workspace's frame, held as MuTap's, to its N samples times 2/N.
    static void inverse(workspace& ws) noexcept {
        constexpr auto plan  = fft_plan<real>::template of<2 * Hop>();
        complex_type*  frame = ws.frame.data();
        frame[0].im          = real(0);
        frame[Hop].im        = real(0);
        for (std::size_t k = 1; k < Hop; ++k) {
            frame[k].im = -frame[k].im;
        }
        int e = 0;
        if constexpr (k_hop_scratch > 0) {
            e = plan.inverse(
                span<complex_type, k_bins>(frame, k_bins),
                span<typename fft_plan<real>::scratch_type, k_hop_scratch>(ws.scratch.data(), k_hop_scratch));
        }
        else {
            e = plan.inverse(ws.frame);
        }
        check_audit(e == 1, check::invariant);
        static_cast<void>(e);
        for (std::size_t n = 0; n < Hop; ++n) {
            frame[n].re *= k_scale;
            frame[n].im *= k_scale;
        }
    }

    /// What a filter adapts against: a ring of the references' spectra and its newest slot, and the
    /// hop the estimate is taken from, its values `stride` apart.
    struct pair {
        const complex_type* ring;    ///< `Refs * Partitions` spectra of `Hop + 1` bins, by slot
        std::size_t         head;    ///< the newest slot
        const real*         desired; ///< the microphone's hop, or its prewhitened one
        std::size_t         stride;  ///< between its values
    };

    /// A ring's slot of partition p, the newest being p = 0.
    static std::size_t slot(std::size_t head, std::size_t p) noexcept {
        return (head + Partitions - p) % Partitions;
    }

    /// Reference r's spectrum at partition p of a pair's ring.
    static const complex_type* spectrum(const pair& on, std::size_t r, std::size_t p) noexcept {
        return on.ring + (r * Partitions + slot(on.head, p)) * k_bins;
    }

    /// The raw pair of microphone `mic`: the shared ring and the hop as it came.
    static pair raw(const state& st, std::size_t mic) noexcept {
        return {st.ring.data(), st.head, st.held.data() + Refs + mic, k_in};
    }

    /// The estimate by a filter of `Parts` partitions per reference over a pair's ring, and the
    /// residual, into the workspace.
    template <std::size_t Parts>
    static void estimate(const pair& on, workspace& ws, const complex_type* w) noexcept {
        complex_type* const f = ws.frame.data();
        std::fill(f, f + k_bins, complex_type{real(0), real(0)});
        for (std::size_t r = 0; r < Refs; ++r) {
            for (std::size_t p = 0; p < Parts; ++p) {
                detail::canceller_mac(f, spectrum(on, r, p), w + (r * Parts + p) * k_bins, Hop);
            }
        }
        inverse(ws);
        for (std::size_t i = 0; i < k_half; ++i) { // the second half: the estimate
            ws.estimate[2 * i]     = f[k_half + i].re;
            ws.estimate[2 * i + 1] = f[k_half + i].im;
        }
        for (std::size_t i = 0; i < Hop; ++i) {
            ws.residual[i] = on.desired[i * on.stride] - ws.estimate[i];
        }
    }

    /// The residual's error hop, Hop zeros and then it, into the workspace's error spectrum.
    static void error_spectrum(workspace& ws) noexcept {
        complex_type* const e = ws.error.data();
        for (std::size_t i = 0; i < k_half; ++i) {
            e[i]          = complex_type{real(0), real(0)};
            e[k_half + i] = complex_type{ws.residual[2 * i], ws.residual[2 * i + 1]};
        }
        e[Hop] = complex_type{real(0), real(0)};
        forward(e, ws);
    }

    /// The gradient constraint on one partition: back to time through the workspace's frame, its
    /// second half to zero, and forward again.
    static void constrain(workspace& ws, complex_type* wp) noexcept {
        complex_type* const f = ws.frame.data();
        std::copy(wp, wp + k_bins, f);
        inverse(ws);
        for (std::size_t i = k_half; i < Hop; ++i) { // the second half to zero
            f[i] = complex_type{real(0), real(0)};
        }
        f[Hop] = complex_type{real(0), real(0)};
        forward(f, ws);
        std::copy(f, f + k_bins, wp);
    }

    /// The coupled update of two references, after each one's own prediction: each partition's
    /// covariance predicted, the innovation's power held to its floor, both corrected in turn, and
    /// the gradient constrained after every correction.
    template <std::size_t Parts>
    static void coupled_update(const pair& on, workspace& ws, complex_type* w, real* variance, const real* noise,
                               real a2, const real* discount, const canceller_numbers<real>& n,
                               complex_type* covariance) noexcept {
        static_assert(Refs == 2, "the coupled update is of two references");
        const complex_type* const e   = ws.error.data();
        real* const               den = ws.denominator.data();
        for (std::size_t p = 0; p < Parts; ++p) {
            detail::canceller_coupled_predict(covariance + p * k_bins, den, spectrum(on, 0, p), spectrum(on, 1, p), Hop,
                                              a2);
        }
        detail::canceller_hold_floor(den, noise, e, Hop, n);
        for (std::size_t p = 0; p < Parts; ++p) {
            detail::canceller_coupled_correct(w + p * k_bins, w + (Parts + p) * k_bins, variance + p * k_bins,
                                              variance + (Parts + p) * k_bins, covariance + p * k_bins, den,
                                              spectrum(on, 0, p), spectrum(on, 1, p), e, discount,
                                              discount != nullptr ? discount + k_bins : nullptr, Hop);
        }
        if (n.constrained) { // each partition's own, so after every correction as between them
            for (std::size_t c = 0; c < Refs * Parts; ++c) {
                constrain(ws, w + c * k_bins);
            }
        }
    }

    /// One Kalman filter of `Parts` partitions per reference over a pair: the estimate, the
    /// residual, and, where it adapts, its update, its gain discounted where `discount` is given;
    /// `Coupled`, the update of two references coupled by each partition's `covariance`.
    /// @return the error spectrum's DC, or the residual's power where it does not adapt, for the
    /// non-finite test.
    template <std::size_t Parts, bool Coupled = false>
    static real filter_hop(const pair& on, workspace& ws, complex_type* w, real* variance, real* noise, real transition,
                           bool adapting, const real* discount, const canceller_numbers<real>& n,
                           complex_type* covariance = nullptr) noexcept {
        estimate<Parts>(on, ws, w);
        if (!adapting) {
            return detail::canceller_energy(ws.residual.data(), Hop);
        }
        error_spectrum(ws);
        const complex_type* const e  = ws.error.data();
        const real                a2 = transition * transition;
        const real                q  = real(1) - a2;
        detail::canceller_floor(ws.denominator.data(), noise, e, Hop, n);
        for (std::size_t r = 0; r < Refs; ++r) {
            for (std::size_t p = 0; p < Parts; ++p) {
                detail::canceller_predict(variance + (r * Parts + p) * k_bins, ws.denominator.data(),
                                          spectrum(on, r, p), w + (r * Parts + p) * k_bins, Hop, a2, q);
            }
        }
        if constexpr (Coupled) {
            coupled_update<Parts>(on, ws, w, variance, noise, a2, discount, n, covariance);
            detail::canceller_smooth_noise(noise, e, Hop, n.noise_smoothing);
            return e[0].re;
        }
        for (std::size_t r = 0; r < Refs; ++r) {
            for (std::size_t p = 0; p < Parts; ++p) {
                complex_type* const wp = w + (r * Parts + p) * k_bins;
                detail::canceller_correct(wp, variance + (r * Parts + p) * k_bins, ws.denominator.data(),
                                          spectrum(on, r, p), e, discount != nullptr ? discount + r * k_bins : nullptr,
                                          Hop);
                if (n.constrained) {
                    constrain(ws, wp);
                }
            }
        }
        detail::canceller_smooth_noise(noise, e, Hop, n.noise_smoothing);
        return e[0].re;
    }

    /// The NLMS core's statistics of a ring, before the microphones that read it: each bin's
    /// regressor power, summed over the ring's slots in their order and smoothed, and each lag's
    /// auto-spectrum, those of ring `q`. @return the regressor power's mean over the bins.
    real regressors(state& st, workspace& ws, const pair& on, std::size_t q) const noexcept {
        const canceller_numbers<real, nlms>& n    = m_design.numbers();
        real* const                          norm = ws.denominator.data();
        std::fill(norm, norm + k_bins, real(0));
        for (std::size_t cell = 0; cell < k_cells; ++cell) { // each reference's slots, in the ring's order
            detail::canceller_nlms_norm(norm, on.ring + cell * k_bins, Hop);
        }
        const real mean = detail::canceller_nlms_power(st.power.data() + q * k_bins, norm, Hop, n.power_smoothing);
        for (std::size_t r = 0; r < Refs; ++r) {
            for (std::size_t p = 0; p < Partitions; ++p) {
                detail::canceller_nlms_auto(st.spectra.data() + (q * k_cells + r * Partitions + p) * k_bins,
                                            spectrum(on, r, p), Hop, n.ipc_smoothing);
            }
        }
        return mean;
    }

    /// Microphone m's NLMS filter over a pair whose statistics are ring `q`'s: the estimate, the
    /// residual, and, where it adapts, the transient gate, the IPC and, unless either holds it,
    /// the update. @return the error spectrum's DC, or the residual's power where it does not
    /// adapt, for the non-finite test.
    real nlms_hop(state& st, workspace& ws, const pair& on, std::size_t q, std::size_t m, bool adapting,
                  real mean) const noexcept {
        const canceller_numbers<real, nlms>& n = m_design.numbers();
        detail::canceller_counters<real>&    c = st.counters[m];
        complex_type* const                  w = st.filter.data() + m * k_cells * k_bins;
        estimate<Partitions>(on, ws, w);
        if (!adapting) {
            return detail::canceller_energy(ws.residual.data(), Hop);
        }
        error_spectrum(ws);
        const complex_type* const e        = ws.error.data();
        real* const               smoothed = st.noise.data() + m * k_bins;
        c.transient =
            detail::canceller_nlms_transient(smoothed, c.weight, e, Hop, n.ipc_smoothing, n.transient_freeze_ratio);
        real explained = real(0);
        for (std::size_t r = 0; r < Refs; ++r) {
            for (std::size_t p = 0; p < Partitions; ++p) {
                detail::canceller_nlms_cross(st.cross.data() + (m * k_cells + r * Partitions + p) * k_bins,
                                             st.spectra.data() + (q * k_cells + r * Partitions + p) * k_bins,
                                             spectrum(on, r, p), e, Hop, n.ipc_smoothing, explained);
            }
        }
        c.ipc = detail::canceller_nlms_ipc(explained, smoothed, Hop, c.weight, n.ipc_smoothing, k_cells);
        if (c.transient || c.ipc < n.ipc_freeze_threshold) { // the statistics went on; the filter holds
            return e[0].re;
        }
        detail::canceller_nlms_factor(ws.denominator.data(), st.power.data() + q * k_bins, Hop, n, c.ipc, mean);
        for (std::size_t r = 0; r < Refs; ++r) {
            for (std::size_t p = 0; p < Partitions; ++p) {
                complex_type* const wp = w + (r * Partitions + p) * k_bins;
                detail::canceller_nlms_update(wp, ws.denominator.data(), spectrum(on, r, p), e, Hop);
                if (n.constrained) {
                    constrain(ws, wp);
                }
            }
        }
        return e[0].re;
    }

    /// A segment, the hop before and this one, `stride` apart, into a ring's slot, transformed;
    /// this hop then becomes the one before.
    static void segment(complex_type* u, real* before, const real* now, std::size_t stride, workspace& ws) noexcept {
        for (std::size_t i = 0; i < k_half; ++i) {
            u[i]          = complex_type{before[2 * i], before[2 * i + 1]};
            u[k_half + i] = complex_type{now[2 * i * stride], now[(2 * i + 1) * stride]};
        }
        u[Hop] = complex_type{real(0), real(0)};
        for (std::size_t i = 0; i < Hop; ++i) {
            before[i] = now[i * stride];
        }
        forward(u, ws);
    }

    /// The hop just completed: the references into the ring, then each microphone.
    void hop(state& st, workspace& ws, value_type* to) const noexcept {
        st.head    = static_cast<std::uint32_t>((st.head + 1) % Partitions);
        real power = real(0);
        for (std::size_t r = 0; r < Refs; ++r) { // the segment: the hop before and this one
            real* const before = st.previous.data() + r * Hop;
            segment(st.ring.data() + (r * Partitions + st.head) * k_bins, before, st.held.data() + r, k_in, ws);
            if constexpr (k_kalman) {
                power += detail::canceller_energy(before, Hop);
            }
        }
        if constexpr (k_whitened) {
            whitened_microphones(st, ws, power, to);
        }
        else if constexpr (k_kalman) {
            kalman_microphones(st, ws, power, to);
        }
        else {
            const canceller_numbers<real, nlms>& n    = m_design.numbers();
            const real                           mean = n.adapt ? regressors(st, ws, raw(st, 0), 0) : real(0);
            for (std::size_t m = 0; m < Mics; ++m) {
                microphone(st, ws, m, !n.adapt, false, mean, to);
            }
        }
        if constexpr (k_guarded) {
            guard_hop(st, to);
        }
        ++st.hops;
    }

    /// The howl guard's shadow of microphone m over the pair its core adapts on: MuTap's at its
    /// defaults, adapting each hop the core adapts, and both residuals' mean squares smoothed.
    /// The core's residual is in the workspace, and the shadow's is left there.
    void guard_shadow(state& st, workspace& ws, std::size_t m, const pair& on) const noexcept {
        if constexpr (k_guarded && ShadowPartitions > 0) {
            const canceller_numbers<real>& n = m_design.numbers();
            // The default configuration of MuTap's core: smoothing 0.9, regularization 1e-12, no
            // transient floor, constrained; its transition the spec's.
            constexpr canceller_numbers<real> k_shadow{
                real(0.9995), real(0.9), real(1), real(1), real(1e-12), real(0), real(0), real(0), real(0), 187u, true,
                true,         real(0),   1u,      real(0), real(0),     1u,      0u,      real(0), real(0), 1u};
            constexpr real                    k_mean = real(1) / real(Hop);
            const real                        a      = m_design.guard().numbers().shadow_smoothing;
            detail::canceller_counters<real>& c      = st.counters[m];
            const real                        main   = detail::canceller_energy(ws.residual.data(), Hop) * k_mean;
            static_cast<void>(filter_hop<ShadowPartitions>(on, ws, st.shadow.filter.data() + m * k_shadows * k_bins,
                                                           st.shadow.variance.data() + m * k_shadows * k_bins,
                                                           st.shadow_noise.data() + m * k_bins, n.shadow_transition,
                                                           true, nullptr, k_shadow));
            const real shadow = detail::canceller_energy(ws.residual.data(), Hop) * k_mean;
            detail::canceller_smooth_power(c.main_power, main, a);
            detail::canceller_smooth_power(c.shadow_power, shadow, a);
        }
        else {
            static_cast<void>(st);
            static_cast<void>(ws);
            static_cast<void>(m);
            static_cast<void>(on);
        }
    }

    /// The howl guard's hop: each microphone's residual through its detector with its A' and D,
    /// the guard's update, and each residual scaled by its gains.
    void guard_hop(state& st, value_type* to) const noexcept {
        if constexpr (k_guarded) {
            const Guard& g = m_design.guard();
            for (std::size_t m = 0; m < Mics; ++m) {
                const detail::canceller_counters<real>& c = st.counters[m];
                const real                              a =
                    detail::canceller_sum(st.variance.data() + m * k_cells * k_bins, k_cells * k_bins) / st.prior_sum;
                const real d = detail::canceller_shadow_ratio(c.main_power, c.shadow_power);
                g.analyze(st.guard, m, to + Refs + m, k_out, a, d);
            }
            g.update(st.guard);
            for (std::size_t m = 0; m < Mics; ++m) {
                Guard::apply(st.guard, m, to + Refs + m, to + Refs + m, k_out);
            }
        }
        else {
            static_cast<void>(st);
            static_cast<void>(to);
        }
    }

    /// The Kalman core's gates on ring q, before the microphones that read it: the novelty
    /// discount and the narrowband guard. @return whether adaptation holds.
    bool kalman_gates(state& st, const pair& on, std::size_t q) const noexcept {
        const canceller_numbers<real>& n = m_design.numbers();
        // Each reference's novelty discount, of its own slots, for its own partitions.
        if (Partitions >= 2 && n.novelty_smoothing > real(0)) {
            for (std::size_t r = 0; r < Refs; ++r) {
                const std::size_t at = (q * Refs + r) * k_bins;
                detail::canceller_novelty(spectrum(on, r, 0), spectrum(on, r, 1), st.coherence.data() + at,
                                          st.magnitude.data() + at, st.discount.data() + at, Hop, n);
            }
        }
        bool frozen = !n.adapt;
        // The narrowband guard reads the references' power summed bin by bin.
        if (n.adapt && n.narrowband_guard > real(0)) {
            std::uint32_t& count = st.narrowband[q];
            if (detail::canceller_concentrated(spectrum(on, 0, 0), Partitions * k_bins, Refs, Hop, n.narrowband_guard,
                                               n.regularization)) {
                if (count < n.narrowband_hold) {
                    ++count;
                }
            }
            else {
                count /= 2;
            }
            frozen = count >= n.narrowband_hold;
        }
        return frozen;
    }

    /// Microphone m's covariances between its two references, one partition after another, for
    /// the coupled core; none for another.
    static complex_type* covariance(state& st, std::size_t m) noexcept {
        if constexpr (k_coupled) {
            return st.cross.data() + m * Partitions * k_bins;
        }
        else {
            static_cast<void>(st);
            static_cast<void>(m);
            return nullptr;
        }
    }

    /// Ring q's discount, where the novelty discount runs; none elsewhere.
    const real* discount(const state& st, std::size_t q) const noexcept {
        const canceller_numbers<real>& n = m_design.numbers();
        return Partitions >= 2 && n.novelty_smoothing > real(0) ? st.discount.data() + q * Refs * k_bins : nullptr;
    }

    /// The Kalman core's hop after the ring: its gates and the receive tracker, then each
    /// microphone.
    void kalman_microphones(state& st, workspace& ws, real power, value_type* to) const noexcept {
        const bool frozen = kalman_gates(st, raw(st, 0), 0);
        const bool active = detail::canceller_receive(st.floor, power, m_design.numbers().activity_ratio);
        for (std::size_t m = 0; m < Mics; ++m) {
            microphone(st, ws, m, frozen, active, real(0), to);
        }
    }

    /// One microphone's hop: its filter, its outputs, and the Kalman core's shadow, latch and
    /// rescues.
    void microphone(state& st, workspace& ws, std::size_t m, bool frozen, bool active, real mean,
                    value_type* to) const noexcept {
        detail::canceller_counters<real>& c      = st.counters[m];
        real                              tested = real(0);
        if constexpr (k_kalman) {
            const canceller_numbers<real>& n = m_design.numbers();
            static_cast<void>(mean);
            tested = filter_hop<Partitions, k_coupled>(
                raw(st, m), ws, st.filter.data() + m * k_cells * k_bins, st.variance.data() + m * k_cells * k_bins,
                st.noise.data() + m * k_bins, n.transition, !frozen, discount(st, 0), n, covariance(st, m));
        }
        else {
            tested = nlms_hop(st, ws, raw(st, m), 0, m, !frozen, mean);
        }
        c.non_finite = c.non_finite || !detail::canceller_finite(tested);
        write_frames(st, ws, m, to);
        explain(st, ws, m);
        if constexpr (k_guarded) {
            if (m_design.numbers().adapt) {
                guard_shadow(st, ws, m, raw(st, m));
            }
        }
        if constexpr (k_kalman) {
            rescue(st, ws, m, frozen, active);
        }
        else {
            static_cast<void>(active);
        }
    }

    /// Microphone m's explained ratio, of the estimate in the workspace.
    static void explain(state& st, const workspace& ws, std::size_t m) noexcept {
        const real estimated     = detail::canceller_energy(ws.estimate.data(), Hop);
        const real microphone    = detail::canceller_energy_strided(st.held.data() + Refs + m, Hop, k_in);
        st.counters[m].explained = detail::canceller_explained(estimated, microphone);
    }

    /// The prewhitened hop after the raw ring: the receive tracker, the prewhitened rings'
    /// newest slot where the filters adapt, then each microphone.
    void whitened_microphones(state& st, workspace& ws, real power, value_type* to) const noexcept {
        const bool adapt  = m_design.numbers().adapt;
        bool       active = false;
        if constexpr (k_kalman) {
            active = detail::canceller_receive(st.floor, power, m_design.numbers().activity_ratio);
        }
        else {
            static_cast<void>(power);
        }
        if (adapt) {
            st.white_head = static_cast<std::uint32_t>((st.white_head + 1) % Partitions);
        }
        for (std::size_t m = 0; m < Mics; ++m) {
            whitened_microphone(st, ws, m, adapt, active, to);
        }
    }

    /// One prewhitened microphone's hop: it cancels with its filter on the raw pair, writes its
    /// outputs, and, where it adapts, its core adapts on the prewhitened pair; then the latch.
    void whitened_microphone(state& st, workspace& ws, std::size_t m, bool adapt, bool active,
                             value_type* to) const noexcept {
        detail::canceller_counters<real>& c = st.counters[m];
        estimate<Partitions>(raw(st, m), ws, st.filter.data() + m * k_cells * k_bins);
        write_frames(st, ws, m, to);
        explain(st, ws, m);
        const real tested = adapt ? whitened_core(st, ws, m) : detail::canceller_energy(ws.residual.data(), Hop);
        c.non_finite      = c.non_finite || !detail::canceller_finite(tested);
        if constexpr (k_kalman) {
            rescue(st, ws, m, !adapt, active); // the latch alone: no rescue is designed with prewhitening
        }
        else {
            static_cast<void>(active);
        }
    }

    /// Microphone m's core on its prewhitened pair: its model fitted to its residual's window, each
    /// reference prewhitened into its ring and its own hop beside them, then the core's hop.
    /// @return what the core's non-finite test reads.
    real whitened_core(state& st, workspace& ws, std::size_t m) const noexcept {
        const detail::prewhitening_pitch<real> pitch = fit(st, ws, m);
        complex_type* const                    ring  = st.whitened.data() + m * k_cells * k_bins;
        for (std::size_t r = 0; r < Refs; ++r) {
            whiten(st, ws, m * k_streams + r, st.held.data() + r, pitch, ws.whitening.whitened.data());
            segment(ring + (r * Partitions + st.white_head) * k_bins, st.white_last.data() + (m * Refs + r) * Hop,
                    ws.whitening.whitened.data(), 1, ws);
        }
        whiten(st, ws, m * k_streams + Refs, st.held.data() + Refs + m, pitch, ws.whitening.desired.data());
        const pair on{ring, st.white_head, ws.whitening.desired.data(), 1};
        if constexpr (k_kalman) {
            const canceller_numbers<real>& n      = m_design.numbers();
            const bool                     frozen = kalman_gates(st, on, m);
            const real                     tested = filter_hop<Partitions, k_coupled>(
                on, ws, st.filter.data() + m * k_cells * k_bins, st.variance.data() + m * k_cells * k_bins,
                st.noise.data() + m * k_bins, n.transition, !frozen, discount(st, m), n, covariance(st, m));
            if constexpr (k_guarded) {
                guard_shadow(st, ws, m, on);
            }
            return tested;
        }
        else {
            const real mean = regressors(st, ws, on, m);
            return nlms_hop(st, ws, on, m, m, true, mean);
        }
    }

    /// The near-end model of microphone m: its residual slid into its window, the plain or the
    /// warped predictor fitted to the window into the workspace, and for the speech cascade the
    /// pitch search. @return the pitch tap, off but for the speech cascade.
    detail::prewhitening_pitch<real> fit(state& st, workspace& ws, std::size_t m) const noexcept {
        const prewhitening_numbers<real>& p      = m_design.prewhitening();
        auto&                             wh     = ws.whitening;
        real* const                       window = st.analysis.data() + m * k_window;
        const std::size_t                 n      = p.window;
        std::copy(window + Hop, window + n, window);
        std::copy(ws.residual.begin(), ws.residual.end(), window + (n - Hop));
        detail::prewhitening_pitch<real> pitch{0u, real(0)};
        if constexpr (k_warped) {
            detail::prewhitening_warped_fit(window, n, p.order, p.ridge, p.warping, wh.coefficients.data(),
                                            wh.correlation.data(), wh.levinson.data(), wh.first.data(),
                                            wh.second.data());
        }
        else {
            detail::prewhitening_fit(window, n, p.order, p.ridge, wh.coefficients.data(), wh.correlation.data(),
                                     wh.levinson.data());
            if constexpr (k_speech) {
                typename fft_plan<real>::scratch_type* scratch = nullptr;
                if constexpr (k_scratch > 0) {
                    scratch = ws.scratch.data();
                }
                pitch = detail::prewhitening_search<real, k_pitch_length>(
                    window, n, wh.coefficients.data(), p.order, wh.first.data(), wh.spectrum.data(), scratch,
                    p.shortest_lag, p.longest_lag, p.voicing, p.largest_gain);
            }
        }
        return pitch;
    }

    /// Filter `at` (a microphone's reference's, or its own) over a hop `in`, its values `k_in`
    /// apart, by the model in the workspace into `out`.
    void whiten(state& st, const workspace& ws, std::size_t at, const real* in, detail::prewhitening_pitch<real> pitch,
                real* out) const noexcept {
        const prewhitening_numbers<real>& p       = m_design.prewhitening();
        const real* const                 a       = ws.whitening.coefficients.data();
        real* const                       history = st.history.data() + at * k_order;
        static_cast<void>(pitch);
        if constexpr (k_warped) {
            detail::prewhitening_warped_filter(a, p.order, p.warping, history, in, k_in, out, Hop);
        }
        else {
            detail::prewhitening_filter(a, p.order, history, in, k_in, out, Hop);
            if constexpr (k_speech) {
                detail::prewhitening_long_term(out, Hop, pitch.lag, pitch.gain, st.pitch_ring.data() + at * k_lag,
                                               k_lag, st.pitch_at[at]);
            }
        }
    }

    /// The Kalman core's shadow, latch and rescues of microphone m, after its hop.
    void rescue(state& st, workspace& ws, std::size_t m, bool frozen, bool active) const noexcept {
        const canceller_numbers<real>&    n          = m_design.numbers();
        detail::canceller_counters<real>& c          = st.counters[m];
        const bool                        shadowed   = ShadowPartitions > 0 && n.rescue_drop_ratio > real(0);
        real                              main_power = real(0);
        if (shadowed) {
            main_power = detail::canceller_energy(ws.residual.data(), Hop);
            shadow_hop(st, ws, m, frozen);
        }
        // The latch, then the drop rescue, then the shadow rescue, as MuTap's chain orders them.
        latch(c);
        drop_rescue(st, m, active);
        if (shadowed) {
            shadow_rescue(st, ws, m, main_power, active);
        }
    }

    /// Microphone m's residual and estimate into the hop's frames, and the references with the
    /// first microphone.
    static void write_frames(const state& st, const workspace& ws, std::size_t m, value_type* to) noexcept {
        for (std::size_t i = 0; i < Hop; ++i) {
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
    /// drop's threshold for its count of receive-active hops, then the cooldown.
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
    /// below the main filter's by its ratio for its count of receive-active hops.
    void shadow_rescue(state& st, const workspace& ws, std::size_t m, real main_power, bool active) const noexcept {
        const canceller_numbers<real>&    n            = m_design.numbers();
        detail::canceller_counters<real>& c            = st.counters[m];
        const real                        shadow_power = detail::canceller_energy(ws.residual.data(), Hop);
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
    void shadow_hop(state& st, workspace& ws, std::size_t m, bool frozen) const noexcept {
        if constexpr (ShadowPartitions > 0) {
            const canceller_numbers<real>& n = m_design.numbers();
            const real* const              shadowed =
                ShadowPartitions >= 2 && n.novelty_smoothing > real(0) ? st.discount.data() : nullptr;
            static_cast<void>(filter_hop<ShadowPartitions>(
                raw(st, m), ws, st.shadow.filter.data() + m * k_shadows * k_bins,
                st.shadow.variance.data() + m * k_shadows * k_bins, st.shadow_noise.data() + m * k_bins,
                n.shadow_transition, !frozen, shadowed, n));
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


template <typename S, std::size_t Refs, std::size_t Mics, std::size_t Hop, std::size_t Partitions, typename Core,
          typename Prewhitening, typename Guard, std::size_t ShadowPartitions>
struct is_stage<canceller<S, Refs, Mics, Hop, Partitions, Core, Prewhitening, Guard, ShadowPartitions>>
: std::true_type {};

/// A canceller with a howl guard holds the guard's policy, thresholds and detector in its design, and
/// is exempt from the limit of 512 bytes as a holder is.
template <typename S, std::size_t Refs, std::size_t Mics, std::size_t Hop, std::size_t Partitions, typename Core,
          typename Prewhitening, typename Guard, std::size_t ShadowPartitions>
struct is_chain<canceller<S, Refs, Mics, Hop, Partitions, Core, Prewhitening, Guard, ShadowPartitions>>
: std::integral_constant<bool, !std::is_same<Guard, no_guard>::value> {};


CATENAE_END_NAMESPACE

#endif // CATENAE_CANCELLER_H
