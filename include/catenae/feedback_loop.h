/// @file feedback_loop.h
/// @brief `feedback_loop`: a canceller and a forward chain closed around a loudspeaker-to-microphone
/// path, the feeds written back as the canceller's references.
///
/// A feedback canceller is placed in a loop: what the loudspeakers play returns to the microphones,
/// and the canceller removes it with the feeds as its references. `feedback_loop<Canceller, Forward,
/// MaxDelay, Aux>` gathers a hop of B frames of microphones (and `Aux` channels that reach the
/// feeds without passing the canceller), and each hop, in order: reads the reference, the feeds of
/// B + d frames ago, from a ring of `MaxDelay + B` frames, d the design's delay; runs the canceller
/// on the references and the microphones; runs `Forward` on its references, residuals and estimates,
/// writing the feeds; scales them by the canceller's howl guard's bus gain, where it has one; mixes
/// in the aux channels by the design's `mix_design`; and writes the feeds out and into the ring. It
/// is frame-synchronous, a FIFO primed with B - 1 frames of silence, as `steady` makes a
/// segmented stage. Its design's `closed` set false opens the loop: then the canceller is frozen
/// and bypassed, `Forward` reading silence as the references, each microphone as its residual and
/// no estimate, and the loop is `Forward` behind a delay, whose tail it reports; a closed loop runs
/// on its own model of the room with its microphones silent, so a caller opens it before a flush.
/// `from_spec()` takes the delay in seconds and writes the loop period, B + d frames and
/// `Forward`'s nominal latency, into the canceller's design for its guard's detector;
/// `set_design()` writes it again. MuTap's
/// `afc_chain.h`, carried at c6ce7a7 (NOTICE.md), its bus gain after the whole of `Forward`. Several
/// feeds are several references: shifted alike they are one signal, whose sum the canceller finds and
/// not each path, and shifted apart they hold less than one feed on music and a held note, the
/// coupled Kalman core recovering part of it on the held note. Each core's feedback preset leaves its
/// protection against a jump in the near end off, so a talker who pauses into a quiet microphone
/// throws the loop off under its limit; the Kalman core's transient floor or the NLMS core's gates hold it.
///
/// | Contract   |                                                                                         |
/// |------------|-----------------------------------------------------------------------------------------|
/// | Ports      | `port<S, Mics + Aux>` in: the microphones, then the aux channels; `port<S, R>` out      |
/// | Parts      | a `canceller` of R references, hop B; `Forward` from `port<S, R + 2 Mics>` to           |
/// |            | `port<S, R>`, 1:1, frame-synchronous or a segmented stage whose group divides B, no control |
/// | Ratio      | 1:1, in place, input group 1                                                            |
/// | Configured | a `feedback_loop_design<S, R, Aux>`: the delay, at most `MaxDelay`, the aux's mix and   |
/// |            | `closed`, with the canceller and `Forward`; `set_design()` between calls                |
/// | Size       | its 512 bytes follow the canceller's and `Forward`'s, as a holder's                     |
/// | State      | the canceller's, `Forward`'s and the aux mix's, the ring, the hop gathered, the FIFO    |
/// | Workspace  | the canceller's and `Forward`'s, and a hop of each signal between them                  |
/// | Latency    | nominal B - 1 and `Forward`'s, `Forward`'s deviation; no exact latency: a recursion     |
/// | Tail       | open, B - 1 and `Forward`'s, its residue `Forward`'s; closed, none: open it to flush    |
/// | Reaching   | `canceller()`, `forward()`, `canceller_state()`, `forward_state()`; events through them |
/// | Refuses    | `invalid_argument`: a rate not above 0, a delay not finite or below 0; `out_of_range`:  |
/// |            | a delay past `MaxDelay`; a table's delay past it, `check::table_rejected`               |
/// | Formats    | the canceller's, float and double                                                       |
/// | Limits     | the direct path's alignment, two microphones, a plate, a shift's place, several feeds,  |
/// |            | a talker who pauses                                                                     |
///
/// Its requirements, @reqref{CAT-FEEDBACK-LOOP-001} to @reqref{CAT-FEEDBACK-LOOP-023}, are in
/// `requirements/feedback_loop.sdoc`, its limits @reqref{CAT-FEEDBACK-LOOP-009} to
/// @reqref{CAT-FEEDBACK-LOOP-023}.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_FEEDBACK_LOOP_H
#define CATENAE_FEEDBACK_LOOP_H

#include "catenae/canceller.h"
#include "catenae/mix.h"
#include "catenae/stage.h"

CATENAE_BEGIN_NAMESPACE


/// What a loop is asked for: its rate, the delay of its reference beyond a hop in seconds,
/// the aux channels' mix into the feeds, and whether it is closed.
template <typename S, std::size_t Feeds, std::size_t Aux>
struct feedback_loop_spec {
    S                         sample_rate; ///< hertz, above 0
    S                         delay;       ///< seconds, 0 or above: the round trip, less a hop and a margin
    mix_design<S, Aux, Feeds> aux;         ///< `Feeds` rows of `Aux`
    bool                      closed;      ///< false: the canceller frozen and bypassed

    /// A copy with this `sample_rate`.
    constexpr feedback_loop_spec with_sample_rate(S value) const noexcept {
        return with(*this, &feedback_loop_spec::sample_rate, value);
    }

    /// A copy with this `delay`.
    constexpr feedback_loop_spec with_delay(S value) const noexcept {
        return with(*this, &feedback_loop_spec::delay, value);
    }

    /// A copy with this `aux`.
    constexpr feedback_loop_spec with_aux(const mix_design<S, Aux, Feeds>& value) const noexcept {
        return with(*this, &feedback_loop_spec::aux, value);
    }

    /// A copy with this `closed`.
    constexpr feedback_loop_spec with_closed(bool value) const noexcept {
        return with(*this, &feedback_loop_spec::closed, value);
    }
};


/// Without aux channels.
template <typename S, std::size_t Feeds>
struct feedback_loop_spec<S, Feeds, 0> {
    S    sample_rate; ///< hertz, above 0
    S    delay;       ///< seconds, 0 or above: the round trip, less a hop and a margin
    bool closed;      ///< false: the canceller frozen and bypassed

    /// A copy with this `sample_rate`.
    constexpr feedback_loop_spec with_sample_rate(S value) const noexcept {
        return with(*this, &feedback_loop_spec::sample_rate, value);
    }

    /// A copy with this `delay`.
    constexpr feedback_loop_spec with_delay(S value) const noexcept {
        return with(*this, &feedback_loop_spec::delay, value);
    }

    /// A copy with this `closed`.
    constexpr feedback_loop_spec with_closed(bool value) const noexcept {
        return with(*this, &feedback_loop_spec::closed, value);
    }
};


/// What a loop runs: its delay in frames, the aux channels' mix and whether it is closed. An
/// aggregate, what `feedback_loop<...>::design()` returns and `set_design()` takes.
template <typename S, std::size_t Feeds, std::size_t Aux>
struct feedback_loop_design {
    std::uint32_t             delay;  ///< frames beyond a hop, at most the loop's `MaxDelay`
    mix_design<S, Aux, Feeds> aux;    ///< `Feeds` rows of `Aux`
    bool                      closed; ///< false: the canceller frozen and bypassed

    /// A copy with this `delay`.
    constexpr feedback_loop_design with_delay(std::uint32_t value) const noexcept {
        return with(*this, &feedback_loop_design::delay, value);
    }

    /// A copy with this `aux`.
    constexpr feedback_loop_design with_aux(const mix_design<S, Aux, Feeds>& value) const noexcept {
        return with(*this, &feedback_loop_design::aux, value);
    }

    /// A copy with this `closed`.
    constexpr feedback_loop_design with_closed(bool value) const noexcept {
        return with(*this, &feedback_loop_design::closed, value);
    }
};


/// Without aux channels.
template <typename S, std::size_t Feeds>
struct feedback_loop_design<S, Feeds, 0> {
    std::uint32_t delay;  ///< frames beyond a hop, at most the loop's `MaxDelay`
    bool          closed; ///< false: the canceller frozen and bypassed

    /// A copy with this `delay`.
    constexpr feedback_loop_design with_delay(std::uint32_t value) const noexcept {
        return with(*this, &feedback_loop_design::delay, value);
    }

    /// A copy with this `closed`.
    constexpr feedback_loop_design with_closed(bool value) const noexcept {
        return with(*this, &feedback_loop_design::closed, value);
    }
};


namespace detail {

    /// The aux channels' mix's state, or nothing.
    template <typename S, std::size_t Feeds, std::size_t Aux>
    struct loop_aux_state {
        state_of<mix<S, Aux, Feeds>> ramp; ///< the mix's
    };

    template <typename S, std::size_t Feeds>
    struct loop_aux_state<S, Feeds, 0> {};

    /// A hop of the aux channels and their mix, or nothing.
    template <typename V, std::size_t Hop, std::size_t Feeds, std::size_t Aux>
    struct loop_aux_workspace {
        std::array<V, Hop * Aux>   in;    ///< the hop's aux channels
        std::array<V, Hop * Feeds> mixed; ///< their mix
    };

    template <typename V, std::size_t Hop, std::size_t Feeds>
    struct loop_aux_workspace<V, Hop, Feeds, 0> {};

} // namespace detail


CATENAE_BEGIN_FFT_NAMESPACE


/// A `Canceller` and a `Forward` chain closed around a loudspeaker path: microphones and `Aux`
/// channels in, the feeds out, the feeds of `B + d` frames ago the canceller's references, `d` at
/// most `MaxDelay`.
template <typename Canceller, typename Forward, std::size_t MaxDelay, std::size_t Aux = 0>
class feedback_loop {
    using canceller_traits = stage_traits<Canceller>;
    using forward_traits   = stage_traits<Forward>;
    using format           = typename canceller_traits::input_port::format;

    static constexpr std::size_t k_refs    = Canceller::references;
    static constexpr std::size_t k_mics    = Canceller::microphones;
    static constexpr std::size_t k_hop     = Canceller::hop_frames;
    static constexpr std::size_t k_mid     = k_refs + 2 * k_mics; // the canceller's output, Forward's input
    static constexpr std::size_t k_in      = k_mics + Aux;        // the loop's input
    static constexpr std::size_t k_ring    = MaxDelay + k_hop;    // the ring's frames
    static constexpr std::size_t k_fifo    = 2 * k_hop - 1;       // the FIFO's frames
    static constexpr bool        k_guarded = !std::is_same<typename Canceller::guard_type, no_guard>::value;

    static_assert(canceller_traits::input_group == k_hop, "catenae: a feedback_loop's canceller works in hops");
    static_assert(std::is_same<typename forward_traits::input_port, port<format, k_mid>>::value,
                  "catenae: feedback_loop<>'s Forward reads the canceller's references, residuals and estimates");
    static_assert(std::is_same<typename forward_traits::output_port, port<format, k_refs>>::value,
                  "catenae: feedback_loop<>'s Forward writes one channel per feed, the canceller's references");
    static_assert(!forward_traits::has_controls, "catenae: feedback_loop<> carries no control");
    static_assert(forward_traits::rate_ratio == (ratio{1, 1}), "catenae: feedback_loop<>'s Forward is 1:1");
    static_assert(k_hop % forward_traits::input_group == 0 && k_hop % forward_traits::output_quantum == 0
                      && forward_traits::max_lead == (ratio{0, 1})
                      && forward_traits::max_shortfall
                             < (ratio{static_cast<std::uint32_t>(forward_traits::input_group), 1}),
                  "catenae: feedback_loop<>'s Forward is frame-synchronous or a hop stage whose group divides the "
                  "canceller's, so that fed a hop it writes one");
    static_assert(k_ring <= 0xFFFFFFFFu, "catenae: feedback_loop<>'s ring holds fewer than 2^32 frames");

  public:
    using input_port  = port<format, k_in>;                        ///< the microphones, then the aux channels
    using output_port = port<format, k_refs>;                      ///< the feeds
    using design_type = feedback_loop_design<format, k_refs, Aux>; ///< what it runs
    using spec_type   = feedback_loop_spec<format, k_refs, Aux>;   ///< what from_spec() takes

  private:
    using value_type = typename output_port::value_type;
    using aux_mix    = std::conditional_t<(Aux > 0), mix<format, (Aux > 0 ? Aux : 1), k_refs>, void>;

  public:
    static constexpr ratio       rate_ratio{1, 1};                   ///< 1:1
    static constexpr std::size_t input_group = 1;                    ///< frame by frame
    static constexpr ratio       max_shortfall{0, 1};                ///< never behind
    static constexpr ratio       max_lead{0, 1};                     ///< never ahead
    static constexpr std::size_t output_quantum    = 1;              ///< a frame at a time
    static constexpr bool        is_in_place       = k_in == k_refs; ///< a frame is gathered before one is written
    static constexpr bool        has_exact_latency = false;          ///< a recursion around an adapting estimate
    static constexpr std::size_t max_delay         = MaxDelay;       ///< the most frames d may be

    /// What one instance remembers.
    struct state {
        state_of<Canceller>                         canceller; ///< the canceller's
        state_of<Forward>                           forward;   ///< Forward's
        detail::loop_aux_state<format, k_refs, Aux> aux;       ///< the aux mix's ramp
        std::array<value_type, k_ring * k_refs>     ring;      ///< the feeds, a frame per row
        std::array<value_type, k_hop * k_in>        gathered;  ///< the hop so far
        std::array<value_type, k_fifo * k_refs>     fifo;      ///< the feeds owed
        std::uint32_t                               head;      ///< the ring's next frame
        std::uint32_t                               count;     ///< frames gathered
        std::uint32_t                               read;      ///< the FIFO's next frame out
        std::uint32_t                               held;      ///< frames in the FIFO: B - 1 - count
    };

    /// What one call needs.
    struct workspace {
        workspace_of<Canceller>                                    canceller; ///< the canceller's
        workspace_of<Forward>                                      forward;   ///< Forward's
        std::array<value_type, k_hop*(k_refs + k_mics)>            into;      ///< the canceller's input
        std::array<value_type, k_hop * k_mid>                      between;   ///< its output, Forward's input
        std::array<value_type, k_hop * k_refs>                     feeds;     ///< Forward's output
        detail::loop_aux_workspace<value_type, k_hop, k_refs, Aux> aux;       ///< the aux hop and its mix
    };

    /// The loop of `design` around `canceller` and `forward`, the canceller's design as it is; a
    /// delay past `MaxDelay` fails `check::table_rejected`.
    constexpr feedback_loop(const design_type& design, const Canceller& canceller, const Forward& forward) noexcept
    : m_design(design)
    , m_canceller(canceller)
    , m_forward(forward) {
        check_always(design.delay <= MaxDelay, check::table_rejected);
    }

    /// The loop of `spec` around `canceller` and `forward`, the loop period written into the
    /// canceller's design, or why not. Outside the audio path.
    static expected<feedback_loop, status> from_spec(const spec_type& spec, const Canceller& canceller,
                                                     const Forward& forward) noexcept {
        const format rate  = spec.sample_rate;
        const format delay = spec.delay;
        if (!detail::guard_finite(rate) || !detail::guard_finite(delay) || !(rate > format(0))
            || !(delay >= format(0))) {
            return unexpected(status::invalid_argument);
        }
        const format frames = delay * rate + format(0.5);
        if (!(frames < static_cast<format>(MaxDelay) + format(1))) {
            return unexpected(status::out_of_range);
        }
        design_type design{};
        design.delay  = static_cast<std::uint32_t>(frames);
        design.closed = spec.closed;
        if constexpr (Aux > 0) {
            design.aux = spec.aux;
        }
        feedback_loop loop(design, canceller, forward);
        loop.write_period();
        return loop;
    }

    /// Its design.
    constexpr const design_type& design() const noexcept {
        return m_design;
    }

    /// A new design, and the loop period written again into the canceller's design: between
    /// calls. A delay past `MaxDelay` fails `check::table_rejected`. Opening the loop freezes the
    /// canceller where it is; closing it resumes it there.
    void set_design(const design_type& design) noexcept {
        check_always(design.delay <= MaxDelay, check::table_rejected);
        m_design = design;
        write_period();
    }

    /// The loop period its canceller's guard reads: B + d frames and `Forward`'s nominal latency.
    std::uint32_t loop_period() const noexcept {
        const float nominal = m_forward.latency().nominal;
        return static_cast<std::uint32_t>(k_hop + m_design.delay) + static_cast<std::uint32_t>(nominal + 0.5f);
    }

    /// Its canceller.
    constexpr const Canceller& canceller() const noexcept {
        return m_canceller;
    }

    /// Its canceller, to set its design between calls.
    constexpr Canceller& canceller() noexcept {
        return m_canceller;
    }

    /// Its forward chain.
    constexpr const Forward& forward() const noexcept {
        return m_forward;
    }

    /// Its forward chain, to set a stage's design between calls.
    constexpr Forward& forward() noexcept {
        return m_forward;
    }

    /// The canceller's part of a state: its reading, its path and its events.
    static constexpr const state_of<Canceller>& canceller_state(const state& st) noexcept {
        return st.canceller;
    }

    /// The canceller's part of a state.
    static constexpr state_of<Canceller>& canceller_state(state& st) noexcept {
        return st.canceller;
    }

    /// Forward's part of a state.
    static constexpr const state_of<Forward>& forward_state(const state& st) noexcept {
        return st.forward;
    }

    /// Forward's part of a state.
    static constexpr state_of<Forward>& forward_state(state& st) noexcept {
        return st.forward;
    }

    /// The parts at rest, the ring silent, nothing gathered, the FIFO holding B - 1 frames of
    /// silence.
    void reset(state& st) const noexcept {
        canceller_traits::reset(m_canceller, st.canceller);
        forward_traits::reset(m_forward, st.forward);
        if constexpr (Aux > 0) {
            aux_mix{m_design.aux}.reset(st.aux.ramp);
        }
        std::fill(st.ring.begin(), st.ring.end(), value_type{});
        std::fill(st.gathered.begin(), st.gathered.end(), value_type{});
        std::fill(st.fifo.begin(), st.fifo.end(), value_type{});
        st.head  = 0;
        st.count = 0;
        st.read  = 0;
        st.held  = static_cast<std::uint32_t>(k_hop - 1);
    }

    /// The frames gathered into hops, each hop's feeds into the FIFO, and as many frames out
    /// as came in.
    std::size_t run(state& st, workspace& ws, span<const value_type> in, span<value_type> out) const noexcept {
        const std::size_t frames = in.size() / k_in;
        std::size_t       done   = 0;
        while (done < frames) {
            const std::size_t n = std::min<std::size_t>(k_hop - st.count, frames - done);
            std::copy(in.data() + done * k_in, in.data() + (done + n) * k_in, st.gathered.data() + st.count * k_in);
            st.count = static_cast<std::uint32_t>(st.count + n);
            if (st.count == k_hop) {
                hop(st, ws);
                st.count = 0;
            }
            check_audit(st.held >= n, check::fifo_short);
            take(st, out.data() + done * k_refs, n);
            done += n;
        }
        return frames;
    }

    /// n frames in, n out.
    static constexpr std::size_t outputs_for(const state&, std::size_t n) noexcept {
        return n;
    }

    /// k frames out need k in.
    static constexpr std::size_t frames_needed(const state&, std::size_t k) noexcept {
        return k;
    }

    /// n, from any state.
    static constexpr std::size_t max_outputs_for(std::size_t n) noexcept {
        return n;
    }

    /// B - 1 frames and `Forward`'s nominal latency, `Forward`'s deviation: the open loop's; a
    /// closed loop adds its recursion.
    stage_latency latency() const noexcept {
        const stage_latency own = m_forward.latency();
        return {own.nominal + static_cast<float>(k_hop - 1), own.deviation};
    }

    /// The open loop's: B - 1 frames and `Forward`'s tail. A closed loop's is not a property of
    /// its parts.
    std::size_t tail_frames() const noexcept {
        return m_forward.tail_frames() + k_hop - 1;
    }

    /// The open loop's, likewise.
    std::size_t practical_tail_frames() const noexcept {
        return m_forward.practical_tail_frames() + k_hop - 1;
    }

    /// `Forward`'s: the open loop adds none.
    float flush_residue() const noexcept {
        return m_forward.flush_residue();
    }

  private:
    /// The loop period into the canceller's design.
    void write_period() noexcept {
        m_canceller.set_design(m_canceller.design().with_loop_period(loop_period()));
    }

    /// One hop: the references from the ring, the canceller or its bypass, Forward, the bus
    /// gain, the aux channels, and the feeds into the FIFO and the ring.
    void hop(state& st, workspace& ws) const noexcept {
        gather(st, ws);
        cancel(st, ws);
        const std::size_t made =
            m_forward.run(st.forward, ws.forward, span<const value_type>(ws.between), span<value_type>(ws.feeds));
        check_audit(made == k_hop, check::invariant);
        duck(st, ws);
        add_aux(st, ws);
        put(st, ws);
    }


    /// The canceller's input: each frame's references B + d frames behind it in the ring, and the
    /// gathered microphones.
    void gather(const state& st, workspace& ws) const noexcept {
        constexpr std::size_t wide = k_refs + k_mics;
        const std::size_t     back = MaxDelay - m_design.delay; // B + d behind the next frame, in the ring
        for (std::size_t k = 0; k < k_hop; ++k) {
            const std::size_t at = (std::size_t{st.head} + k + back) % k_ring;
            for (std::size_t r = 0; r < k_refs; ++r) {
                ws.into[k * wide + r] = st.ring[at * k_refs + r];
            }
            for (std::size_t m = 0; m < k_mics; ++m) {
                ws.into[k * wide + k_refs + m] = st.gathered[k * k_in + m];
            }
        }
    }


    /// The canceller's hop, or open its bypass: silent references, each microphone as its
    /// residual and no estimate.
    void cancel(state& st, workspace& ws) const noexcept {
        if (m_design.closed) {
            const std::size_t made = m_canceller.run(st.canceller, ws.canceller, span<const value_type>(ws.into),
                                                     span<value_type>(ws.between));
            check_audit(made == k_hop, check::invariant);
            return;
        }
        constexpr std::size_t wide = k_refs + k_mics;
        for (std::size_t k = 0; k < k_hop; ++k) {
            value_type* const to = ws.between.data() + k * k_mid;
            for (std::size_t r = 0; r < k_refs; ++r) {
                to[r] = value_type{};
            }
            for (std::size_t m = 0; m < k_mics; ++m) {
                to[k_refs + m]          = ws.into[k * wide + k_refs + m];
                to[k_refs + k_mics + m] = value_type{};
            }
        }
    }


    /// The guard's bus gain on the feeds, closed.
    void duck(const state& st, workspace& ws) const noexcept {
        if constexpr (k_guarded) {
            if (m_design.closed) {
                const value_type* const bus = Canceller::bus_gain(st.canceller);
                for (std::size_t k = 0; k < k_hop; ++k) {
                    for (std::size_t r = 0; r < k_refs; ++r) {
                        ws.feeds[k * k_refs + r] = bus[k] * ws.feeds[k * k_refs + r];
                    }
                }
            }
        }
        else {
            static_cast<void>(st);
            static_cast<void>(ws);
        }
    }


    /// The aux channels through their mix, onto the feeds.
    void add_aux(state& st, workspace& ws) const noexcept {
        if constexpr (Aux > 0) {
            for (std::size_t k = 0; k < k_hop; ++k) {
                for (std::size_t a = 0; a < Aux; ++a) {
                    ws.aux.in[k * Aux + a] = st.gathered[k * k_in + k_mics + a];
                }
            }
            no_workspace none{};
            static_cast<void>(aux_mix{m_design.aux}.run(st.aux.ramp, none, span<const value_type>(ws.aux.in),
                                                        span<value_type>(ws.aux.mixed)));
            for (std::size_t i = 0; i < k_hop * k_refs; ++i) {
                ws.feeds[i] = ws.feeds[i] + ws.aux.mixed[i];
            }
        }
        else {
            static_cast<void>(st);
            static_cast<void>(ws);
        }
    }


    /// The hop's feeds into the FIFO after the frames it holds, and into the ring.
    static void put(state& st, const workspace& ws) noexcept {
        check_audit(st.held + k_hop <= k_fifo, check::fifo_over);
        std::size_t at = (std::size_t{st.read} + st.held) % k_fifo;
        std::size_t to = st.head;
        for (std::size_t k = 0; k < k_hop; ++k) {
            for (std::size_t r = 0; r < k_refs; ++r) {
                st.fifo[at * k_refs + r] = ws.feeds[k * k_refs + r];
                st.ring[to * k_refs + r] = ws.feeds[k * k_refs + r];
            }
            at = at + 1 == k_fifo ? 0 : at + 1;
            to = to + 1 == k_ring ? 0 : to + 1;
        }
        st.held = static_cast<std::uint32_t>(st.held + k_hop);
        st.head = static_cast<std::uint32_t>(to);
    }

    /// n frames leave the FIFO into out.
    static void take(state& st, value_type* out, std::size_t n) noexcept {
        std::size_t at = st.read;
        for (std::size_t f = 0; f < n; ++f) {
            for (std::size_t r = 0; r < k_refs; ++r) {
                out[f * k_refs + r] = st.fifo[at * k_refs + r];
            }
            at = at + 1 == k_fifo ? 0 : at + 1;
        }
        st.read = static_cast<std::uint32_t>(at);
        st.held = static_cast<std::uint32_t>(st.held - n);
    }

    design_type       m_design;    // the delay, the aux's mix, closed
    held_t<Canceller> m_canceller; // the canceller
    held_t<Forward>   m_forward;   // the forward chain
};


CATENAE_END_FFT_NAMESPACE


template <typename Canceller, typename Forward, std::size_t MaxDelay, std::size_t Aux>
struct is_stage<feedback_loop<Canceller, Forward, MaxDelay, Aux>> : std::true_type {};

/// A loop's 512 bytes follow what it holds, as a holder's.
template <typename Canceller, typename Forward, std::size_t MaxDelay, std::size_t Aux>
struct is_chain<feedback_loop<Canceller, Forward, MaxDelay, Aux>>
: std::integral_constant<bool, is_chain<Canceller>::value || is_chain<Forward>::value> {};

/// A loop holds a view when a part does.
template <typename Canceller, typename Forward, std::size_t MaxDelay, std::size_t Aux>
struct holds_view<feedback_loop<Canceller, Forward, MaxDelay, Aux>>
: std::integral_constant<bool, holds_view<Canceller>::value || holds_view<Forward>::value
                                   || (Aux > 0
                                       && !mix_design<typename stage_traits<Canceller>::input_port::format,
                                                      (Aux > 0 ? Aux : 1), Canceller::references>::holds_by_value)> {};


CATENAE_END_NAMESPACE

#endif // CATENAE_FEEDBACK_LOOP_H
