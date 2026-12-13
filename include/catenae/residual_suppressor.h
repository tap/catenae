/// @file residual_suppressor.h
/// @brief `residual_suppressor`: what a canceller leaves of the echo, suppressed by gains a
/// coherence certifies, with the noise floor filled where they cut below it and a loss on the send
/// while the references are active and the suppressor has not seen the echo explained.
///
/// It takes a canceller's output, its references, residuals and estimates, and writes one send a
/// microphone. Each hop of `Hop` frames, each microphone's residual and estimate slide into an
/// analysis segment of `AnalysisBlocks Hop` frames. On Hann-windowed spectra of the microphone (the
/// residual plus the estimate) and of the estimate, it smooths their powers and cross-spectrum, and
/// their coherence certifies a bin: there its leakage, the residual's power over the estimate's, is
/// learned. Each bin's gain is the Wiener rule on the residual, one less the over-subtraction times
/// the leakage times the estimate's power over the residual's, held between its floor and 1, smoothed
/// by an attack and a release, a gain that rises past the snap times its last opened at once; below
/// the low band's edge a bin is held to its cap until the coherence has certified it for its count.
/// The gains are applied to the residual's rectangular segment by a filter of `2 Hop` taps, its
/// zero-phase response centred at tap `Hop`, so the send is `Hop` frames late. A noise floor by two
/// windows' minimum statistics (Martin, IEEE Trans. Speech and Audio Processing 9(5), 2001) of the
/// residual's smoothed power is filled with noise where the gains cut below it. The receive guard
/// scales each send, halfway to its loss each hop while the references' hop power stands past its
/// ratio times a floor that falls fast and rises slowly, until that microphone's explained ratio
/// has held above the design's for its hold; then it is latched and acts no more. MuTap's
/// `residual_suppressor` and its chain's receive guard, carried at c6ce7a7 (NOTICE.md), each
/// expression as MuTap's branching form writes it. Its window is MuTap's symmetric Hann, a table
/// the core holds; its noise MuTap's xorshift, each microphone's started from the design's seed as
/// `noise` starts a channel's. Every per-bin loop is in the compiled core at contraction off, so on
/// the own engines its bits are a function of its input and its design, in `float` on every target
/// and in `double` where its arithmetic rounds correctly.
///
/// | Contract   |                                                                                                 |
/// |------------|-------------------------------------------------------------------------------------------------|
/// | Ports      | `port<S, Refs + 2 Mics>` in, a canceller's: references, residuals, estimates; `port<S, Mics>` out |
/// | Ratio      | 1:1, input group `Hop`, up to `Hop - 1` frames behind, never ahead, quantum `Hop`               |
/// | Configured | a `residual_suppressor_design<S, Hop, AnalysisBlocks>`; `set_design()` between calls            |
/// | State      | the hop so far, each microphone's two segments, its spectra, gains, leakage, certification,     |
/// |            | floor and minima, its noise and its guard; the receive floor                                    |
/// | Workspace  | three frames of `AnalysisBlocks Hop / 2 + 1` bins, the transforms' scratch                      |
/// | Latency    | nominal `Hop`, no exact latency: the filter's taps are symmetric about `Hop` but for tap 0      |
/// | Tail       | (`tail_hops` + 1) `Hop` - 1 frames, exact and practical, the design's; residue 2^-20 with the   |
/// |            | comfort noise, for an input within full scale, and none without                                 |
/// | Readings   | `reading(state)`: per microphone the explained ratio, the guard's gain, its latch and whether a |
/// |            | hop's residual, estimate or gains or the references' power went non-finite; the hops; whether   |
/// |            | receive was active                                                                              |
/// | Refuses    | a hop not a power of two from 16 to 2048, a segment not a power of two of 4 hops or more or     |
/// |            | past 8192 frames, a segment the format's transform does not take                                |
/// | Formats    | float and double; at q31 its contract compiles and its arithmetic does not                      |
/// | Limits     | MuTap's lines matched; the ITU rows and the claims carried as measured                          |
///
/// Its requirements, @reqref{CAT-RESIDUAL-SUPPRESSOR-001} to @reqref{CAT-RESIDUAL-SUPPRESSOR-054},
/// are in `requirements/residual_suppressor.sdoc`, its limits @reqref{CAT-RESIDUAL-SUPPRESSOR-013} to
/// @reqref{CAT-RESIDUAL-SUPPRESSOR-054}.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_RESIDUAL_SUPPRESSOR_H
#define CATENAE_RESIDUAL_SUPPRESSOR_H

#include "catenae/detail/suppressor_kernel.h"
#include "catenae/detail/suppressor_window.h"
#include "catenae/detail/xorshift.h"
#include "catenae/fft.h"
#include "catenae/residual_suppressor_design.h"
#include "catenae/stage.h"

CATENAE_BEGIN_NAMESPACE


/// One microphone's reading.
template <typename T>
struct residual_suppressor_microphone_reading {
    T    explained;  ///< the last hop's estimate power over its microphone power, over the segment
    T    guard;      ///< the receive guard's gain on the last hop it acted on; 1 before
    bool latched;    ///< whether the explained ratio has held above the design's for its hold
    bool non_finite; ///< whether a hop's residual, estimate or gains or the references' power went non-finite
};


/// What a residual suppressor reports: each microphone's reading, the hops processed, and whether
/// the guard last read the references active.
template <typename T, std::size_t Mics>
struct residual_suppressor_reading {
    std::array<residual_suppressor_microphone_reading<T>, Mics> microphones;    ///< in channel order
    std::uint64_t                                               hops;           ///< processed since reset
    bool                                                        receive_active; ///< the guard's last reading
};


namespace detail {

    /// One microphone's counters.
    template <typename T>
    struct suppressor_counters {
        T             explained;      ///< the last hop's ratio
        T             guard;          ///< the guard's gain
        std::uint32_t converge_count; ///< hops above the latch's ratio
        std::uint32_t noise;          ///< the comfort noise's word
        bool          latched;        ///< certified
        bool          non_finite;     ///< a hop's residual, estimate or gains went non-finite
    };

    CATENAE_BEGIN_FFT_NAMESPACE

    /// A suppressor's workspace: three frames, and the transforms' scratch where the engine takes
    /// some (a zero-length array is no plain member on every library).
    template <typename C, std::size_t Bins, typename Scratch, std::size_t ScratchSize>
    struct suppressor_workspace {
        std::array<C, Bins>              plain;   ///< the residual's segment, then the send
        std::array<C, Bins>              mic;     ///< the microphone's windowed, then the gain filter's taps
        std::array<C, Bins>              echo;    ///< the estimate's windowed, then the gains' response
        std::array<Scratch, ScratchSize> scratch; ///< the transforms' (`fft_scratch_size`)
    };

    template <typename C, std::size_t Bins, typename Scratch>
    struct suppressor_workspace<C, Bins, Scratch, 0> {
        std::array<C, Bins> plain; ///< the residual's segment, then the send
        std::array<C, Bins> mic;   ///< the microphone's windowed, then the gain filter's taps
        std::array<C, Bins> echo;  ///< the estimate's windowed, then the gains' response
    };

    CATENAE_END_FFT_NAMESPACE

} // namespace detail


CATENAE_BEGIN_FFT_NAMESPACE


/// A residual-echo suppressor behind a canceller of `Refs` references and `Mics` microphones, a
/// hop of `Hop` frames at a time over an analysis segment of `AnalysisBlocks` hops.
template <typename S, std::size_t Refs, std::size_t Mics, std::size_t Hop, std::size_t AnalysisBlocks = 8>
class residual_suppressor {
    static_assert(Refs >= 1 && Mics >= 1, "catenae: a residual suppressor has a reference and a microphone at least");
    static_assert(Hop >= 16 && Hop <= 2048 && (Hop & (Hop - 1)) == 0,
                  "catenae: a residual suppressor's hop is a power of two from 16 to 2048, as its canceller's");
    static_assert(AnalysisBlocks >= 4 && (AnalysisBlocks & (AnalysisBlocks - 1)) == 0,
                  "catenae: a residual suppressor's analysis segment is a power of two of hops, 4 at least");
    static_assert(AnalysisBlocks * Hop <= 8192,
                  "catenae: a residual suppressor's analysis segment is at most 8192 frames, its window's table");
    static_assert(fft_accepts_constant<detail::suppressor_real_t<S>>(AnalysisBlocks * Hop),
                  "catenae: a residual suppressor's segment is a length this build's transform takes");

  public:
    using input_port                            = port<S, Refs + 2 * Mics>; ///< refs, residuals, estimates
    using output_port                           = port<S, Mics>;            ///< a send per microphone
    using design_type                           = residual_suppressor_design<S, Hop, AnalysisBlocks>; ///< what it runs
    using spec_type                             = typename design_type::spec_type;         ///< what from_spec() takes
    using real                                  = detail::suppressor_real_t<S>;            ///< its arithmetic
    using reading_type                          = residual_suppressor_reading<real, Mics>; ///< what it reports
    static constexpr std::size_t references     = Refs;                                    ///< its references
    static constexpr std::size_t microphones    = Mics;                                    ///< its microphones
    static constexpr std::size_t hop_frames     = Hop;                                     ///< its hop
    static constexpr std::size_t segment_frames = AnalysisBlocks * Hop;                    ///< its analysis segment

  private:
    using value_type   = storage_t<S>;
    using complex_type = complex<real>;
    using numbers_type = residual_suppressor_numbers<real>;

    static constexpr std::size_t k_in      = Refs + 2 * Mics;      // channels in
    static constexpr std::size_t k_n       = AnalysisBlocks * Hop; // the segment
    static constexpr std::size_t k_bins    = k_n / 2 + 1;          // a spectrum's
    static constexpr std::size_t k_scratch = fft_scratch_size<real>(k_n);

  public:
    static constexpr ratio       rate_ratio{1, 1};                                      ///< 1:1
    static constexpr std::size_t input_group = Hop;                                     ///< a hop
    static constexpr ratio       max_shortfall{static_cast<std::uint32_t>(Hop - 1), 1}; ///< waiting
    static constexpr ratio       max_lead{0, 1};                                        ///< never ahead
    static constexpr std::size_t output_quantum    = Hop;                               ///< a hop whole
    static constexpr bool        is_in_place       = false;                             ///< it bursts
    static constexpr bool        has_exact_latency = false;                             ///< tap 0 unmatched
    static constexpr ratio       exact_latency{0, 1};                                   ///< none stated

    /// What one instance remembers.
    struct state {
        std::array<value_type, k_in * Hop>                  held;           ///< this hop's frames so far, interleaved
        std::array<real, Mics * k_n>                        residual;       ///< each microphone's residual segment
        std::array<real, Mics * k_n>                        estimate;       ///< its estimate's
        std::array<complex_type, Mics * k_bins>             cross;          ///< D conj(Yhat), smoothed
        std::array<real, Mics * k_bins>                     mic_power;      ///< |D|^2, smoothed
        std::array<real, Mics * k_bins>                     echo_power;     ///< |Yhat|^2, smoothed
        std::array<real, Mics * k_bins>                     residual_power; ///< |E|^2, smoothed
        std::array<real, Mics * k_bins>                     leakage;        ///< each bin's
        std::array<real, Mics * k_bins>                     gain;           ///< each bin's, smoothed
        std::array<std::uint32_t, Mics * k_bins>            certified;      ///< a low bin's certified hops
        std::array<real, Mics * k_bins>                     floor_power;    ///< |E|^2 smoothed for the floor
        std::array<real, Mics * k_bins>                     minimum;        ///< its minimum this window
        std::array<real, Mics * k_bins>                     previous;       ///< and the window before's
        std::array<detail::suppressor_counters<real>, Mics> counters;       ///< each microphone's
        real                                                floor;          ///< the receive tracker's
        std::uint64_t                                       hops;           ///< processed since reset
        std::uint32_t                                       count;          ///< frames in `held`, below Hop
        std::uint32_t                                       window_count;   ///< hops into this window
        bool                                                receive_active; ///< the guard's last reading
    };

    /// What a call needs.
    using workspace =
        detail::suppressor_workspace<complex_type, k_bins, typename fft_plan<real>::scratch_type, k_scratch>;

    /// A suppressor running `design`.
    explicit constexpr residual_suppressor(const design_type& design) noexcept
    : m_design(design) {}

    /// The suppressor of `design_type::from_spec(spec)`, or its status. Outside the audio path.
    static expected<residual_suppressor, status> from_spec(const spec_type& spec) noexcept {
        return made<residual_suppressor>(design_type::from_spec(spec));
    }

    /// The design it runs.
    constexpr const design_type& design() const noexcept {
        return m_design;
    }

    /// A new design, applied from the next hop. Between calls only; it cannot fail.
    constexpr void set_design(const design_type& design) noexcept {
        m_design = design;
    }

    /// Everything to its start, as MuTap's: segments and spectra at 0, each leakage 1, each gain
    /// at the floor, no minimum this window and 0 the window before's, so no fill until a window
    /// has passed; each microphone's noise from the seed, its guard at 1, no latch.
    void reset(state& st) const noexcept {
        static_assert(!format_traits<S>::is_fixed_point,
                      "catenae: a residual suppressor's arithmetic is float or double");
        const numbers_type& n = m_design.numbers();
        // Member by member, so that no temporary of the state's size is made on the stack.
        std::fill(st.held.begin(), st.held.end(), value_type{});
        std::fill(st.residual.begin(), st.residual.end(), real(0));
        std::fill(st.estimate.begin(), st.estimate.end(), real(0));
        std::fill(st.cross.begin(), st.cross.end(), complex_type{real(0), real(0)});
        std::fill(st.mic_power.begin(), st.mic_power.end(), real(0));
        std::fill(st.echo_power.begin(), st.echo_power.end(), real(0));
        std::fill(st.residual_power.begin(), st.residual_power.end(), real(0));
        std::fill(st.leakage.begin(), st.leakage.end(), real(1));
        std::fill(st.gain.begin(), st.gain.end(), n.suppression_floor);
        std::fill(st.certified.begin(), st.certified.end(), 0u);
        std::fill(st.floor_power.begin(), st.floor_power.end(), real(0));
        std::fill(st.minimum.begin(), st.minimum.end(), std::numeric_limits<real>::infinity());
        std::fill(st.previous.begin(), st.previous.end(), real(0));
        for (std::size_t m = 0; m < Mics; ++m) {
            st.counters[m] = {real(0), real(1), 0u, detail::xorshift32_start(n.seed, m), false, false};
        }
        st.floor          = real(0);
        st.hops           = 0;
        st.count          = 0;
        st.window_count   = 0;
        st.receive_active = false;
    }

    /// The frames into the hop; each hop, when its last frame arrives, out whole.
    std::size_t run(state& st, workspace& ws, span<const value_type> in, span<value_type> out) const noexcept {
        static_assert(!format_traits<S>::is_fixed_point,
                      "catenae: a residual suppressor's arithmetic is float or double");
        const std::size_t frames = in.size() / k_in;
        if constexpr (detail::k_audit_level) {
            detail::check_audit(st.count < Hop, check::invariant);
            detail::check_audit(out.size() >= outputs_for(st, frames) * Mics, check::index_out_of_range);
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
                hop(st, ws, to + written * Mics);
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

    /// `{Hop, Hop}`: the gain filter's taps run from 0 to 2 Hop - 1 about tap Hop.
    stage_latency latency() const noexcept {
        return {static_cast<float>(Hop), static_cast<float>(Hop)};
    }

    /// (tail_hops + 1) Hop - 1: the last hop whose segment holds a frame written, then the hops the
    /// comfort fill takes to fall below the residue, as the design counts them.
    std::size_t tail_frames() const noexcept {
        return (static_cast<std::size_t>(m_design.numbers().tail_hops) + 1) * Hop - 1;
    }

    /// The same, as exact.
    std::size_t practical_tail_frames() const noexcept {
        return tail_frames();
    }

    /// 2^-20 with the comfort noise, the fill's level past the tail for an input within full
    /// scale; none without, the gains acting on zeros.
    float flush_residue() const noexcept {
        return m_design.numbers().comfort_noise ? 0x1p-20f : 0.0f;
    }

    /// Each microphone's reading, the hops processed and the guard's last reading: between calls,
    /// or from a copy.
    static reading_type reading(const state& st) noexcept {
        reading_type r{};
        for (std::size_t m = 0; m < Mics; ++m) {
            const detail::suppressor_counters<real>&      c = st.counters[m];
            residual_suppressor_microphone_reading<real>& o = r.microphones[m];
            o.explained                                     = c.explained;
            o.guard                                         = c.guard;
            o.latched                                       = c.latched;
            o.non_finite                                    = c.non_finite;
        }
        r.hops           = st.hops;
        r.receive_active = st.receive_active;
        return r;
    }

  private:
    /// 2/N, MuTap's transform's inverse scale, an exact power of two.
    static constexpr real k_scale = real(2) / real(k_n);

    /// The forward over a frame, its bins then held as MuTap's: conjugated, DC and Nyquist real.
    static void forward(complex_type* frame, workspace& ws) noexcept {
        constexpr auto                   plan = fft_plan<real>::template of<k_n>();
        const span<complex_type, k_bins> bins(frame, k_bins);
        if constexpr (k_scratch > 0) {
            plan.forward(bins, span<typename fft_plan<real>::scratch_type, k_scratch>(ws.scratch));
        }
        else {
            static_cast<void>(ws);
            plan.forward(bins);
        }
        frame[0].im       = real(0);
        frame[k_n / 2].im = real(0);
        for (std::size_t k = 1; k < k_n / 2; ++k) {
            frame[k].im = -frame[k].im;
        }
    }

    /// The inverse of a frame held as MuTap's, to its N values times 2/N.
    static void inverse(complex_type* frame, workspace& ws) noexcept {
        constexpr auto                   plan = fft_plan<real>::template of<k_n>();
        const span<complex_type, k_bins> bins(frame, k_bins);
        frame[0].im       = real(0);
        frame[k_n / 2].im = real(0);
        for (std::size_t k = 1; k < k_n / 2; ++k) {
            frame[k].im = -frame[k].im;
        }
        int e = 0;
        if constexpr (k_scratch > 0) {
            e = plan.inverse(bins, span<typename fft_plan<real>::scratch_type, k_scratch>(ws.scratch));
        }
        else {
            static_cast<void>(ws);
            e = plan.inverse(bins);
        }
        detail::check_audit(e == 1, check::invariant);
        static_cast<void>(e);
        for (std::size_t i = 0; i < k_n / 2; ++i) {
            frame[i].re *= k_scale;
            frame[i].im *= k_scale;
        }
    }

    /// Microphone m's spectra in the state.
    static detail::suppressor_spectra<real> spectra(state& st, std::size_t m) noexcept {
        const std::size_t at = m * k_bins;
        return {st.cross.data() + at,          st.mic_power.data() + at,   st.echo_power.data() + at,
                st.residual_power.data() + at, st.leakage.data() + at,     st.gain.data() + at,
                st.certified.data() + at,      st.floor_power.data() + at, st.minimum.data() + at,
                st.previous.data() + at};
    }

    /// One hop: the receive guard's reading of the references while a microphone's guard is
    /// unlatched, then each microphone's send, then the minima's window.
    void hop(state& st, workspace& ws, value_type* out) const noexcept {
        const numbers_type& n    = m_design.numbers();
        bool                open = false;
        for (std::size_t m = 0; m < Mics; ++m) {
            open = open || !st.counters[m].latched;
        }
        real power = real(0);
        if (n.guard_loss < real(1) && open) {
            power             = detail::suppressor_power<real>(st.held.data(), Hop, k_in, Refs);
            st.receive_active = detail::suppressor_receive<real>(st.floor, power, n.activity_ratio);
        }
        for (std::size_t m = 0; m < Mics; ++m) {
            send(st, ws, m, power, out);
        }
        st.window_count += 1;
        if (st.window_count >= n.floor_window) {
            st.window_count = 0;
            for (std::size_t m = 0; m < Mics; ++m) {
                detail::suppressor_rotate<real>(st.minimum.data() + m * k_bins, st.previous.data() + m * k_bins,
                                                k_bins);
            }
        }
        st.hops += 1;
    }

    /// Microphone m's hop: its segments slid on, its estimate, its gains and their filter, its send
    /// with the comfort fill, and its guard.
    void send(state& st, workspace& ws, std::size_t m, real power, value_type* out) const noexcept {
        const numbers_type&                n        = m_design.numbers();
        detail::suppressor_counters<real>& c        = st.counters[m];
        real* const                        residual = st.residual.data() + m * k_n;
        real* const                        estimate = st.estimate.data() + m * k_n;
        std::copy(residual + Hop, residual + k_n, residual);
        std::copy(estimate + Hop, estimate + k_n, estimate);
        for (std::size_t i = 0; i < Hop; ++i) {
            residual[k_n - Hop + i] = st.held[i * k_in + Refs + m];
            estimate[k_n - Hop + i] = st.held[i * k_in + Refs + Mics + m];
        }
        detail::suppressor_frames<real>(detail::suppressor_window<real, k_n>::values(), residual, estimate,
                                        ws.plain.data(), ws.mic.data(), ws.echo.data(), k_n);
        forward(ws.plain.data(), ws);
        forward(ws.mic.data(), ws);
        forward(ws.echo.data(), ws);
        // A non-finite residual or estimate reaches its windowed sum, the DC bin, whatever the gains'
        // clamps then make of it: on Hexagon it does not reach the gains.
        const bool spoiled = !detail::suppressor_finite(ws.plain[0].re) || !detail::suppressor_finite(ws.echo[0].re);
        const detail::suppressor_spectra<real> s = spectra(st, m);
        c.explained = detail::suppressor_estimate<real>(ws.mic.data(), ws.echo.data(), s, k_bins, n);

        // The gains' zero-phase response, cut to 2 Hop taps about tap Hop, and its spectrum.
        detail::suppressor_gain_frame<real>(s.gain, ws.echo.data(), k_bins);
        inverse(ws.echo.data(), ws);
        detail::suppressor_taps<real>(ws.echo.data(), ws.mic.data(), k_n, Hop);
        forward(ws.mic.data(), ws);
        // A non-finite gain, leakage or estimator reaches every kept tap and so the DC bin.
        c.non_finite = c.non_finite || spoiled || !detail::suppressor_finite(ws.mic[0].re + power);

        detail::suppressor_apply<real>(ws.plain.data(), ws.mic.data(), s, c.noise, k_bins, n);
        inverse(ws.plain.data(), ws);

        const bool                applied = guard(c, n, st.receive_active);
        const complex_type* const sent    = ws.plain.data() + (k_n - Hop) / 2;
        for (std::size_t i = 0; i < Hop; ++i) {
            const real v      = (i % 2) == 0 ? sent[i / 2].re : sent[i / 2].im;
            out[i * Mics + m] = applied ? v * c.guard : v;
        }
    }

    /// A microphone's guard: the latch first, as MuTap's chain does, then, where it is guarded and
    /// not latched, its gain halfway to its target. @return whether the gain applies this hop.
    static bool guard(detail::suppressor_counters<real>& c, const numbers_type& n, bool receive) noexcept {
        if (!c.latched) {
            if (c.explained > n.converge_ratio) {
                c.converge_count += 1;
                c.latched = c.converge_count >= n.converge_hold;
            }
            else {
                c.converge_count = 0;
            }
        }
        const bool applied = n.guard_loss < real(1) && !c.latched;
        if (applied) {
            c.guard = detail::suppressor_guard_step<real>(c.guard, receive ? n.guard_loss : real(1));
        }
        return applied;
    }

    design_type m_design;
};


CATENAE_END_FFT_NAMESPACE


/// A residual suppressor is a stage.
template <typename S, std::size_t Refs, std::size_t Mics, std::size_t Hop, std::size_t AnalysisBlocks>
struct is_stage<residual_suppressor<S, Refs, Mics, Hop, AnalysisBlocks>> : std::true_type {};


CATENAE_END_NAMESPACE

#endif // CATENAE_RESIDUAL_SUPPRESSOR_H
