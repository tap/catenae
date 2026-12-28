/// @file parallel.h
/// @brief `parallel<A, B, Align>`: two chains on two groups of one port's channels.
///
/// A `parallel` runs arm A on the first of an audio port's channels and arm B on the rest, each on
/// its own channels as it would run alone, a chunk at a time, and writes their outputs side by
/// side. Each arm is frame-synchronous, and the two run at one ratio. Aligned by type
/// (`align::by_type`, the default), each arm's exact latency is a whole number of frames, and a
/// fixed delay the types size holds back the arm that is ahead by the difference. Aligned by the
/// caller (`align::by_caller`), for an arm with no exact latency such as a designed recursive
/// filter, it inserts no delay, and the caller places a `delay` in an arm by hand. An arm's
/// backings are carried: `parallel` publishes A's and then B's, and `backing_sizes()` in that order.
///
/// | Contract   |                                                                                                   |
/// |------------|---------------------------------------------------------------------------------------------------|
/// | Ports      | in, A's channels then B's; out, A's output channels then B's; audio, one format and layout a side |
/// | Ratio      | the arms' L/1, input group 1; in place when its two ports are one type and L is 1                 |
/// | Configured | by its two arms; `arm<0>()` and `arm<1>()` reach them                                             |
/// | State      | the arms' states and the aligning delay's line (`reset`)                                          |
/// | Workspace  | the arms' workspaces and a chunk of each arm's input and output                                   |
/// | Latency    | `by_type`: the larger arm's, exactly; `by_caller`: not exact, the later arm's nominal             |
/// | Tail       | each arm's with the frames the delay on its output holds, the larger; the larger residue          |
/// | Formats    | the arms', one on each side                                                                       |
/// | Size       | the arms': each is held to a stage's 512 bytes, and the pair is not                               |
/// | Backings   | A's and then B's, with `backing_sizes()`; each given at the chain's reset                         |
///
/// Its requirements, @reqref{CAT-PARALLEL-001} to @reqref{CAT-PARALLEL-005}, are in
/// `requirements/parallel.sdoc`; what it carries of a backing is @reqref{CAT-CHAIN-031}.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_PARALLEL_H
#define CATENAE_PARALLEL_H

#include "catenae/detail/residue.h"
#include "catenae/detail/views.h"
#include "catenae/fwd.h"
#include "catenae/stage.h"

CATENAE_BEGIN_NAMESPACE


namespace detail {

    /// The frames a fixed delay holds, and nothing at all when it holds none: a
    /// std::array of 0 is not plain storage everywhere (MSVC's initialises its element).
    template <typename T, std::size_t N>
    struct delay_line {
        std::array<T, N> values; ///< the last N values, circular
    };

    template <typename T>
    struct delay_line<T, 0> {};

} // namespace detail


/// Arm A on the first of a port's channels and arm B on the rest, side by side;
/// with `align::by_type` their latencies aligned by a delay the types size.
template <typename A, typename B, align Align>
class parallel {
    using traits_a = stage_traits<A>;
    using traits_b = stage_traits<B>;
    using a_in     = detail::port_facts<typename traits_a::input_port>;
    using b_in     = detail::port_facts<typename traits_b::input_port>;
    using a_out    = detail::port_facts<typename traits_a::output_port>;
    using b_out    = detail::port_facts<typename traits_b::output_port>;
    static_assert(a_in::k_kind == signal_kind::audio && b_in::k_kind == signal_kind::audio
                      && a_out::k_kind == signal_kind::audio && b_out::k_kind == signal_kind::audio,
                  "catenae: parallel<> splits the channels of an audio port");
    static_assert(traits_a::is_frame_synchronous && traits_b::is_frame_synchronous,
                  "catenae: parallel<>'s arms are frame-synchronous: wrap a bursting arm in steady<>");
    static_assert(traits_a::rate_ratio == traits_b::rate_ratio, "catenae: parallel<>'s arms run at one ratio");
    static_assert(!stage_traits<A>::has_key && !stage_traits<B>::has_key, "catenae: parallel<> carries no key");
    static_assert(!stage_traits<A>::has_controls && !stage_traits<B>::has_controls,
                  "catenae: parallel<> carries no control: give the stage the branches' channels");
    static_assert(std::is_same<typename a_in::format, typename b_in::format>::value
                      && a_in::k_arrangement == b_in::k_arrangement,
                  "catenae: parallel<>'s arms read one sample format and one layout");
    static_assert(std::is_same<typename a_out::format, typename b_out::format>::value
                      && a_out::k_arrangement == b_out::k_arrangement,
                  "catenae: parallel<>'s arms write one sample format and one layout");
    static_assert(Align == align::by_caller || (traits_a::has_exact_latency && traits_b::has_exact_latency),
                  "catenae: parallel<> aligns arms whose latency is exact; beside an arm whose latency is not, "
                  "write parallel<A, B, align::by_caller> and place a delay");
    static_assert(Align == align::by_caller
                      || (reduce(traits_a::exact_latency).down == 1 && reduce(traits_b::exact_latency).down == 1),
                  "catenae: parallel<> aligns by whole frames: each arm's exact latency is a whole number of frames");

    static constexpr std::size_t k_a_in      = a_in::k_channels;
    static constexpr std::size_t k_b_in      = b_in::k_channels;
    static constexpr std::size_t k_a_out     = a_out::k_channels;
    static constexpr std::size_t k_b_out     = b_out::k_channels;
    static constexpr std::size_t k_up        = reduce(traits_a::rate_ratio).up; // frame-synchronous: L/1
    static constexpr std::size_t k_piece     = default_chunk;
    static constexpr std::size_t k_latency_a = Align == align::by_type ? reduce(traits_a::exact_latency).up : 0;
    static constexpr std::size_t k_latency_b = Align == align::by_type ? reduce(traits_b::exact_latency).up : 0;
    static constexpr bool        k_delays_a  = k_latency_a < k_latency_b; // the arm that is ahead waits
    static constexpr std::size_t k_delay     = k_delays_a ? k_latency_b - k_latency_a : k_latency_a - k_latency_b;
    static constexpr std::size_t k_delayed_channels = k_delays_a ? k_a_out : k_b_out;
    static_assert(k_delay <= 0xFFFFFFFFu, "catenae: parallel<>'s aligning delay is below 2^32 frames");

  public:
    /// A's input channels, then B's.
    using input_port = port<typename a_in::format, k_a_in + k_b_in, a_in::k_arrangement>;

    /// A's output channels, then B's.
    using output_port = port<typename a_out::format, k_a_out + k_b_out, a_out::k_arrangement>;

  private:
    using in_value                     = typename input_port::value_type;
    using out_value                    = typename output_port::value_type;
    using a_in_views                   = detail::views<typename traits_a::input_port>;
    using b_in_views                   = detail::views<typename traits_b::input_port>;
    using a_out_views                  = detail::views<typename traits_a::output_port>;
    using b_out_views                  = detail::views<typename traits_b::output_port>;
    using in_views                     = detail::views<input_port>;
    static constexpr bool k_planar_in  = detail::k_is_planar<input_port>;
    static constexpr bool k_planar_out = detail::k_is_planar<output_port>;

  public:
    static constexpr ratio       rate_ratio  = reduce(traits_a::rate_ratio); ///< the arms'
    static constexpr std::size_t input_group = 1;                            ///< frame by frame
    static constexpr ratio       max_shortfall{0, 1};                        ///< never behind
    static constexpr ratio       max_lead{0, 1};                             ///< never ahead
    static constexpr std::size_t output_quantum = k_up;                      ///< L frames a frame

    /// In place when the two ports are one type and the ratio is 1:1: a chunk is read before
    /// it is written.
    static constexpr bool is_in_place = std::is_same<input_port, output_port>::value && k_up == 1;

    /// Exact when the types align the arms.
    static constexpr bool has_exact_latency = Align == align::by_type;

    /// The larger arm's latency, in output frames; 0 when not exact.
    static constexpr ratio exact_latency{
        static_cast<std::uint32_t>(k_latency_a > k_latency_b ? k_latency_a : k_latency_b), 1};

    /// The arms' states, and the line of the delay on the arm that is ahead.
    struct state {
        state_of<A>                                                 a;     ///< A's own
        state_of<B>                                                 b;     ///< B's own
        detail::delay_line<out_value, k_delay * k_delayed_channels> line;  ///< the delay's last frames
        std::uint32_t                                               write; ///< the frame the next replaces
    };

    /// The arms' workspaces, and a chunk of each arm's input and output.
    struct workspace {
        workspace_of<A>                                 a;     ///< A's own
        workspace_of<B>                                 b;     ///< B's own
        std::array<in_value, k_piece * k_a_in>          a_in;  ///< A's channels of a chunk
        std::array<in_value, k_piece * k_b_in>          b_in;  ///< B's channels of a chunk
        std::array<out_value, k_piece * k_up * k_a_out> a_out; ///< what A wrote
        std::array<out_value, k_piece * k_up * k_b_out> b_out; ///< what B wrote
    };

    /// Arm a on the first channels, b on the rest.
    constexpr parallel(const A& a, const B& b) noexcept
    : m_a(a)
    , m_b(b) {}

    /// Arm I's configuration: 0 is A, 1 is B.
    template <std::size_t I>
    constexpr const auto& arm() const noexcept {
        static_assert(I < 2, "catenae: parallel<> has two arms, 0 and 1");
        if constexpr (I == 0) {
            return m_a;
        }
        else {
            return m_b;
        }
    }

    /// Arm I's configuration, to change a parameter between calls.
    template <std::size_t I>
    constexpr auto& arm() noexcept {
        static_assert(I < 2, "catenae: parallel<> has two arms, 0 and 1");
        if constexpr (I == 0) {
            return m_a;
        }
        else {
            return m_b;
        }
    }

    /// Each arm at rest, and the delay's line silent.
    void reset(state& st) const noexcept {
        reset_backings(st); // the trusted reset with none: what holds no backing takes none
    }

    /// The arms' backings, each with the stage it backs.
    using backings = typename detail::concat_backings<typename traits_a::backings, typename traits_b::backings>::type;

    /// The trusted reset with every backing of its chain's: each arm takes the views that name its
    /// stages, and the delay's line is silent.
    template <typename... Bs>
    void reset_backings(state& st, const Bs&... bs) const noexcept {
        detail::reset_member(m_a, st.a, bs...);
        detail::reset_member(m_b, st.b, bs...);
        if constexpr (k_delay > 0) {
            std::fill(st.line.values.begin(), st.line.values.end(), out_value{});
        }
        st.write = 0;
    }

    /// Each backing's size, the first arm's and then the second's, in the order of `backings`.
    auto backing_sizes() const noexcept {
        return detail::join_sizes(detail::backing_sizes_of(m_a), detail::backing_sizes_of(m_b));
    }

    /// A chunk at a time: each arm on its channels, the one ahead delayed, both written out.
    std::size_t run(state& st, workspace& ws, typename input_port::input_view in,
                    typename output_port::output_view out) const noexcept {
        const std::size_t frames = in_views::frames(in);
        std::size_t       done   = 0;
        while (done < frames) {
            const std::size_t n = std::min(k_piece, frames - done);
            gather<k_a_in, 0>(in, done, n, ws.a_in.data());
            gather<k_b_in, k_a_in>(in, done, n, ws.b_in.data());
            constexpr std::size_t cap    = k_piece * k_up;
            const std::size_t     made_a = m_a.run(st.a, ws.a, a_in_views::in_of(ws.a_in.data(), k_piece, n),
                                                   a_out_views::out_of(ws.a_out.data(), cap, cap));
            const std::size_t     made_b = m_b.run(st.b, ws.b, b_in_views::in_of(ws.b_in.data(), k_piece, n),
                                                   b_out_views::out_of(ws.b_out.data(), cap, cap));
            // Frame-synchronous arms write n L frames, every call (the traits' promise).
            check_audit(made_a == n * k_up && made_b == n * k_up, check::invariant);
            if constexpr (k_delay > 0) {
                delay_ahead(st, k_delays_a ? ws.a_out.data() : ws.b_out.data(), n * k_up);
            }
            scatter<k_a_out, 0>(ws.a_out.data(), out, done * k_up, n * k_up);
            scatter<k_b_out, k_a_out>(ws.b_out.data(), out, done * k_up, n * k_up);
            done += n;
        }
        return frames * k_up;
    }

    /// n L, from any state.
    static constexpr std::size_t outputs_for(const state&, std::size_t n) noexcept {
        return n * k_up;
    }

    /// The fewest frames that write k.
    static constexpr std::size_t frames_needed(const state&, std::size_t k) noexcept {
        return (k + k_up - 1) / k_up;
    }

    /// n L.
    static constexpr std::size_t max_outputs_for(std::size_t n) noexcept {
        return n * k_up;
    }

    /// by_type: the larger arm's, aligned. by_caller: the later arm's nominal, and a
    /// deviation that reaches the earlier one.
    stage_latency latency() const noexcept {
        stage_latency a = m_a.latency();
        stage_latency b = m_b.latency();
        if constexpr (k_delay > 0) {
            (k_delays_a ? a : b).nominal += static_cast<float>(k_delay);
        }
        const float last_arm  = a.nominal > b.nominal ? a.nominal : b.nominal;
        const float first_arm = a.nominal > b.nominal ? b.nominal : a.nominal;
        const float widest    = a.deviation > b.deviation ? a.deviation : b.deviation;
        return {last_arm, widest + (last_arm - first_arm)};
    }

    /// The larger of each arm's tail and what the delay on its output holds.
    std::size_t tail_frames() const noexcept {
        return longer(m_a.tail_frames(), m_b.tail_frames());
    }

    /// The same, from the practical tails.
    std::size_t practical_tail_frames() const noexcept {
        return longer(m_a.practical_tail_frames(), m_b.practical_tail_frames());
    }

    /// The larger of the arms' residues, by their bits (CAT-CHAIN-018).
    float flush_residue() const noexcept {
        return detail::larger_residue(detail::residue_of(m_a), detail::residue_of(m_b));
    }

  private:
    /// Where frame f, channel c of an arm's chunk of `cap` frames lies.
    template <bool Planar, std::size_t Channels>
    static constexpr std::size_t slot(std::size_t cap, std::size_t f, std::size_t c) noexcept {
        return Planar ? c * cap + f : f * Channels + c;
    }

    /// Channels [First, First + Count) of input frames [from, from + n) into an arm's chunk.
    template <std::size_t Count, std::size_t First>
    static void gather(typename input_port::input_view in, std::size_t from, std::size_t n, in_value* block) noexcept {
        for (std::size_t f = 0; f < n; ++f) {
            for (std::size_t c = 0; c < Count; ++c) {
                if constexpr (k_planar_in) {
                    block[slot<true, Count>(k_piece, f, c)] = in[First + c][from + f];
                }
                else {
                    block[slot<false, Count>(k_piece, f, c)] = in[(from + f) * (k_a_in + k_b_in) + First + c];
                }
            }
        }
    }

    /// An arm's chunk of n frames into output channels [First, First + Count) from frame `at`.
    template <std::size_t Count, std::size_t First>
    static void scatter(const out_value* block, typename output_port::output_view out, std::size_t at,
                        std::size_t n) noexcept {
        constexpr std::size_t cap = k_piece * k_up;
        for (std::size_t f = 0; f < n; ++f) {
            for (std::size_t c = 0; c < Count; ++c) {
                if constexpr (k_planar_out) {
                    out[First + c][at + f] = block[slot<true, Count>(cap, f, c)];
                }
                else {
                    out[(at + f) * (k_a_out + k_b_out) + First + c] = block[slot<false, Count>(cap, f, c)];
                }
            }
        }
    }

    /// The arm that is ahead, n frames of its chunk through the delay's line.
    static void delay_ahead(state& st, out_value* block, std::size_t n) noexcept {
        constexpr std::size_t cap = k_piece * k_up;
        std::size_t           at  = st.write;
        for (std::size_t f = 0; f < n; ++f) {
            for (std::size_t c = 0; c < k_delayed_channels; ++c) {
                out_value&      value                       = block[slot<k_planar_out, k_delayed_channels>(cap, f, c)];
                const out_value arriving                    = value;
                value                                       = st.line.values[at * k_delayed_channels + c];
                st.line.values[at * k_delayed_channels + c] = arriving;
            }
            at = at + 1 == k_delay ? 0 : at + 1;
        }
        st.write = static_cast<std::uint32_t>(at);
    }

    /// The larger of the arms' tails, each with the input frames its delay holds.
    static constexpr std::size_t longer(std::size_t a, std::size_t b) noexcept {
        constexpr std::size_t held = (k_delay + k_up - 1) / k_up;
        const std::size_t     ta   = a + (k_delay > 0 && k_delays_a ? held : 0);
        const std::size_t     tb   = b + (k_delay > 0 && !k_delays_a ? held : 0);
        return ta > tb ? ta : tb;
    }

    held_t<A> m_a; // the arms: all this holds
    held_t<B> m_b;
};


/// `parallel{a, b}` aligns the two by their types.
template <typename A, typename B>
parallel(A, B) -> parallel<A, B>;

template <typename A, typename B, align Align>
struct is_stage<parallel<A, B, Align>> : std::true_type {};

/// parallel<> holds its two arms and nothing else: each is held to a stage's size, and the pair is not.
template <typename A, typename B, align Align>
struct is_size_exempt<parallel<A, B, Align>> : std::true_type {};


/// parallel<> holds a view when either arm does.
template <typename A, typename B, align Align>
struct holds_view<parallel<A, B, Align>> : std::integral_constant<bool, holds_view<A>::value || holds_view<B>::value> {
};


CATENAE_END_NAMESPACE

#endif // CATENAE_PARALLEL_H
