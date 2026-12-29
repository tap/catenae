// Copyright 2026 Timothy Place

/// @file each_band.h
/// @brief `each_band<Stages...>`: one stage a band, over a port that carries the bands side by side.
///
/// Throwaway (docs/sketches/multiband). `each_band` runs its first stage on the first of an audio
/// port's channels, its second on the next, and so on, each on its own channels as it would run
/// alone, and writes their outputs side by side in the same order: what
/// `parallel<A, parallel<B, parallel<C, D>>>` does today, with one level, for any count of stages
/// from one. A stage may be a chain, and may change its channel count. It is what stands between a
/// crossover and a band sum, and knows nothing of either: a band is a stage and its channels.
///
/// A chunk at a time and a band at a time: the band's channels are gathered into one buffer of the
/// workspace, the band runs (over that buffer, where it runs in place), and what it wrote is put in
/// its channels of the output. The buffers are the widest band's and shared by the bands in turn,
/// so they do not grow with the count of bands, where nested `parallel`s hold a chunk of both arms'
/// ports at every level. A band's own workspace, which a chain or a `steady` has, is held beside
/// every other band's. A planar side is not copied:
/// a band is given its own spans of it.
///
/// Alignment is `parallel`'s. `each_band<Stages...>` aligns by type: every band has an exact
/// latency of a whole number of frames, and each band that is ahead of the latest is held back by
/// the difference, on its output. A band whose latency is not exact (a designed recursion, a delay
/// whose time is a number of its design) does not compile there: `each_band_by_caller<Stages...>`
/// inserts nothing and is not exact, and the caller places a `delay` in a band by hand. Two class
/// templates over one body, as `chain` and `chunked_chain` are, because a pack of stages leaves no
/// place for `parallel`'s third argument.
///
/// A band is reached as a chain's stage is: `stage<I>()`, `stage<T>()` by the type or the name of
/// one band, or by what a band without a name holds (a `steady`'s segmented stage), with
/// `stage_state<...>(state)`, and so the free `catenae::stage` and `catenae::apply_design` over the
/// holder. A name given to the holder is its own, and binds the one backing inside it at a reset. A chain's own lookup
/// ends at the holder, as it ends at a `parallel`: `catenae::apply_design<low>(catenae::stage<1>(chain), design)`.
///
/// | Contract   |                                                                                           |
/// |------------|-------------------------------------------------------------------------------------------|
/// | Ports      | in, the bands' input channels in order; out, their output channels; one format a side     |
/// | Ratio      | the bands' L/1, input group 1                                                              |
/// | In place   | one port, L of 1 and no band that changes its channel count; planar, every band in place   |
/// | Configured | by its stages, all it holds                                                               |
/// | State      | the stages' states and the aligning delays' lines (`reset`)                                |
/// | Workspace  | the stages' workspaces and a chunk of the widest band's input and output                   |
/// | Latency    | by type: the latest band's, exactly; by caller: not exact, the latest band's nominal       |
/// | Tail       | the longest of each band's with the frames its delay holds; the largest residue            |
/// | Backings   | the bands' in order, with `backing_sizes()`; each given at the chain's reset               |
/// | Size       | the stages', each held to its own 512 bytes: the holder is not held to it, as a chain is not |
/// | Rejects    | no band, a key or a control in a band, bands of unlike formats, layouts or ratios, a band   |
/// |            | that is not frame-synchronous                                                              |

#ifndef SKETCH_EACH_BAND_H
#define SKETCH_EACH_BAND_H

#include "catenae/detail/residue.h"
#include "catenae/detail/views.h"
#include "catenae/stage.h"

namespace sketch {


    namespace detail {

        /// `N` values, and nothing at all when there is none: a std::array of 0 is not plain storage
        /// everywhere (parallel.h says where).
        template <typename V, std::size_t N>
        struct values_of {
            std::array<V, N> values;
        };

        template <typename V>
        struct values_of<V, 0> {};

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
            catenae::detail::port_facts<Port>::k_kind == catenae::signal_kind::audio
                ? catenae::detail::port_facts<Port>::k_channels
                : 0;

        /// Whether two audio ports carry one format in one layout.
        template <typename P, typename Q>
        inline constexpr bool k_alike =
            std::is_same<typename catenae::detail::port_facts<P>::format,
                         typename catenae::detail::port_facts<Q>::format>::value
            && catenae::detail::port_facts<P>::k_arrangement == catenae::detail::port_facts<Q>::k_arrangement;

        /// Band `I`'s type, a count past the last refused in the holder's own words and not a tuple's.
        template <std::size_t I, typename... Stages>
        struct band_at {
            static_assert(I < sizeof...(Stages), "sketch: stage<I>(): this each_band<> has fewer bands");
            static constexpr std::size_t index = I < sizeof...(Stages) ? I : 0;
            using type                         = std::tuple_element_t<index, std::tuple<Stages...>>;
        };

        /// The one band that answers to `T`, by the rule a chain finds its stages by: its type, its
        /// name, or, where it has no name, what it holds. A band found by what it holds is not found
        /// where a backing named `T` is another band's, so `T` is one band to a lookup and to a reset.
        /// In a band holder's own words, each refusal alone.
        template <typename T, typename... Stages>
        struct band_answering {
            static constexpr std::size_t count = catenae::detail::count_among<T, Stages...>();
            static_assert(!catenae::detail::k_found_two_ways<T, Stages...>,
                          "sketch: stage<T>(): T is the type or the name of one band of this each_band<>, and an emit, "
                          "overlay, steady or tap without a name holds a T, or a stage named T: give the holder a "
                          "name (catenae/named.h)");
            static_assert(count != 0,
                          "sketch: stage<T>(): this each_band<> has no band of type T, none named T, and no emit, "
                          "overlay, steady or tap without a name that holds a T, or a stage named T");
            static_assert(count <= 1, "sketch: stage<T>(): this each_band<> has more than one band of type T, named T, "
                                      "or holding a T or a stage named T: reach it by position, or give each a name "
                                      "(catenae/named.h)");
            static constexpr std::size_t index = count == 1 ? catenae::detail::first_among<T, Stages...>() : 0;
            using type                         = std::tuple_element_t<index, std::tuple<Stages...>>;

            static constexpr std::size_t backed = catenae::detail::member_backed<T, Stages...>();
            static_assert(count != 1 || catenae::detail::count_by_name<T, Stages...>() != 0
                              || backed == sizeof...(Stages) || backed == index,
                          "sketch: stage<T>(): an emit, overlay, steady or tap without a name holds a T, or a stage "
                          "named T, and a backing named T is another band's of this each_band<>: give the holder a "
                          "name (catenae/named.h)");
        };

    } // namespace detail


    /// What a band holder is, aligned either way: everything but the template's own name.
    template <catenae::align Align, typename... Stages>
    class each_band_body {
        static constexpr std::size_t k_count = sizeof...(Stages);
        template <std::size_t I>
        using stage_t = std::tuple_element_t<I, std::tuple<Stages...>>;
        template <std::size_t I>
        using traits_t = catenae::stage_traits<stage_t<I>>;
        using in_0     = catenae::detail::port_facts<typename traits_t<0>::input_port>;
        using out_0    = catenae::detail::port_facts<typename traits_t<0>::output_port>;

        static_assert((catenae::is_stage<Stages>::value && ...), "sketch: each_band<>'s bands are stages");
        static_assert(((catenae::detail::port_facts<typename catenae::stage_traits<Stages>::input_port>::k_kind
                            == catenae::signal_kind::audio
                        && catenae::detail::port_facts<typename catenae::stage_traits<Stages>::output_port>::k_kind
                               == catenae::signal_kind::audio)
                       && ...),
                      "sketch: each_band<> splits the channels of an audio port");
        static_assert((catenae::stage_traits<Stages>::is_frame_synchronous && ...),
                      "sketch: each_band<>'s bands are frame-synchronous: wrap a bursting band in steady<>");
        static_assert(((catenae::stage_traits<Stages>::rate_ratio == traits_t<0>::rate_ratio) && ...),
                      "sketch: each_band<>'s bands run at one ratio");
        static_assert(!(catenae::stage_traits<Stages>::has_key || ...),
                      "sketch: each_band<> carries no key: a stage in a band hears its own band alone");
        static_assert(!(catenae::stage_traits<Stages>::has_controls || ...),
                      "sketch: each_band<> carries no control: a stage in a band moves by its design, between calls");
        static_assert(
            (detail::k_alike<typename catenae::stage_traits<Stages>::input_port, typename traits_t<0>::input_port>
             && ...),
            "sketch: each_band<>'s bands read one sample format and one layout");
        static_assert(
            (detail::k_alike<typename catenae::stage_traits<Stages>::output_port, typename traits_t<0>::output_port>
             && ...),
            "sketch: each_band<>'s bands write one sample format and one layout");
        static_assert(
            Align == catenae::align::by_caller || (catenae::stage_traits<Stages>::has_exact_latency && ...),
            "sketch: each_band<> aligns bands whose latency is exact; with a band whose latency is not, write "
            "each_band_by_caller<...> and place a delay");
        static_assert(
            Align == catenae::align::by_caller
                || ((catenae::reduce(catenae::stage_traits<Stages>::exact_latency).down == 1) && ...),
            "sketch: each_band<> aligns by whole frames: each band's exact latency is a whole number of frames");

        static constexpr bool        k_by_type = Align == catenae::align::by_type;
        static constexpr std::size_t k_up      = catenae::reduce(traits_t<0>::rate_ratio).up; // frame-synchronous: L/1
        static constexpr std::size_t k_piece   = catenae::default_chunk;

        using counts_type                    = std::array<std::size_t, k_count>;
        static constexpr counts_type k_in_ch = {
            {detail::k_audio_channels<typename catenae::stage_traits<Stages>::input_port>...}};
        static constexpr counts_type k_out_ch = {
            {detail::k_audio_channels<typename catenae::stage_traits<Stages>::output_port>...}};
        static constexpr std::array<std::size_t, k_count + 1> k_in_at  = detail::starts_of(k_in_ch);
        static constexpr std::array<std::size_t, k_count + 1> k_out_at = detail::starts_of(k_out_ch);

        /// Each band's exact latency in output frames, 0 where the caller aligns them.
        static constexpr counts_type k_latency = {
            {(k_by_type ? std::size_t{catenae::reduce(catenae::stage_traits<Stages>::exact_latency).up}
                        : std::size_t{0})...}};
        static constexpr std::size_t k_latest = detail::largest_of(k_latency);
        static_assert(k_latest <= 0xFFFFFFFFu, "sketch: each_band<>'s aligning delays are below 2^32 frames");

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
        using input_port = catenae::port<typename in_0::format, k_in_at[k_count], in_0::k_arrangement>;

        /// The bands' output channels, in order.
        using output_port = catenae::port<typename out_0::format, k_out_at[k_count], out_0::k_arrangement>;

        static constexpr std::size_t bands = k_count; ///< how many stages it runs

        /// Where band b's channels start in the input port and in the output port.
        static constexpr std::size_t input_channel(std::size_t b) noexcept {
            return k_in_at[b];
        }

        static constexpr std::size_t output_channel(std::size_t b) noexcept {
            return k_out_at[b];
        }

      private:
        using in_value                     = typename input_port::value_type;
        using out_value                    = typename output_port::value_type;
        using in_view                      = typename input_port::input_view;
        using out_view                     = typename output_port::output_view;
        using in_views                     = catenae::detail::views<input_port>;
        static constexpr bool k_planar_in  = catenae::detail::k_is_planar<input_port>;
        static constexpr bool k_planar_out = catenae::detail::k_is_planar<output_port>;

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
            constexpr std::array<bool, k_count> in_place = {{catenae::stage_traits<Stages>::is_in_place...}};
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
        static constexpr catenae::ratio rate_ratio  = catenae::reduce(traits_t<0>::rate_ratio); ///< the bands'
        static constexpr std::size_t    input_group = 1;                                        ///< frame by frame
        static constexpr catenae::ratio max_shortfall{0, 1};                                    ///< never behind
        static constexpr catenae::ratio max_lead{0, 1};                                         ///< never ahead
        static constexpr std::size_t    output_quantum = k_up;                                  ///< L frames a frame

        /// In place when the two ports are one type, the ratio is 1:1 and no band changes its channel
        /// count: band b's output is then where its input was, and each band is read before it is
        /// written. (`parallel` gathers both arms first and so needs less.) Planar, a band runs over
        /// the port's own spans, so each must run in place itself.
        static constexpr bool is_in_place = std::is_same<input_port, output_port>::value && k_up == 1
                                            && keeps_channels()
                                            && (!k_planar_in || (catenae::stage_traits<Stages>::is_in_place && ...));

        /// Exact when the types align the bands.
        static constexpr bool has_exact_latency = k_by_type;

        /// The latest band's latency, in output frames; 0 when not exact.
        static constexpr catenae::ratio exact_latency{static_cast<std::uint32_t>(k_latest), 1};

        /// The bands' states, and the lines of the bands that wait.
        struct state {
            catenae::detail::pack<catenae::state_of<Stages>...>   bands; ///< each band's own
            detail::values_of<out_value, k_line_at[k_count]>      lines; ///< each delay's last frames, end to end
            detail::values_of<std::uint32_t, k_write_at[k_count]> write; ///< the frame each replaces next
        };

        /// The bands' workspaces, and a chunk of the widest band's channels in and out.
        struct workspace {
            catenae::detail::pack<catenae::workspace_of<Stages>...>     bands; ///< each band's own
            detail::values_of<in_value, k_piece * k_in_buffer>          in;    ///< a band's channels of a chunk
            detail::values_of<out_value, k_piece * k_up * k_out_buffer> out;   ///< what a band wrote, or runs over
        };

        /// These stages, the first on the first channels.
        explicit constexpr each_band_body(const Stages&... stages) noexcept
        : m_stages(catenae::detail::packed(stages...)) {}

        /// Band I's stage.
        template <std::size_t I>
        constexpr const typename detail::band_at<I, Stages...>::type& stage() const noexcept {
            return catenae::detail::pack_at<detail::band_at<I, Stages...>::index>::get(m_stages);
        }

        /// Band I's stage, to change a parameter between calls.
        template <std::size_t I>
        constexpr typename detail::band_at<I, Stages...>::type& stage() noexcept {
            return catenae::detail::pack_at<detail::band_at<I, Stages...>::index>::get(m_stages);
        }

        /// The stage of the one band of type `T` or named `T`.
        template <typename T>
        constexpr const typename detail::band_answering<T, Stages...>::type& stage() const noexcept {
            return catenae::detail::pack_at<detail::band_answering<T, Stages...>::index>::get(m_stages);
        }

        /// The stage of the one band of type `T` or named `T`, to change a parameter between calls.
        template <typename T>
        constexpr typename detail::band_answering<T, Stages...>::type& stage() noexcept {
            return catenae::detail::pack_at<detail::band_answering<T, Stages...>::index>::get(m_stages);
        }

        /// Band I's part of a state: where its meter is read.
        template <std::size_t I>
        static constexpr const catenae::state_of<typename detail::band_at<I, Stages...>::type>&
        stage_state(const state& st) noexcept {
            return catenae::detail::pack_at<detail::band_at<I, Stages...>::index>::get(st.bands);
        }

        template <std::size_t I>
        static constexpr catenae::state_of<typename detail::band_at<I, Stages...>::type>&
        stage_state(state& st) noexcept {
            return catenae::detail::pack_at<detail::band_at<I, Stages...>::index>::get(st.bands);
        }

        /// The part of a state of the one band of type `T` or named `T`.
        template <typename T>
        static constexpr const catenae::state_of<typename detail::band_answering<T, Stages...>::type>&
        stage_state(const state& st) noexcept {
            return catenae::detail::pack_at<detail::band_answering<T, Stages...>::index>::get(st.bands);
        }

        template <typename T>
        static constexpr catenae::state_of<typename detail::band_answering<T, Stages...>::type>&
        stage_state(state& st) noexcept {
            return catenae::detail::pack_at<detail::band_answering<T, Stages...>::index>::get(st.bands);
        }

        /// Each band at rest, and the delays' lines silent.
        void reset(state& st) const noexcept {
            reset_backings(st); // the trusted reset with none: what holds no backing takes none
        }

        /// The bands' backings, each with the stage it backs.
        using backings =
            typename catenae::detail::concat_backings<typename catenae::stage_traits<Stages>::backings...>::type;

        /// The trusted reset with every backing of its chain's: each band takes the views that name its
        /// stages, and the delays' lines are silent.
        template <typename... Bs>
        void reset_backings(state& st, const Bs&... bs) const noexcept {
            reset_from<0>(st, bs...);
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
                run_from<0>(st, ws, in, out, done, n);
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
        catenae::stage_latency latency() const noexcept {
            const std::array<catenae::stage_latency, k_count> each   = latencies(std::make_index_sequence<k_count>{});
            float                                             last   = each[0].nominal;
            float                                             first  = each[0].nominal;
            float                                             widest = each[0].deviation;
            for (std::size_t b = 1; b < k_count; ++b) {
                last   = each[b].nominal > last ? each[b].nominal : last;
                first  = each[b].nominal < first ? each[b].nominal : first;
                widest = each[b].deviation > widest ? each[b].deviation : widest;
            }
            return {last, widest + (last - first)};
        }

        /// The longest of each band's tail with the input frames its delay holds.
        std::size_t tail_frames() const noexcept {
            return tail_from<0>(catenae::tail::exact);
        }

        /// The same, from the practical tails.
        std::size_t practical_tail_frames() const noexcept {
            return tail_from<0>(catenae::tail::practical);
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

        template <std::size_t I>
        void run_from(state& st, workspace& ws, const in_view& in, const out_view& out, std::size_t done,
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

            const std::size_t written = stage<I>().run(catenae::detail::pack_at<I>::get(st.bands),
                                                       catenae::detail::pack_at<I>::get(ws.bands), from, to);
            // A frame-synchronous band writes n L frames, every call (the traits' promise).
            catenae::check_audit(written == made, catenae::check::invariant);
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
            if constexpr (I + 1 < k_count) {
                run_from<I + 1>(st, ws, in, out, done, n);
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

        template <std::size_t I, typename... Bs>
        void reset_from(state& st, const Bs&... bs) const noexcept {
            catenae::detail::reset_member(stage<I>(), catenae::detail::pack_at<I>::get(st.bands), bs...);
            if constexpr (I + 1 < k_count) {
                reset_from<I + 1>(st, bs...);
            }
        }

        template <std::size_t... I>
        auto sizes_from(std::index_sequence<I...>) const noexcept {
            return catenae::detail::join_sizes(catenae::detail::backing_sizes_of(stage<I>())...);
        }

        /// Each band's latency with the frames it waits.
        template <std::size_t... I>
        std::array<catenae::stage_latency, k_count> latencies(std::index_sequence<I...>) const noexcept {
            std::array<catenae::stage_latency, k_count> each = {{stage<I>().latency()...}};
            for (std::size_t b = 0; b < k_count; ++b) {
                each[b].nominal += static_cast<float>(held_of(b));
            }
            return each;
        }

        template <std::size_t I>
        std::size_t tail_from(catenae::tail which) const noexcept {
            constexpr std::size_t held = k_by_type ? (held_of(I) + k_up - 1) / k_up : 0;
            const std::size_t     own =
                which == catenae::tail::exact ? stage<I>().tail_frames() : stage<I>().practical_tail_frames();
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
                return catenae::detail::larger_residue(catenae::detail::residue_of(stage<I>()), residue_from<I + 1>());
            }
            else {
                return catenae::detail::residue_of(stage<I>());
            }
        }

        catenae::detail::pack<catenae::held_t<Stages>...> m_stages; // the stages: all this holds
    };


    /// A holder of no band: refused in its own words.
    template <catenae::align Align>
    class each_band_body<Align> {
        static_assert(Align != Align, "sketch: each_band<> has at least one band");
    };


    /// One stage a band, the bands aligned by their types.
    template <typename... Stages>
    class each_band : public each_band_body<catenae::align::by_type, Stages...> {
      public:
        using each_band_body<catenae::align::by_type, Stages...>::each_band_body;
    };


    /// One stage a band, no band delayed: where a latency is not exact, or the caller aligns by hand.
    template <typename... Stages>
    class each_band_by_caller : public each_band_body<catenae::align::by_caller, Stages...> {
      public:
        using each_band_body<catenae::align::by_caller, Stages...>::each_band_body;
    };


    /// `each_band{a, b, c}` is of three bands.
    template <typename... Stages>
    each_band(Stages...) -> each_band<Stages...>;

    template <typename... Stages>
    each_band_by_caller(Stages...) -> each_band_by_caller<Stages...>;


} // namespace sketch


namespace catenae {

    template <typename... Stages>
    struct is_stage<sketch::each_band<Stages...>> : std::true_type {};

    template <typename... Stages>
    struct is_stage<sketch::each_band_by_caller<Stages...>> : std::true_type {};

    /// It holds stages and is sized by them, each held to its own 512 bytes, as `planar_section` says
    /// of itself today. Where the library has patch/d54.patch, `is_size_exempt` says it in its place.
    template <typename... Stages>
    struct is_chain<sketch::each_band<Stages...>> : std::true_type {};

    template <typename... Stages>
    struct is_chain<sketch::each_band_by_caller<Stages...>> : std::true_type {};

    /// It holds a view when one of its stages does.
    template <typename... Stages>
    struct holds_view<sketch::each_band<Stages...>> : std::integral_constant<bool, (holds_view<Stages>::value || ...)> {
    };

    template <typename... Stages>
    struct holds_view<sketch::each_band_by_caller<Stages...>>
    : std::integral_constant<bool, (holds_view<Stages>::value || ...)> {};

} // namespace catenae

#endif // SKETCH_EACH_BAND_H
