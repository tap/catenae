/// @file steady.h
/// @brief `steady<Config>`: a bursting 1:1 configuration made frame-synchronous by a FIFO.
///
/// A `steady<Config>` wraps a configuration of ratio 1:1 that writes in bursts (a segmented stage,
/// a chain that trails or leads) and presents it frame by frame: every call of n frames writes n.
/// It runs the configuration 64 frames (`default_chunk`) at a time, and what the configuration
/// writes joins a FIFO, from which as many frames as came in leave. The FIFO is primed at reset
/// with `ceil(max_shortfall)` frames of silence, so the configuration's output arrives that many
/// frames later, and has room for `ceil(max_lead)` frames written ahead and one burst: it holds
/// `ceil(max_shortfall) + ceil(max_lead) + max_outputs_for(64)` frames. The configuration still
/// does a burst's work in the call that completes it. A stage with a control ahead of the
/// configuration's segmented stage is carried: `steady` publishes the configuration's controls and
/// hands each the frames of each piece it runs. A stage with a backing is carried too: `steady`
/// publishes the configuration's backings and `backing_sizes()`, and its trusted reset gives each.
/// Where the configuration's two ports are one type it is in place; where they differ its output
/// shares no memory with its input. With no name on it, it answers to its configuration's type and
/// to a name on that as to its own type: `stage<Config>()` reaches it. Where the configuration has
/// the whole of a design's surface the steady has it too: made from that design alone it holds the
/// configuration so made, and its `set_design()` is the configuration's. Where the configuration
/// has the `settled(state)` an `exchange` asks, the steady has it too.
///
/// | Contract   |                                                                                          |
/// |------------|------------------------------------------------------------------------------------------|
/// | Ports      | the configuration's                                                                      |
/// | Ratio      | 1:1, input group 1, around a configuration of ratio 1:1                                  |
/// | In place   | where the configuration's two ports are one type; else the output is a buffer apart      |
/// | Configured | by the configuration it wraps; `inner()` reaches it                                      |
/// | Found by   | its type, a name on it, or with no name its configuration's type or name                 |
/// | Design     | the configuration's `design_type`, `design()` and `set_design()`, whole or not at all    |
/// | State      | the configuration's, a FIFO and two counts; at rest the FIFO holds the priming (`reset`) |
/// | Workspace  | the configuration's, and one burst of its output                                         |
/// | Latency    | the configuration's plus the priming, `ceil(max_shortfall)` frames                       |
/// | Tail       | the configuration's, the priming and the lead rounded up; its residue                    |
/// | Formats    | the configuration's                                                                      |
/// | Controls   | the configuration's, carried to a stage ahead of its segmented stage                     |
/// | Backings   | the configuration's, `backing_sizes()` and each given at the chain's reset               |
/// | Limits     | it evens out the frames, not the work                                                    |
///
/// Its requirements, @reqref{CAT-STEADY-001} to @reqref{CAT-STEADY-009}, are in
/// `requirements/steady.sdoc`, its limit @reqref{CAT-STEADY-005}; what it carries of a backing is
/// @reqref{CAT-CHAIN-031}.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_STEADY_H
#define CATENAE_STEADY_H

#include "catenae/detail/settled.h"
#include "catenae/detail/views.h"
#include "catenae/fwd.h"
#include "catenae/stage.h"

CATENAE_BEGIN_NAMESPACE


namespace detail {

    /// The whole frames that cover a ratio of frames.
    constexpr std::size_t whole_frames(ratio r) noexcept {
        return (std::size_t{r.up} + r.down - 1) / r.down;
    }

    /// Nothing, and a type of its own for each configuration: a `steady` around a `steady` then has
    /// no base twice, and is the size of what it holds.
    template <typename Config>
    struct steady_base {};

} // namespace detail


/// A 1:1 configuration that writes in bursts, presented frame by frame: n frames
/// out for every n in, the configuration's worst shortfall later.
template <typename Config>
class steady : public detail::held_design<Config, detail::steady_base<Config>> {
    using inner_traits = stage_traits<Config>;
    static_assert(inner_traits::rate_ratio == (ratio{1, 1}),
                  "catenae: steady<> wraps a 1:1 configuration: it evens out frames, not rates");

  public:
    using input_port  = typename inner_traits::input_port;  ///< the configuration's
    using output_port = typename inner_traits::output_port; ///< the configuration's

  private:
    using in_views                          = detail::views<input_port>;
    using out_views                         = detail::views<output_port>;
    using out_value                         = typename output_port::value_type;
    static constexpr std::size_t k_width    = output_port::values_per_frame;
    static constexpr std::size_t k_piece    = default_chunk;
    static constexpr std::size_t k_primed   = detail::whole_frames(inner_traits::max_shortfall);
    static constexpr std::size_t k_ahead    = detail::whole_frames(inner_traits::max_lead);
    static constexpr std::size_t k_burst    = Config::max_outputs_for(k_piece);
    static constexpr std::size_t k_capacity = k_primed + k_ahead + k_burst;
    static_assert(k_capacity <= 0xFFFFFFFFu, "catenae: steady<>'s FIFO holds fewer than 2^32 frames");

  public:
    static constexpr ratio       rate_ratio{1, 1};    ///< 1:1
    static constexpr std::size_t input_group = 1;     ///< frame by frame
    static constexpr ratio       max_shortfall{0, 1}; ///< never behind
    static constexpr ratio       max_lead{0, 1};      ///< never ahead
    static constexpr std::size_t output_quantum = 1;  ///< a frame at a time

    /// In place when the two ports are one type: each piece is read before it is written.
    static constexpr bool is_in_place = std::is_same<input_port, output_port>::value;

    /// When the configuration's is.
    static constexpr bool has_exact_latency = inner_traits::has_exact_latency;

    /// The configuration's exact latency and the priming; 0 when it has none.
    static constexpr ratio exact_latency =
        has_exact_latency ? inner_traits::exact_latency + ratio{static_cast<std::uint32_t>(k_primed), 1} : ratio{0, 1};

    /// The frames of silence the FIFO starts with: what this adds to the latency.
    static constexpr std::size_t added_latency_frames = k_primed;

    /// The configuration's state, the FIFO, where it is read, and how many frames it holds.
    struct state {
        state_of<Config>                            inner; ///< the configuration's own
        std::array<out_value, k_capacity * k_width> fifo;  ///< circular, a frame per row
        std::uint32_t                               read;  ///< the frame the next call pays out first
        std::uint32_t                               held;  ///< frames waiting; the priming at rest
    };

    /// The configuration's workspace and one burst of its output.
    struct workspace {
        workspace_of<Config>                     inner; ///< the configuration's own
        std::array<out_value, k_burst * k_width> burst; ///< what one piece wrote
    };

    /// Wraps this configuration.
    explicit constexpr steady(const Config& configuration) noexcept
    : m_inner(configuration) {}

    /// Wraps the configuration a design makes, where the configuration has the whole of a design's
    /// surface: the one its own constructor makes from that design alone. The design is given as its
    /// own type, with no conversion.
    template <typename D, std::enable_if_t<detail::is_design_of<D, Config>::value, int> = 0>
    explicit constexpr steady(const D& design) noexcept(std::is_nothrow_constructible<Config, const D&>::value)
    : m_inner(Config(design)) {}

    /// The configuration it wraps.
    constexpr const Config& inner() const noexcept {
        return m_inner;
    }

    /// The configuration it wraps, to change a parameter between calls.
    constexpr Config& inner() noexcept {
        return m_inner;
    }

    /// The configuration's design, where it has the whole of a design's surface.
    template <typename C                                                                                    = Config,
              std::enable_if_t<std::is_same<C, Config>::value && detail::has_design_surface<C>::value, int> = 0>
    constexpr decltype(auto) design() const noexcept {
        return m_inner.design();
    }

    /// A new design for the configuration, where it has that surface: the configuration's own
    /// `set_design()`, which keeps what its design does not hold. Between calls only.
    template <typename C                                                                                    = Config,
              std::enable_if_t<std::is_same<C, Config>::value && detail::has_design_surface<C>::value, int> = 0>
    constexpr void set_design(const typename C::design_type& design) noexcept {
        m_inner.set_design(design);
    }

    /// Whether the configuration's part of `st` reads the design the configuration holds alone,
    /// where the configuration answers: what an `exchange` asks. The FIFO holds samples, no design.
    template <typename C                                                                                      = Config,
              std::enable_if_t<std::is_same<C, Config>::value && detail::k_says_settled<C, state_of<C>>, int> = 0>
    constexpr bool settled(const state& st) const noexcept {
        return m_inner.settled(st.inner);
    }

    /// The configuration's part of a state.
    static constexpr const state_of<Config>& inner_state(const state& st) noexcept {
        return st.inner;
    }

    /// The configuration's part of a state.
    static constexpr state_of<Config>& inner_state(state& st) noexcept {
        return st.inner;
    }

    /// The configuration at rest, and the FIFO holding the priming as silence.
    void reset(state& st) const noexcept {
        reset_backings(st); // the trusted reset with none: what holds no backing takes none
    }

    /// The configuration's backings, each with the stage it backs.
    using backings = typename inner_traits::backings;

    /// The trusted reset with every backing of its chain's: the configuration takes the views that
    /// name its stages, and the FIFO holds the priming as silence.
    template <typename... Bs>
    void reset_backings(state& st, const Bs&... bs) const noexcept {
        detail::reset_member(m_inner, st.inner, bs...);
        std::fill(st.fifo.begin(), st.fifo.end(), out_value{});
        st.read = 0;
        st.held = static_cast<std::uint32_t>(k_primed);
    }

    /// Each backing's size, in the order of `backings`.
    auto backing_sizes() const noexcept {
        return detail::backing_sizes_of(m_inner);
    }

    /// The configuration's controls, each with the stage it drives: a stage ahead of the
    /// segmented stage takes one, which the configuration's own type admits (CAT-STEADY-006).
    using controls = typename inner_traits::controls;

    /// The configuration a piece at a time; what it writes joins the FIFO, and as many
    /// frames as came in leave it. Each control and a key are handed the frames its piece is.
    template <typename... Cs, std::enable_if_t<detail::k_spans_are<controls, Cs...>, int> = 0>
    std::size_t run(state& st, workspace& ws, typename input_port::input_view in, typename output_port::output_view out,
                    Cs... cs) const noexcept {
        return run_pieces(st, ws, in, out, std::index_sequence_for<Cs...>{}, cs...);
    }

  private:
    template <std::size_t... K, typename... Cs>
    std::size_t run_pieces(state& st, workspace& ws, typename input_port::input_view in,
                           typename output_port::output_view out, std::index_sequence<K...>, Cs... cs) const noexcept {
        constexpr auto    w      = detail::entry_widths<controls>::k_value; // a key's channels a frame
        const std::size_t frames = in_views::frames(in);
        static_cast<void>(w);
        std::size_t done = 0;
        while (done < frames) {
            const std::size_t n = std::min(k_piece, frames - done);
            const std::size_t made =
                m_inner.run(st.inner, ws.inner, in_views::slice(in, done, n),
                            out_views::out_of(ws.burst.data(), k_burst, k_burst), cs.subspan(done * w[K], n * w[K])...);
            check_audit(made <= k_burst, check::outputs_exceeded);
            // Never further ahead than the lead, so the burst fits; never further behind
            // than the shortfall the FIFO was primed with, so it holds the n frames owed.
            check_audit(st.held + made <= k_capacity, check::fifo_over);
            check_audit(st.held + made >= n, check::fifo_short);
            put(st, ws, made);
            take(st, out, done, n);
            done += n;
        }
        return frames;
    }

  public:
    /// The same with every control held and a key silent: what a flush runs.
    template <bool Has = inner_traits::has_key || inner_traits::has_controls, std::enable_if_t<Has, int> = 0>
    std::size_t run_held(state& st, workspace& ws, typename input_port::input_view in,
                         typename output_port::output_view out) const noexcept {
        const std::size_t frames = in_views::frames(in);
        std::size_t       done   = 0;
        while (done < frames) {
            const std::size_t n    = std::min(k_piece, frames - done);
            const std::size_t made = m_inner.run_held(st.inner, ws.inner, in_views::slice(in, done, n),
                                                      out_views::out_of(ws.burst.data(), k_burst, k_burst));
            check_audit(made <= k_burst, check::outputs_exceeded);
            check_audit(st.held + made <= k_capacity, check::fifo_over);
            check_audit(st.held + made >= n, check::fifo_short);
            put(st, ws, made);
            take(st, out, done, n);
            done += n;
        }
        return frames;
    }

    /// The latency of what is ahead of the stage `T` inside the configuration, where `T` takes a
    /// control: the FIFO comes after it, so it adds none.
    template <typename T>
    stage_latency latency_before() const noexcept {
        if constexpr (inner_traits::publishes_members) {
            return m_inner.template latency_before<T>();
        }
        else {
            return stage_latency{0.0f, 0.0f}; // the configuration is the stage
        }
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

    /// The configuration's latency and the priming.
    stage_latency latency() const noexcept {
        const stage_latency own = m_inner.latency();
        return {own.nominal + static_cast<float>(k_primed), own.deviation};
    }

    /// The configuration's tail, then the FIFO emptied: the priming, and the frames a
    /// configuration that leads wrote ahead.
    std::size_t tail_frames() const noexcept {
        return m_inner.tail_frames() + k_primed + k_ahead;
    }

    /// The configuration's practical tail, then the FIFO emptied.
    std::size_t practical_tail_frames() const noexcept {
        return m_inner.practical_tail_frames() + k_primed + k_ahead;
    }

    /// The configuration's: the FIFO adds none.
    float flush_residue() const noexcept {
        return m_inner.flush_residue();
    }

  private:
    /// The burst joins the FIFO after the frames it holds.
    static void put(state& st, const workspace& ws, std::size_t made) noexcept {
        std::size_t at = (std::size_t{st.read} + st.held) % k_capacity;
        for (std::size_t f = 0; f < made; ++f) {
            for (std::size_t v = 0; v < k_width; ++v) {
                if constexpr (detail::k_is_planar<output_port>) {
                    st.fifo[at * k_width + v] = ws.burst[v * k_burst + f];
                }
                else {
                    st.fifo[at * k_width + v] = ws.burst[f * k_width + v];
                }
            }
            at = at + 1 == k_capacity ? 0 : at + 1;
        }
        st.held = static_cast<std::uint32_t>(st.held + made);
    }

    /// n frames leave the FIFO into out, from frame `from`.
    static void take(state& st, typename output_port::output_view out, std::size_t from, std::size_t n) noexcept {
        std::size_t at = st.read;
        for (std::size_t f = 0; f < n; ++f) {
            for (std::size_t v = 0; v < k_width; ++v) {
                if constexpr (detail::k_is_planar<output_port>) {
                    out[v][from + f] = st.fifo[at * k_width + v];
                }
                else {
                    out[(from + f) * k_width + v] = st.fifo[at * k_width + v];
                }
            }
            at = at + 1 == k_capacity ? 0 : at + 1;
        }
        st.read = static_cast<std::uint32_t>(at);
        st.held = static_cast<std::uint32_t>(st.held - n);
    }

    held_t<Config> m_inner; // the configuration: all this holds
};


/// `steady{c}` wraps c.
template <typename Config>
steady(Config) -> steady<Config>;

template <typename Config>
struct is_stage<steady<Config>> : std::true_type {};

/// steady<> is the size of the configuration it wraps, and exempt from a stage's where that is.
template <typename Config>
struct is_size_exempt<steady<Config>> : is_size_exempt<Config> {};

/// steady<> holds a view when the configuration it wraps does.
template <typename Config>
struct holds_view<steady<Config>> : holds_view<Config> {};


namespace detail {

    /// A chain finds a steady by its configuration's type or name too. The controls it publishes are
    /// the configuration's own entries, which either finds already.
    template <typename T, typename Config>
    struct holds_a<T, steady<Config>> : is_or_named<T, Config> {};

} // namespace detail


CATENAE_END_NAMESPACE

#endif // CATENAE_STEADY_H
