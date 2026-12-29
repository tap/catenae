/// @file each_band.h
/// @brief `each_band<Stages...>`: a stage a band, over a port that carries the bands side by side.
///
/// It runs its first stage on the first of an audio port's channels, its second on the next and so
/// on, each on its own channels as it would run alone, and writes their outputs side by side in the
/// same order. It is `parallel` with one level in place of nested ones, its output nested
/// `parallel`s' bit for bit, for any count of stages from one; a stage may be a chain, may change
/// its count of channels and may change the rate. It is what stands between a `crossover` and a
/// `band_sum` (`catenae/multiband.h`), and knows nothing of either: a band is a stage and its
/// channels.
///
/// A chunk at a time, and in it a band at a time: the band's channels are gathered into one buffer
/// of the workspace, the band runs, and what it wrote is put in its channels of the output. The
/// buffers are the widest band's and the bands take them in turn, so they do not grow with the count
/// of bands; a planar side is not copied.
///
/// `each_band` aligns by type, as `parallel` does: every band's latency is exact and a whole number
/// of frames, and a band ahead of the latest waits, on its output, for the difference. A band whose
/// latency is not exact, a designed recursive filter among them, does not compile there:
/// `each_band_by_caller` delays nothing, and the caller places a `delay` in a band by hand.
///
/// A band is reached as a chain's stage is, `stage<I>()`, `stage<T>()` and `stage_state<T>(state)`,
/// and by the library's functions over them. A chain's own lookup ends at the holder, so a band is
/// two hops from the chain: `apply_design<low>(stage<1>(chain), design)`.
///
/// | Contract   |                                                                                           |
/// |------------|-------------------------------------------------------------------------------------------|
/// | Ports      | in, the bands' input channels in order; out, their output channels; one format a side     |
/// | Ratio      | the bands' L/1, input group 1                                                             |
/// | In place   | L of 1, one port type and no band that changes its channels; planar, every band in place  |
/// | Configured | by its stages, all it holds                                                               |
/// | State      | the stages' states and the aligning delays' lines (`reset`)                               |
/// | Workspace  | the stages' workspaces, and a chunk of the widest band's input and output                 |
/// | Latency    | `each_band`: the latest band's, exactly; `_by_caller`: not exact, the latest's nominal    |
/// | Tail       | the longest of each band's with the frames its wait holds; the largest residue            |
/// | Formats    | the bands', one on each side                                                              |
/// | Size       | the bands': each is held to a stage's 512 bytes, and the holder is not                    |
/// | Backings   | the bands' in order, with `backing_sizes()`; each given at the chain's reset              |
/// | Refuses    | a key or a control in a band                                                              |
/// | Limits     | every wait is in the state; a tail with no end, beside a wait, wraps                      |
///
/// Its requirements, @reqref{CAT-EACH-BAND-001} to @reqref{CAT-EACH-BAND-013}, are in
/// `requirements/each_band.sdoc`, its limits from @reqref{CAT-EACH-BAND-012}.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_EACH_BAND_H
#define CATENAE_EACH_BAND_H

#include <tuple>

#include "catenae/detail/residue.h"
#include "catenae/detail/views.h"
#include "catenae/fwd.h"
#include "catenae/stage.h"

CATENAE_BEGIN_NAMESPACE


namespace detail {

    /// `N` values, and nothing at all when there is none: a std::array of 0 is not plain storage
    /// everywhere (parallel.h says where).
    template <typename V, std::size_t N>
    struct band_values {
        std::array<V, N> values;
    };

    template <typename V>
    struct band_values<V, 0> {};

    /// The largest of some counts, 0 of none.
    template <std::size_t N>
    constexpr std::size_t largest_of(const std::array<std::size_t, N>& counts) noexcept {
        std::size_t most = 0;
        for (const std::size_t n : counts) {
            most = n > most ? n : most;
        }
        return most;
    }

    /// Where each of `counts` starts when they lie end to end; the last is their sum.
    template <std::size_t N>
    constexpr std::array<std::size_t, N + 1> starts_of(const std::array<std::size_t, N>& counts) noexcept {
        std::array<std::size_t, N + 1> at{};
        for (std::size_t i = 0; i < N; ++i) {
            at[i + 1] = at[i] + counts[i];
        }
        return at;
    }

    /// A stage's port's channels, 0 for one that is not audio.
    template <typename Port>
    inline constexpr std::size_t k_audio_channels =
        port_facts<Port>::k_kind == signal_kind::audio ? port_facts<Port>::k_channels : 0;

    /// Whether two audio ports carry one format in one layout.
    template <typename P, typename Q>
    inline constexpr bool k_alike = std::is_same<typename port_facts<P>::format, typename port_facts<Q>::format>::value
                                    && port_facts<P>::k_arrangement == port_facts<Q>::k_arrangement;

    /// Band `I`'s type, a count past the last refused in the holder's own words and not a tuple's.
    template <std::size_t I, typename... Stages>
    struct band_at {
        static_assert(I < sizeof...(Stages), "catenae: stage<I>(): this each_band<> has fewer bands");
        static constexpr std::size_t k_index = I < sizeof...(Stages) ? I : 0;
        using type                           = std::tuple_element_t<k_index, std::tuple<Stages...>>;
    };

    /// The one band that answers to `T`, by the rule a chain finds its stages by: its type, its
    /// name, or, where it has no name, what it holds. A band found by what it holds is not found
    /// where a backing named `T` is another band's, so `T` is one band to a lookup and to a reset.
    /// In a band holder's own words, each refusal alone.
    template <typename T, typename... Stages>
    struct band_answering {
        static constexpr std::size_t k_count = count_among<T, Stages...>();
        static_assert(!k_found_two_ways<T, Stages...>,
                      "catenae: stage<T>(): T is the type or the name of one band of this each_band<>, and an emit, "
                      "overlay, steady or tap without a name holds a T, or a stage named T: give the holder a "
                      "name (catenae/named.h)");
        static_assert(k_count != 0,
                      "catenae: stage<T>(): this each_band<> has no band of type T, none named T, and no emit, "
                      "overlay, steady or tap without a name that holds a T, or a stage named T");
        static_assert(k_count <= 1, "catenae: stage<T>(): this each_band<> has more than one band of type T, named T, "
                                    "or holding a T or a stage named T: reach it by position, or give each a name "
                                    "(catenae/named.h)");
        static constexpr std::size_t k_index = k_count == 1 ? first_among<T, Stages...>() : 0;
        using type                           = std::tuple_element_t<k_index, std::tuple<Stages...>>;

        static constexpr std::size_t k_backed = member_backed<T, Stages...>();
        static_assert(k_count != 1 || count_by_name<T, Stages...>() != 0 || k_backed == sizeof...(Stages)
                          || k_backed == k_index,
                      "catenae: stage<T>(): an emit, overlay, steady or tap without a name holds a T, or a stage "
                      "named T, and a backing named T is another band's of this each_band<>: give the holder a "
                      "name (catenae/named.h)");
    };

} // namespace detail


/// What a band holder is, aligned either way: everything but the template's own name.
template <align Align, typename... Stages>
class each_band_body {
    static constexpr std::size_t k_count = sizeof...(Stages);
    template <std::size_t I>
    using stage_t = std::tuple_element_t<I, std::tuple<Stages...>>;
    template <std::size_t I>
    using traits_t = stage_traits<stage_t<I>>;
    using in_0     = detail::port_facts<typename traits_t<0>::input_port>;
    using out_0    = detail::port_facts<typename traits_t<0>::output_port>;

    static_assert((is_stage<Stages>::value && ...), "catenae: each_band<>'s bands are stages");
    static_assert(((detail::port_facts<typename stage_traits<Stages>::input_port>::k_kind == signal_kind::audio
                    && detail::port_facts<typename stage_traits<Stages>::output_port>::k_kind == signal_kind::audio)
                   && ...),
                  "catenae: each_band<> splits the channels of an audio port");
    static_assert((stage_traits<Stages>::is_frame_synchronous && ...),
                  "catenae: each_band<>'s bands are frame-synchronous: wrap a bursting band in steady<>");
    static_assert(((stage_traits<Stages>::rate_ratio == traits_t<0>::rate_ratio) && ...),
                  "catenae: each_band<>'s bands run at one ratio");
    static_assert(!(stage_traits<Stages>::has_key || ...),
                  "catenae: each_band<> carries no key: a stage in a band hears its own band alone");
    static_assert(!(stage_traits<Stages>::has_controls || ...),
                  "catenae: each_band<> carries no control: a stage in a band moves by its design, between calls");
    static_assert((detail::k_alike<typename stage_traits<Stages>::input_port, typename traits_t<0>::input_port> && ...),
                  "catenae: each_band<>'s bands read one sample format and one layout");
    static_assert((detail::k_alike<typename stage_traits<Stages>::output_port, typename traits_t<0>::output_port>
                   && ...),
                  "catenae: each_band<>'s bands write one sample format and one layout");
    static_assert(Align == align::by_caller || (stage_traits<Stages>::has_exact_latency && ...),
                  "catenae: each_band<> aligns bands whose latency is exact; with a band whose latency is not, write "
                  "each_band_by_caller<...> and place a delay");
    static_assert(Align == align::by_caller || ((reduce(stage_traits<Stages>::exact_latency).down == 1) && ...),
                  "catenae: each_band<> aligns by whole frames: each band's exact latency is a whole number of frames");

    static constexpr bool        k_by_type = Align == align::by_type;
    static constexpr std::size_t k_up      = reduce(traits_t<0>::rate_ratio).up; // frame-synchronous: L/1
    static constexpr std::size_t k_piece   = default_chunk;

    using counts_type                     = std::array<std::size_t, k_count>;
    static constexpr counts_type k_in_ch  = {{detail::k_audio_channels<typename stage_traits<Stages>::input_port>...}};
    static constexpr counts_type k_out_ch = {{detail::k_audio_channels<typename stage_traits<Stages>::output_port>...}};
    static constexpr std::array<std::size_t, k_count + 1> k_in_at  = detail::starts_of(k_in_ch);
    static constexpr std::array<std::size_t, k_count + 1> k_out_at = detail::starts_of(k_out_ch);

    /// Each band's exact latency in output frames, 0 where the caller aligns them.
    static constexpr counts_type k_latency = {
        {(k_by_type ? std::size_t{reduce(stage_traits<Stages>::exact_latency).up} : std::size_t{0})...}};
    static constexpr std::size_t k_latest = detail::largest_of(k_latency);

    /// The frames band b waits for the latest.
    static constexpr std::size_t held_of(std::size_t b) noexcept {
        return k_latest - k_latency[b];
    }

    /// The values each band's delay holds, and which of the write positions is its.
    static constexpr counts_type line_values() noexcept {
        counts_type n{};
        for (std::size_t b = 0; b < k_count; ++b) {
            n[b] = held_of(b) * k_out_ch[b];
        }
        return n;
    }

    static constexpr counts_type line_ones() noexcept {
        counts_type n{};
        for (std::size_t b = 0; b < k_count; ++b) {
            n[b] = held_of(b) != 0 ? 1 : 0;
        }
        return n;
    }

    static constexpr std::array<std::size_t, k_count + 1> k_line_at  = detail::starts_of(line_values());
    static constexpr std::array<std::size_t, k_count + 1> k_write_at = detail::starts_of(line_ones());

  public:
    /// The bands' input channels, in order.
    using input_port = port<typename in_0::format, k_in_at[k_count], in_0::k_arrangement>;

    /// The bands' output channels, in order.
    using output_port = port<typename out_0::format, k_out_at[k_count], out_0::k_arrangement>;

    static constexpr std::size_t bands = k_count; ///< how many stages it runs

    /// Where band b's channels start in the input port.
    static constexpr std::size_t input_channel(std::size_t b) noexcept {
        return k_in_at[b];
    }

    /// Where band b's channels start in the output port.
    static constexpr std::size_t output_channel(std::size_t b) noexcept {
        return k_out_at[b];
    }

  private:
    using in_value                     = typename input_port::value_type;
    using out_value                    = typename output_port::value_type;
    using in_view                      = typename input_port::input_view;
    using out_view                     = typename output_port::output_view;
    using in_views                     = detail::views<input_port>;
    static constexpr bool k_planar_in  = detail::k_is_planar<input_port>;
    static constexpr bool k_planar_out = detail::k_is_planar<output_port>;

    static constexpr bool keeps_channels() noexcept {
        for (std::size_t b = 0; b < k_count; ++b) {
            if (k_in_ch[b] != k_out_ch[b]) {
                return false;
            }
        }
        return true;
    }

    /// The channels of the widest band that reads the input's buffer: one that runs in place reads
    /// the output's.
    static constexpr std::size_t widest_input() noexcept {
        constexpr std::array<bool, k_count> in_place = {{stage_traits<Stages>::is_in_place...}};
        std::size_t                         most     = 0;
        for (std::size_t b = 0; b < k_count; ++b) {
            if (!in_place[b] && k_in_ch[b] > most) {
                most = k_in_ch[b];
            }
        }
        return k_planar_in ? 0 : most;
    }

    static constexpr std::size_t k_in_buffer  = widest_input();
    static constexpr std::size_t k_out_buffer = k_planar_out ? 0 : detail::largest_of(k_out_ch);

  public:
    static constexpr ratio       rate_ratio  = reduce(traits_t<0>::rate_ratio); ///< the bands'
    static constexpr std::size_t input_group = 1;                               ///< frame by frame
    static constexpr ratio       max_shortfall{0, 1};                           ///< never behind
    static constexpr ratio       max_lead{0, 1};                                ///< never ahead
    static constexpr std::size_t output_quantum = k_up;                         ///< L frames a frame

    /// In place when the two ports are one type, the ratio is 1:1 and no band changes its channel
    /// count: band b's output is then where its input was, and each band is read before it is
    /// written. (`parallel` gathers both arms first and so needs less.) Planar, a band runs over
    /// the port's own spans, so each must run in place itself.
    static constexpr bool is_in_place = std::is_same<input_port, output_port>::value && k_up == 1 && keeps_channels()
                                        && (!k_planar_in || (stage_traits<Stages>::is_in_place && ...));

    /// Exact when the types align the bands.
    static constexpr bool has_exact_latency = k_by_type;

    /// The latest band's latency, in output frames; 0 when not exact.
    static constexpr ratio exact_latency{static_cast<std::uint32_t>(k_latest), 1};

    /// The bands' states, and the lines of the bands that wait.
    struct state {
        detail::pack<state_of<Stages>...>                       bands; ///< each band's own
        detail::band_values<out_value, k_line_at[k_count]>      lines; ///< each delay's last frames, end to end
        detail::band_values<std::uint32_t, k_write_at[k_count]> write; ///< the frame each replaces next
    };

    /// The bands' workspaces, and a chunk of the widest band's channels in and out.
    struct workspace {
        detail::pack<workspace_of<Stages>...>                         bands; ///< each band's own
        detail::band_values<in_value, k_piece * k_in_buffer>          in;    ///< a band's channels of a chunk
        detail::band_values<out_value, k_piece * k_up * k_out_buffer> out;   ///< what a band wrote, or runs over
    };

    /// These stages, the first on the first channels.
    explicit constexpr each_band_body(const Stages&... stages) noexcept
    : m_stages(detail::packed(stages...)) {}

    /// Band I's stage.
    template <std::size_t I>
    constexpr const typename detail::band_at<I, Stages...>::type& stage() const noexcept {
        return detail::pack_at<detail::band_at<I, Stages...>::k_index>::get(m_stages);
    }

    /// Band I's stage, to change a parameter between calls.
    template <std::size_t I>
    constexpr typename detail::band_at<I, Stages...>::type& stage() noexcept {
        return detail::pack_at<detail::band_at<I, Stages...>::k_index>::get(m_stages);
    }

    /// The stage of the one band of type `T` or named `T`.
    template <typename T>
    constexpr const typename detail::band_answering<T, Stages...>::type& stage() const noexcept {
        return detail::pack_at<detail::band_answering<T, Stages...>::k_index>::get(m_stages);
    }

    /// The stage of the one band of type `T` or named `T`, to change a parameter between calls.
    template <typename T>
    constexpr typename detail::band_answering<T, Stages...>::type& stage() noexcept {
        return detail::pack_at<detail::band_answering<T, Stages...>::k_index>::get(m_stages);
    }

    /// Band I's part of a state: where its meter is read.
    template <std::size_t I>
    static constexpr const state_of<typename detail::band_at<I, Stages...>::type>&
    stage_state(const state& st) noexcept {
        return detail::pack_at<detail::band_at<I, Stages...>::k_index>::get(st.bands);
    }

    /// Band I's part of a state that can change.
    template <std::size_t I>
    static constexpr state_of<typename detail::band_at<I, Stages...>::type>& stage_state(state& st) noexcept {
        return detail::pack_at<detail::band_at<I, Stages...>::k_index>::get(st.bands);
    }

    /// The part of a state of the one band of type `T` or named `T`.
    template <typename T>
    static constexpr const state_of<typename detail::band_answering<T, Stages...>::type>&
    stage_state(const state& st) noexcept {
        return detail::pack_at<detail::band_answering<T, Stages...>::k_index>::get(st.bands);
    }

    /// The part of a state that can change of the one band of type `T` or named `T`.
    template <typename T>
    static constexpr state_of<typename detail::band_answering<T, Stages...>::type>& stage_state(state& st) noexcept {
        return detail::pack_at<detail::band_answering<T, Stages...>::k_index>::get(st.bands);
    }

    /// Each band at rest, and the delays' lines silent.
    void reset(state& st) const noexcept {
        reset_backings(st); // the trusted reset with none: what holds no backing takes none
    }

    /// The bands' backings, each with the stage it backs.
    using backings = typename detail::concat_backings<typename stage_traits<Stages>::backings...>::type;

    /// The trusted reset with every backing of its chain's: each band takes the views that name its
    /// stages, and the delays' lines are silent.
    template <typename... Bs>
    void reset_backings(state& st, const Bs&... bs) const noexcept {
        reset_bands(st, std::make_index_sequence<k_count>{}, bs...);
        if constexpr (k_line_at[k_count] != 0) {
            std::fill(st.lines.values.begin(), st.lines.values.end(), out_value{});
            std::fill(st.write.values.begin(), st.write.values.end(), std::uint32_t{0});
        }
    }

    /// Each backing's size, the bands' in order, as `backings` lists them.
    auto backing_sizes() const noexcept {
        return sizes_from(std::make_index_sequence<k_count>{});
    }

    /// A chunk at a time, and in it a band at a time: its channels in, its stage, the delay it
    /// waits, its channels out.
    std::size_t run(state& st, workspace& ws, in_view in, out_view out) const noexcept {
        const std::size_t frames = in_views::frames(in);
        std::size_t       done   = 0;
        while (done < frames) {
            const std::size_t n = std::min(k_piece, frames - done);
            run_bands(st, ws, in, out, done, n, std::make_index_sequence<k_count>{});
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

    /// By type: the latest band's, aligned. By caller: the latest nominal, and a deviation that is
    /// the widest and reaches the earliest, as `parallel`'s does.
    stage_latency latency() const noexcept {
        const std::array<stage_latency, k_count> each   = latencies(std::make_index_sequence<k_count>{});
        float                                    last   = each[0].nominal;
        float                                    first  = each[0].nominal;
        float                                    widest = each[0].deviation;
        for (std::size_t b = 1; b < k_count; ++b) {
            last   = each[b].nominal > last ? each[b].nominal : last;
            first  = each[b].nominal < first ? each[b].nominal : first;
            widest = each[b].deviation > widest ? each[b].deviation : widest;
        }
        return {last, widest + (last - first)};
    }

    /// The longest of each band's tail with the input frames its delay holds.
    std::size_t tail_frames() const noexcept {
        return tail_from<0>(tail::exact);
    }

    /// The same, from the practical tails.
    std::size_t practical_tail_frames() const noexcept {
        return tail_from<0>(tail::practical);
    }

    /// The largest of the bands' residues, by their bits, as a chain's.
    float flush_residue() const noexcept {
        return residue_from<0>();
    }

  private:
    /// Value c of frame f of a view of `Channels` channels.
    template <bool Planar, std::size_t Channels, typename View>
    static constexpr auto& value_at(const View& view, std::size_t f, std::size_t c) noexcept {
        if constexpr (Planar) {
            return view[c][f];
        }
        else {
            return view[f * Channels + c];
        }
    }

    /// Band I's spans of a planar port, n frames from frame `from`.
    template <std::size_t First, typename BandView, typename View>
    static BandView spans_of(const View& view, std::size_t from, std::size_t n) noexcept {
        BandView part{};
        for (std::size_t c = 0; c < part.size(); ++c) {
            part[c] = view[First + c].subspan(from, n);
        }
        return part;
    }

    /// The bands in order, one after another and not one inside another, so the stack does not grow
    /// with their count.
    template <std::size_t... I>
    void run_bands(state& st, workspace& ws, const in_view& in, const out_view& out, std::size_t done, std::size_t n,
                   std::index_sequence<I...>) const noexcept {
        (run_band<I>(st, ws, in, out, done, n), ...);
    }

    /// Band I over the n frames from frame `done`.
    template <std::size_t I>
    void run_band(state& st, workspace& ws, const in_view& in, const out_view& out, std::size_t done,
                  std::size_t n) const noexcept {
        using traits                       = traits_t<I>;
        using band_in                      = typename traits::input_port::input_view;
        using band_out                     = typename traits::output_port::output_view;
        constexpr std::size_t ins          = k_in_ch[I];
        constexpr std::size_t outs         = k_out_ch[I];
        constexpr bool        over_the_out = !k_planar_in && traits::is_in_place; // one buffer, read and written
        const std::size_t     made         = n * k_up;

        band_out to{};
        if constexpr (k_planar_out) {
            to = spans_of<k_out_at[I], band_out>(out, done * k_up, made);
        }
        else {
            to = band_out(ws.out.values.data(), made * outs);
        }
        band_in from{};
        if constexpr (k_planar_in) {
            from = spans_of<k_in_at[I], band_in>(in, done, n);
        }
        else {
            in_value* gathered = nullptr;
            if constexpr (over_the_out) {
                gathered = ws.out.values.data();
            }
            else {
                gathered = ws.in.values.data();
            }
            const in_value* const first = in.data() + done * k_in_at[k_count] + k_in_at[I];
            for (std::size_t f = 0; f < n; ++f) {
                for (std::size_t c = 0; c < ins; ++c) {
                    gathered[f * ins + c] = first[f * k_in_at[k_count] + c];
                }
            }
            from = band_in(gathered, n * ins);
        }

        const std::size_t written =
            stage<I>().run(detail::pack_at<I>::get(st.bands), detail::pack_at<I>::get(ws.bands), from, to);
        // A frame-synchronous band writes n L frames, every call (the traits' promise).
        check_audit(written == made, check::invariant);
        static_cast<void>(written);
        if constexpr (held_of(I) != 0) {
            hold<I>(st, to, made);
        }
        if constexpr (!k_planar_out) {
            out_value* const first = out.data() + done * k_up * k_out_at[k_count] + k_out_at[I];
            for (std::size_t f = 0; f < made; ++f) {
                for (std::size_t c = 0; c < outs; ++c) {
                    first[f * k_out_at[k_count] + c] = to[f * outs + c];
                }
            }
        }
    }

    /// Band I's n output frames through the line it waits in.
    template <std::size_t I, typename View>
    static void hold(state& st, const View& to, std::size_t n) noexcept {
        constexpr std::size_t outs  = k_out_ch[I];
        out_value* const      line  = st.lines.values.data() + k_line_at[I];
        std::uint32_t&        write = st.write.values[k_write_at[I]];
        std::size_t           at    = write;
        for (std::size_t f = 0; f < n; ++f) {
            for (std::size_t c = 0; c < outs; ++c) {
                out_value&      value    = value_at<k_planar_out, outs>(to, f, c);
                const out_value arriving = value;
                value                    = line[at * outs + c];
                line[at * outs + c]      = arriving;
            }
            at = at + 1 == held_of(I) ? 0 : at + 1;
        }
        write = static_cast<std::uint32_t>(at);
    }

    template <std::size_t... I, typename... Bs>
    void reset_bands(state& st, std::index_sequence<I...>, const Bs&... bs) const noexcept {
        (detail::reset_member(stage<I>(), detail::pack_at<I>::get(st.bands), bs...), ...);
    }

    template <std::size_t... I>
    auto sizes_from(std::index_sequence<I...>) const noexcept {
        return detail::join_sizes(detail::backing_sizes_of(stage<I>())...);
    }

    /// Each band's latency with the frames it waits.
    template <std::size_t... I>
    std::array<stage_latency, k_count> latencies(std::index_sequence<I...>) const noexcept {
        std::array<stage_latency, k_count> each = {{stage<I>().latency()...}};
        for (std::size_t b = 0; b < k_count; ++b) {
            each[b].nominal += static_cast<float>(held_of(b));
        }
        return each;
    }

    template <std::size_t I>
    std::size_t tail_from(tail which) const noexcept {
        constexpr std::size_t held = k_by_type ? (held_of(I) + k_up - 1) / k_up : 0;
        const std::size_t own = which == tail::exact ? stage<I>().tail_frames() : stage<I>().practical_tail_frames();
        if constexpr (I + 1 < k_count) {
            const std::size_t rest = tail_from<I + 1>(which);
            return own + held > rest ? own + held : rest;
        }
        else {
            return own + held;
        }
    }

    template <std::size_t I>
    float residue_from() const noexcept {
        if constexpr (I + 1 < k_count) {
            return detail::larger_residue(detail::residue_of(stage<I>()), residue_from<I + 1>());
        }
        else {
            return detail::residue_of(stage<I>());
        }
    }

    detail::pack<held_t<Stages>...> m_stages; // the stages: all this holds
};


/// A holder of no band: refused in its own words.
template <align Align>
class each_band_body<Align> {
    static_assert(Align != Align, "catenae: each_band<> has at least one band");
};


/// One stage a band, the bands aligned by their types.
template <typename... Stages>
class each_band : public each_band_body<align::by_type, Stages...> {
  public:
    using each_band_body<align::by_type, Stages...>::each_band_body;
};


/// One stage a band, no band delayed: where a latency is not exact, or the caller aligns by hand.
template <typename... Stages>
class each_band_by_caller : public each_band_body<align::by_caller, Stages...> {
  public:
    using each_band_body<align::by_caller, Stages...>::each_band_body;
};


/// `each_band{a, b, c}` is of three bands. A holder that is another's one band is written with its type,
/// `each_band<H>{h}`: `each_band{h}` is a copy of `h`.
template <typename... Stages>
each_band(Stages...) -> each_band<Stages...>;

/// `each_band_by_caller{a, b, c}` is of three bands, none delayed.
template <typename... Stages>
each_band_by_caller(Stages...) -> each_band_by_caller<Stages...>;

template <typename... Stages>
struct is_stage<each_band<Stages...>> : std::true_type {};

template <typename... Stages>
struct is_stage<each_band_by_caller<Stages...>> : std::true_type {};

/// The holder holds its bands and nothing else: each is held to a stage's size, and the holder is not.
template <typename... Stages>
struct is_size_exempt<each_band<Stages...>> : std::true_type {};

template <typename... Stages>
struct is_size_exempt<each_band_by_caller<Stages...>> : std::true_type {};

/// It holds a view when any of its bands does.
template <typename... Stages>
struct holds_view<each_band<Stages...>> : std::integral_constant<bool, (holds_view<Stages>::value || ...)> {};

template <typename... Stages>
struct holds_view<each_band_by_caller<Stages...>> : std::integral_constant<bool, (holds_view<Stages>::value || ...)> {};


CATENAE_END_NAMESPACE

#endif // CATENAE_EACH_BAND_H
