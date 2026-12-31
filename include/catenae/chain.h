/// @file chain.h
/// @brief A chain: stages composed by type with `a | b | c`, itself a stage.
///
/// The caller writes a chain as a type: `a | b | c` over configurations builds `chain<A, B, C>`,
/// `|` flattening whichever side a chain is on, and each joint is proven when the type is formed.
/// A chain holds its stages' configurations and nothing else, so it is a configuration too,
/// trivially copyable when they are; it is itself a stage, so chains nest. Its memory is a `state`
/// for one instance and a `workspace` for one thread, and `memory_of<Chain>` holds one of each.
/// `process` makes the one check, where the caller's buffers enter, then runs the stages a chunk at
/// a time, a run of in-place stages sharing one buffer; `run` is the same work unchecked, what an
/// enclosing chain calls. `check_call` makes the entry's checks and runs nothing, and `run_call`
/// runs a call so checked, or a part of one, for a caller that cuts one call into parts. Its
/// arrival numbers, its latency and its tail are composed from its
/// stages', and the residue it reports is the largest of its stages' own, each at its own output:
/// it carries none through a later stage's gain. A flush is resumable, and writes what zero-padding
/// the input by the composed tail would. It assumes that a state is reset before its first use,
/// which the audit level checks. A chain that holds a stage with a control publishes its members'
/// entries, and its entries take each control after `out` as `control<Stage, Unit>(values)`, in
/// any order, checking each one's length at the boundary; a flush runs such a stage held, and
/// `latency_before<T>()` is the latency ahead of one. A control enters only behind stages that are
/// frame-synchronous and of ratio 1, so each stage it drives runs the call's own frames. A chain
/// that holds a stage with a backing, storage the caller supplies for one state, is reset only with
/// each, `reset(state, backing<Stage>(values)...)` in any order, checking each one's length at the
/// boundary; `backing_sizes()` gives the size of each, and at the audit level the state records
/// them and where each is, so a design that asks another size and a backing over another's memory
/// are refused.
///
/// | Contract |                                                                                                 |
/// |----------|-------------------------------------------------------------------------------------------------|
/// | Type     | `chain<Stages...>`, written by the caller; `\|` always flattens                                 |
/// | Joints   | proven when the type is formed: one message per way two ports differ                            |
/// | Memory   | configuration (the object), `state` (one instance), `workspace` (one thread)                    |
/// | Entry    | `process`: the one boundary check, then a chunk at a time (64 frames, or `with_chunk<N>`)       |
/// | Fixed    | a fixed extent is checked by the compiler and through a frame-synchronous chain returns nothing |
/// | Parts    | `check_call`: the entry's checks, nothing run; `run_call`: a call so checked, or a part of one  |
/// | Arrival  | `input_group`, `max_shortfall`, `max_lead`, `output_quantum` composed from the stages'          |
/// | Latency  | each stage's carried to the output rate and summed; exact when every one is                     |
/// | Tail     | composed backward, each stage's own plus what the stages after it need                          |
/// | Residue  | the largest of the stages' own, compared without the floating-point unit                        |
/// | Flush    | resumable; zero-pads the input by the composed tail; a stage with a control runs held           |
/// | Controls | each after `out`, `control<Stage, Unit>(values)`, its length checked at the boundary            |
/// | Enters   | only behind stages frame-synchronous and of ratio 1; `latency_before<T>()` is theirs            |
/// | Backings | each at the reset, `backing<Stage>(values)`, its length checked at the boundary                 |
/// | Sizes    | `backing_sizes()`: each backing's `backing_size()`, in the order of `backings`                  |
/// | State    | names its chain, `state::chain_type`, for a function given a state alone                        |
///
/// Its requirements, @reqref{CAT-CHAIN-001} to @reqref{CAT-CHAIN-035}, are in
/// `requirements/chain.sdoc`, and the control contract's, @reqref{CAT-CONTROL-001} to
/// @reqref{CAT-CONTROL-011}, in `requirements/control.sdoc`.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_CHAIN_H
#define CATENAE_CHAIN_H

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <limits>
#include <tuple>
#include <type_traits>
#include <utility>

#include "catenae/check.h"
#include "catenae/detail/arrival.h"
#include "catenae/detail/residue.h"
#include "catenae/detail/views.h"
#include "catenae/fwd.h"
#include "catenae/junction_traits.h"
#include "catenae/namespace.h"
#include "catenae/narrow.h"
#include "catenae/port.h"
#include "catenae/ratio.h"
#include "catenae/span.h"
#include "catenae/stage_traits.h"
#include "catenae/table_view.h"

CATENAE_BEGIN_NAMESPACE


/// Which tail a flush feeds: the frames to -120 dB re full scale, or the exact one.
enum class tail : std::uint8_t {
    practical, ///< each stage's practical_tail_frames()
    exact,     ///< each stage's tail_frames()
};


/// The frames of its input a chain works on at a time, unless with_chunk says otherwise.
inline constexpr std::size_t default_chunk = 64;

/// What one instance of a configuration remembers.
template <typename Config>
using state_of = typename std::remove_cv_t<Config>::state;

/// What a call of a configuration needs: one per thread.
template <typename Config>
using workspace_of = typename std::remove_cv_t<Config>::workspace;


/// A state and a workspace together, for the common case of one instance.
template <typename State, typename Workspace>
struct memory {
    State     state;     ///< the instance's state
    Workspace workspace; ///< its workspace
};


/// The memory of one instance of a configuration.
template <typename Config>
using memory_of = memory<state_of<Config>, workspace_of<Config>>;

template <typename Name, typename Stage>
class named; // catenae/named.h: a stage a chain finds by a name


namespace detail {

    /// False, for a static_assert that fires only when its template is instantiated.
    template <typename... Ts>
    inline constexpr bool k_never = false;

    /// Things one after another: a plain recursive aggregate, so a chain's
    /// configurations, states and workspaces are trivially copyable and standard layout
    /// when their parts are (std::tuple is neither, and its constructor fills).
    template <typename... Ts>
    struct pack;

    template <>
    struct pack<> {};

    template <typename T>
    struct pack<T> {
        T first;
    };

    template <typename T, typename U, typename... Rest>
    struct pack<T, U, Rest...> {
        T                first;
        pack<U, Rest...> rest;
    };

    template <std::size_t I>
    struct pack_at {
        template <typename P>
        static constexpr auto& get(P& p) noexcept {
            return pack_at<I - 1>::get(p.rest);
        }
    };

    template <>
    struct pack_at<0> {
        template <typename P>
        static constexpr auto& get(P& p) noexcept {
            return p.first;
        }
    };

    template <typename T>
    constexpr pack<T> packed(const T& only) noexcept {
        return pack<T>{only};
    }

    template <typename T, typename U, typename... Rest>
    constexpr pack<T, U, Rest...> packed(const T& head, const U& next, const Rest&... rest) noexcept {
        return pack<T, U, Rest...>{head, detail::packed(next, rest...)};
    }

    template <std::size_t I, typename... Ts>
    struct type_at {
        using type = std::tuple_element_t<I, std::tuple<Ts...>>;
    };

    /// Whether `Member` has no name and holds a `T`, or a stage named `T`: an `emit` or an `overlay`
    /// of a generator of type `T`, a `tap` of an analyzer of type `T`, a `steady` of a configuration
    /// of type `T` or named `T`, each by a specialisation in its own header.
    template <typename T, typename Member>
    struct holds_a : std::false_type {};

    /// Whether a chain's member is of type `T` or named `T`: what a lookup asks first
    /// (CAT-CHAIN-016, CAT-NAMED-002).
    template <typename T, typename Member>
    struct is_or_named : std::is_same<T, Member> {};

    template <typename T, typename Stage>
    struct is_or_named<T, named<T, Stage>> : std::true_type {};

    /// Whether `T` finds a member at all: by its type, by its name, or by what it holds.
    template <typename T, typename Member>
    struct answers_to : std::bool_constant<is_or_named<T, Member>::value || holds_a<T, Member>::value> {};

    /// Whether `Held`, what a holder holds, has the whole of a design's surface: it names a
    /// `design_type`, is made from one, returns it from `design()` and takes it in `set_design()`,
    /// which returns nothing, neither of which can fail (CAT-STAGE-014).
    template <typename Held, typename = void>
    struct has_design_surface : std::false_type {};

    template <typename Held>
    struct has_design_surface<
        Held,
        std::void_t<typename Held::design_type, decltype(std::declval<const Held&>().design()),
                    decltype(std::declval<Held&>().set_design(std::declval<const typename Held::design_type&>()))>>
    : std::bool_constant<
          std::is_same<std::decay_t<decltype(std::declval<const Held&>().design())>, typename Held::design_type>::value
          && std::is_void<decltype(std::declval<Held&>().set_design(
              std::declval<const typename Held::design_type&>()))>::value
          && noexcept(std::declval<const Held&>().design())
          && noexcept(std::declval<Held&>().set_design(std::declval<const typename Held::design_type&>()))
          && std::is_constructible<Held, const typename Held::design_type&>::value> {};

    /// Whether `D` is exactly the design of a `Held` that has the surface: what a holder's
    /// constructor from a design takes, so that no conversion to a design competes with a
    /// constructor of the held thing's own.
    template <typename D, typename Held, bool = has_design_surface<Held>::value>
    struct is_design_of : std::false_type {};

    template <typename D, typename Held>
    struct is_design_of<D, Held, true> : std::is_same<D, typename Held::design_type> {};

    /// What a holder takes from what it holds, over `Base`: its `design_type`, where it has the
    /// whole surface. A base and not a second one beside `Base`, so that the holder stays as empty
    /// as `Base` is.
    template <typename Held, typename Base, bool = has_design_surface<Held>::value>
    struct held_design : Base {};

    template <typename Held, typename Base>
    struct held_design<Held, Base, true> : Base {
        using design_type = typename Held::design_type; ///< what it holds is configured with
    };

    /// How many of `Ts` are of type `T` or named `T`.
    template <typename T, typename... Ts>
    constexpr std::size_t count_by_name() noexcept {
        return (std::size_t{0} + ... + (is_or_named<T, Ts>::value ? std::size_t{1} : std::size_t{0}));
    }

    /// How many of `Ts` have no name and hold a `T`, or a stage named `T`.
    template <typename T, typename... Ts>
    constexpr std::size_t count_holding() noexcept {
        return (std::size_t{0} + ... + (holds_a<T, Ts>::value ? std::size_t{1} : std::size_t{0}));
    }

    /// Whether `T` finds one of `Ts` by its type or name and another by what it holds. Such a lookup
    /// is refused and neither is preferred, so a name given beside a holder never takes from it,
    /// unseen, the lookups that found it. More than one by type or name is `answering`'s to refuse.
    template <typename T, typename... Ts>
    inline constexpr bool k_found_two_ways = count_by_name<T, Ts...>() == 1 && count_holding<T, Ts...>() != 0;

    /// How many of `Ts` answer to `T`: those of type `T` or named `T`, or where there is none of
    /// them, those that hold a `T`.
    template <typename T, typename... Ts>
    constexpr std::size_t count_among() noexcept {
        const std::size_t by_name = count_by_name<T, Ts...>();
        return by_name != 0 ? by_name : count_holding<T, Ts...>();
    }

    /// Where the first of `Ts` that answers to `T` is, as `count_among` counts them:
    /// `sizeof...(Ts)` when there is none.
    template <typename T, typename... Ts>
    constexpr std::size_t first_among() noexcept {
        const bool  by_name = count_by_name<T, Ts...>() != 0;
        const bool  same[]  = {(by_name ? is_or_named<T, Ts>::value : holds_a<T, Ts>::value)...};
        std::size_t i       = 0;
        while (i < sizeof...(Ts) && !same[i]) {
            ++i;
        }
        return i;
    }

    /// The one of a chain's members that answers to `T`: where it is, and its type. `Carrying` is
    /// the member whose controls or key a call's `T` reaches, and `Backed` the member whose backing
    /// a reset's `T` binds, each `sizeof...(Ts)` where there is none: a holder is not found by what
    /// it holds where either is another member, so `T` is one stage to a lookup, to a call and to a
    /// reset. Each refusal prints alone.
    template <typename T, std::size_t Carrying, std::size_t Backed, typename... Ts>
    struct answering {
        static constexpr std::size_t k_count = count_among<T, Ts...>();
        static_assert(!k_found_two_ways<T, Ts...>,
                      "catenae: stage<T>(): T is the type or the name of one stage of this chain, and an emit, "
                      "overlay, steady or tap without a name holds a T, or a stage named T: give the holder a name "
                      "(catenae/named.h)");
        static_assert(k_count != 0, "catenae: stage<T>(): this chain has no stage of type T, none named T, and "
                                    "no emit, overlay, steady or tap without a name that holds a T, or a stage "
                                    "named T");
        static_assert(k_count <= 1, "catenae: stage<T>(): this chain has more than one stage of type T, named T, "
                                    "or holding a T or a stage named T: reach it by position, or give each a name "
                                    "(catenae/named.h)");

        /// Its position; the first member's where the assertions above have fired.
        static constexpr std::size_t k_index = k_count == 1 ? first_among<T, Ts...>() : 0;
        using type                           = std::tuple_element_t<k_index, std::tuple<Ts...>>;

        static constexpr bool k_held          = k_count == 1 && count_by_name<T, Ts...>() == 0;
        static constexpr bool k_one_to_a_call = !k_held || Carrying == sizeof...(Ts) || Carrying == k_index;
        static_assert(k_one_to_a_call,
                      "catenae: stage<T>(): an emit, overlay, steady or tap without a name holds a T, or a stage "
                      "named T, and a control or a key named T reaches another stage of this chain: give the holder a "
                      "name (catenae/named.h)");
        static_assert(!k_held || !k_one_to_a_call || Backed == sizeof...(Ts) || Backed == k_index,
                      "catenae: stage<T>(): an emit, overlay, steady or tap without a name holds a T, or a stage "
                      "named T, and a backing named T is another stage's of this chain: give the holder a name "
                      "(catenae/named.h)");
    };

    /// A chain's member, admitted with catenae's own message before its traits are read.
    template <typename S>
    struct admit {
        static_assert(!is_junction<S>::value,
                      "catenae: a junction is never inside a chain: feeding and fed_by join a chain to one (D19)");
        static_assert(is_junction<S>::value || is_stage<S>::value,
                      "catenae: every member of a chain is a stage; a type opts in by specialising is_stage (D10)");
        static constexpr bool k_value = is_stage<held_t<S>>::value && !is_junction<S>::value;
    };

    /// Every joint of a chain, formed when the chain's type is.
    template <std::size_t I, typename... Stages>
    struct joints : std::true_type {};

    template <std::size_t I, typename A, typename B, typename... Rest>
    struct joints<I, A, B, Rest...>
    : std::bool_constant<joint<I, typename stage_traits<A>::output_port, typename stage_traits<B>::input_port>::value
                         && joints<I + 1, B, Rest...>::value> {};

    /// The arrival leaves of a stage: its own numbers, or a chain's stages' composed through.
    template <typename S>
    struct leaves_of {
        static constexpr std::size_t k_count = 1;

        static constexpr std::array<arrival_leaf, 1> get() noexcept {
            using tr = stage_traits<S>;
            return {
                {arrival_leaf{tr::rate_ratio, tr::input_group, tr::max_shortfall, tr::max_lead, tr::output_quantum}}};
        }
    };

    template <std::size_t N, std::size_t K>
    constexpr void append(std::array<arrival_leaf, N>& all, std::size_t& at,
                          const std::array<arrival_leaf, K>& part) noexcept {
        for (const arrival_leaf& leaf : part) {
            all[at] = leaf;
            ++at;
        }
    }

    template <typename... Ss>
    constexpr std::array<arrival_leaf, (leaves_of<Ss>::k_count + ...)> concat_leaves() noexcept {
        std::array<arrival_leaf, (leaves_of<Ss>::k_count + ...)> all{};
        std::size_t                                              at = 0;
        (append(all, at, leaves_of<Ss>::get()), ...);
        return all;
    }

    template <typename... Ss>
    struct leaves_of<chain<Ss...>> {
        static constexpr std::size_t k_count = (leaves_of<Ss>::k_count + ...);

        static constexpr std::array<arrival_leaf, k_count> get() noexcept {
            return concat_leaves<Ss...>();
        }
    };

    template <std::size_t Chunk, typename... Ss>
    struct leaves_of<chunked_chain<Chunk, Ss...>> {
        static constexpr std::size_t k_count = (leaves_of<Ss>::k_count + ...);

        static constexpr std::array<arrival_leaf, k_count> get() noexcept {
            return concat_leaves<Ss...>();
        }
    };

    /// Where each stage's output goes inside one chunk: into a buffer of the workspace up
    /// to the writer, the writer into the caller's output, and the in-place stages after
    /// it over that output. A run of in-place stages shares the buffer its input is in.
    template <std::size_t N>
    struct buffer_plan {
        std::array<std::size_t, N> slot;  ///< the buffer a stage before the writer writes
        std::array<std::size_t, N> owner; ///< the stage that sizes each buffer
        std::size_t                slots; ///< how many buffers
    };

    template <std::size_t N>
    constexpr std::size_t writer_of(const std::array<bool, N>& in_place) noexcept {
        std::size_t first = N; // the first of the trailing run of in-place stages
        while (first > 0 && in_place[first - 1]) {
            --first;
        }
        return first == 0 ? 0 : first - 1;
    }

    template <std::size_t N>
    constexpr buffer_plan<N> plan_buffers(const std::array<bool, N>& in_place, std::size_t writer) noexcept {
        buffer_plan<N> plan{};
        for (std::size_t i = 0; i < writer; ++i) {
            if (i > 0 && in_place[i]) {
                plan.slot[i] = plan.slot[i - 1];
            }
            else {
                plan.slot[i]           = plan.slots;
                plan.owner[plan.slots] = i;
                ++plan.slots;
            }
        }
        return plan;
    }

    /// The most frames each stage writes while the chain works on one chunk.
    template <std::size_t Chunk, typename... Ss>
    constexpr std::array<std::size_t, sizeof...(Ss)> bounds_of() noexcept {
        std::array<std::size_t, sizeof...(Ss)> bound{};
        std::size_t                            n = Chunk;
        std::size_t                            i = 0;
        ((n = Ss::max_outputs_for(n), bound[i] = n, ++i), ...);
        return bound;
    }

    /// For each stage, the product of the ratios of the stages after it: what carries its
    /// output frames to the chain's.
    template <typename... Ss>
    constexpr std::array<ratio, sizeof...(Ss)> ratios_after() noexcept {
        constexpr std::array<ratio, sizeof...(Ss)> rates = {{stage_traits<Ss>::rate_ratio...}};
        std::array<ratio, sizeof...(Ss)>           after{};
        ratio                                      carried{1, 1};
        for (std::size_t i = sizeof...(Ss); i > 0; --i) {
            after[i - 1] = carried;
            carried      = carried * rates[i - 1];
        }
        return after;
    }

    /// A chain's exact latency: each stage's carried to the output rate, summed.
    template <typename... Ss>
    constexpr ratio composed_exact_latency() noexcept {
        constexpr std::array<ratio, sizeof...(Ss)> own   = {{stage_traits<Ss>::exact_latency...}};
        constexpr std::array<ratio, sizeof...(Ss)> after = ratios_after<Ss...>();
        ratio                                      total{0, 1};
        for (std::size_t i = 0; i < sizeof...(Ss); ++i) {
            total = total + own[i] * after[i];
        }
        return total;
    }

    /// What a chain of these stages, in chunks of Chunk frames, needs and holds.
    template <std::size_t Chunk, typename... Stages>
    struct chain_plan {
        static constexpr std::size_t                      k_count    = sizeof...(Stages);
        static constexpr std::array<bool, k_count>        k_in_place = {{stage_traits<Stages>::is_in_place...}};
        static constexpr std::size_t                      k_writer   = writer_of(k_in_place);
        static constexpr buffer_plan<k_count>             k_buffers  = plan_buffers(k_in_place, k_writer);
        static constexpr std::array<std::size_t, k_count> k_bounds   = bounds_of<Chunk, Stages...>();
        static constexpr std::array<ratio, k_count>       k_after    = ratios_after<Stages...>();
        static constexpr auto                             k_leaves   = concat_leaves<Stages...>();

        template <std::size_t I>
        using stage_t = typename type_at<I, Stages...>::type;
        template <std::size_t I>
        using in_port_t = typename stage_traits<stage_t<I>>::input_port;
        template <std::size_t I>
        using out_port_t = typename stage_traits<stage_t<I>>::output_port;
        template <std::size_t I>
        using buffer_t = std::array<typename out_port_t<I>::value_type, k_bounds[I] * out_port_t<I>::values_per_frame>;

        /// The buffer of slot K, sized by the stage that owns it. An alias of one K, so the
        /// expansion below is of the alias alone: MSVC does not expand a pack inside a
        /// subscript of a static member (C3546).
        template <std::size_t K>
        using slot_buffer_t = buffer_t<k_buffers.owner[K]>;

        template <typename Seq>
        struct buffers_of;

        template <std::size_t... K>
        struct buffers_of<std::index_sequence<K...>> {
            using type = pack<slot_buffer_t<K>...>;
        };

        using buffers = typename buffers_of<std::make_index_sequence<k_buffers.slots>>::type;
    };

} // namespace detail


namespace detail {

    /// A holder's list: its members' lists end to end.
    template <typename... Lists>
    struct concat_controls {
        using type = control_list<>;
    };

    template <typename... As>
    struct concat_controls<control_list<As...>> {
        using type = control_list<As...>;
    };

    template <typename... As, typename... Bs, typename... Rest>
    struct concat_controls<control_list<As...>, control_list<Bs...>, Rest...>
    : concat_controls<control_list<As..., Bs...>, Rest...> {};

    /// Where each member's entries start in its holder's list; the last is the list's length.
    template <typename... Ss>
    constexpr std::array<std::size_t, sizeof...(Ss) + 1> control_offsets() noexcept {
        constexpr std::size_t                      counts[] = {stage_traits<Ss>::controls::size...};
        std::array<std::size_t, sizeof...(Ss) + 1> at{};
        for (std::size_t i = 0; i < sizeof...(Ss); ++i) {
            at[i + 1] = at[i] + counts[i];
        }
        return at;
    }

    /// One view for each entry of a list, in its order: what a holder's run takes.
    template <typename List>
    struct control_spans {
        using type = pack<>;
    };

    template <typename... St, typename... P>
    struct control_spans<control_list<control_at<St, P>...>> {
        using type = pack<typename P::input_view...>;
    };

    template <typename List>
    using control_spans_t = typename control_spans<List>::type;

    /// Each entry's values a frame, in the list's order: 1 for a control, its channels for a key.
    template <typename List>
    struct entry_widths {
        static constexpr std::array<std::size_t, 1> k_value = {{1}};
    };

    template <typename... St, typename... P>
    struct entry_widths<control_list<control_at<St, P>...>> {
        static constexpr std::array<std::size_t, sizeof...(P) + 1> k_value = {{P::values_per_frame..., 1}};
    };

    /// What a holder's work is given in place of its controls when every control is held.
    struct held_controls {};

    /// For each entry of a list, whether its stage answers to `T` (CAT-CHAIN-016).
    template <typename T, typename List>
    struct entries_answering;

    template <typename T, typename... St, typename... P>
    struct entries_answering<T, control_list<control_at<St, P>...>> {
        static constexpr std::array<bool, sizeof...(St) + 1> k_value = {{answers_to<T, St>::value..., false}};
    };

    /// The member whose entries hold one that answers to `T`: `Count` where none does.
    template <typename T, typename List, std::size_t Count>
    constexpr std::size_t member_answering(const std::array<std::size_t, Count + 1>& at) noexcept {
        constexpr auto answers = entries_answering<T, List>::k_value;
        for (std::size_t i = 0; i < Count; ++i) {
            for (std::size_t k = at[i]; k < at[i + 1]; ++k) {
                if (answers[k]) {
                    return i;
                }
            }
        }
        return Count;
    }

    /// The factor that carries stage j's output frames to stage `At`'s input: the product of the
    /// ratios between them.
    template <typename... Ss>
    constexpr std::array<ratio, sizeof...(Ss)> carried_to(std::size_t at) noexcept {
        constexpr std::array<ratio, sizeof...(Ss)> rates = {{stage_traits<Ss>::rate_ratio...}};
        std::array<ratio, sizeof...(Ss)>           factor{};
        ratio                                      carried{1, 1};
        for (std::size_t j = at; j > 0; --j) {
            factor[j - 1] = carried;
            carried       = carried * rates[j - 1];
        }
        return factor;
    }

    /// The views a holder's run is given, as a type list: exactly its list's, in its order.
    template <typename... Vs>
    struct view_list {};

    template <typename List>
    struct entry_views {
        using type = view_list<>;
    };

    template <typename... St, typename... P>
    struct entry_views<control_list<control_at<St, P>...>> {
        using type = view_list<typename P::input_view...>;
    };

    /// Whether `Cs` are exactly the views of a list's entries.
    template <typename List, typename... Cs>
    inline constexpr bool k_spans_are = std::is_same<typename entry_views<List>::type, view_list<Cs...>>::value;

    /// What an entry is found by besides its stage's own type: the name of a named stage, the type
    /// of what an `emit` or an `overlay` holds, and for any other stage nothing more.
    template <typename Stage>
    struct entry_key {
        using type = Stage;
    };

    template <typename Name, typename Stage>
    struct entry_key<named<Name, Stage>> {
        using type = Name;
    };

    /// Whether one type finds both of two stages: either's own type or its key answers for the
    /// other.
    template <typename SA, typename SB>
    inline constexpr bool k_found_alike =
        answers_to<SA, SB>::value || answers_to<SB, SA>::value || answers_to<typename entry_key<SA>::type, SB>::value
        || answers_to<typename entry_key<SB>::type, SA>::value;

    /// Whether two entries are one stage's control twice, or two stages that one type or name finds.
    template <typename A, typename B>
    struct entries_clash : std::false_type {};

    template <typename SA, typename PA, typename SB, typename PB>
    struct entries_clash<control_at<SA, PA>, control_at<SB, PB>>
    : std::bool_constant<k_found_alike<SA, SB>
                         && (!std::is_same<SA, SB>::value
                             || std::is_same<typename PA::unit_type, typename PB::unit_type>::value)> {};

    /// Whether every stage with a control in a list has one type or name in it (CAT-CONTROL-004).
    template <typename List>
    struct entries_distinct : std::true_type {};

    template <typename E, typename... Es>
    struct entries_distinct<control_list<E, Es...>>
    : std::bool_constant<(!entries_clash<E, Es>::value && ...) && entries_distinct<control_list<Es...>>::value> {};

    /// What the rule of where a control may enter reads of a leaf: its ratio, its input group,
    /// and whether it takes a control. Read through a chain inside a chain and through `named`.
    struct rule_leaf {
        ratio       rate;
        std::size_t group;
        bool        controlled;
    };

    template <typename S>
    struct rule_leaves {
        static constexpr std::size_t k_count = 1;

        static constexpr std::array<rule_leaf, 1> get() noexcept {
            using tr = stage_traits<S>;
            return {{rule_leaf{tr::rate_ratio, tr::input_group, tr::has_key || tr::has_controls}}};
        }
    };

    template <std::size_t N, std::size_t K>
    constexpr void append_rule(std::array<rule_leaf, N>& all, std::size_t& at,
                               const std::array<rule_leaf, K>& part) noexcept {
        for (const rule_leaf& leaf : part) {
            all[at] = leaf;
            ++at;
        }
    }

    template <typename... Ss>
    constexpr std::array<rule_leaf, (rule_leaves<Ss>::k_count + ...)> concat_rule_leaves() noexcept {
        std::array<rule_leaf, (rule_leaves<Ss>::k_count + ...)> all{};
        std::size_t                                             at = 0;
        (append_rule(all, at, rule_leaves<Ss>::get()), ...);
        return all;
    }

    template <typename... Ss>
    struct rule_leaves<chain<Ss...>> {
        static constexpr std::size_t k_count = (rule_leaves<Ss>::k_count + ...);

        static constexpr std::array<rule_leaf, k_count> get() noexcept {
            return concat_rule_leaves<Ss...>();
        }
    };

    template <std::size_t Chunk, typename... Ss>
    struct rule_leaves<chunked_chain<Chunk, Ss...>> {
        static constexpr std::size_t k_count = (rule_leaves<Ss>::k_count + ...);

        static constexpr std::array<rule_leaf, k_count> get() noexcept {
            return concat_rule_leaves<Ss...>();
        }
    };

    template <typename Name, typename S>
    struct rule_leaves<named<Name, S>> : rule_leaves<S> {};

    /// Whether every leaf that takes a control follows only leaves that are frame-synchronous
    /// and of ratio 1, so that each step hands it the call's own frames (CAT-CONTROL-005).
    template <typename... Ss>
    constexpr bool controls_enter_where_they_may() noexcept {
        constexpr auto leaves = concat_rule_leaves<Ss...>();
        bool           clear  = true; // every leaf so far is frame-synchronous at 1:1
        for (const rule_leaf& leaf : leaves) {
            if (leaf.controlled && !clear) {
                return false;
            }
            clear = clear && leaf.group == 1 && leaf.rate == ratio{1, 1};
        }
        return true;
    }

    /// A caller's container's length, where its type has one.
    template <typename C>
    struct fixed_extent : std::integral_constant<std::size_t, dynamic_extent> {};

    template <typename V, std::size_t N>
    struct fixed_extent<std::array<V, N>> : std::integral_constant<std::size_t, N> {};

    template <typename V, std::size_t N>
    struct fixed_extent<V[N]> : std::integral_constant<std::size_t, N> {};

    template <typename V, std::size_t E>
    struct fixed_extent<span<V, E>> : std::integral_constant<std::size_t, E> {};

    /// What a caller's container of a control's values is: whether a span views it (contiguous,
    /// with its data and its size), the value it holds, and its length where its type has one.
    template <typename C, typename = void>
    struct control_values {
        static constexpr bool        k_viewable = false;
        static constexpr std::size_t k_extent   = 0;
        using value                             = void;
    };

    template <typename C>
    struct control_values<
        C, std::void_t<decltype(std::data(std::declval<const C&>())), decltype(std::size(std::declval<const C&>()))>> {
        using pointer                           = decltype(std::data(std::declval<const C&>()));
        static constexpr bool        k_viewable = std::is_pointer<pointer>::value;
        static constexpr std::size_t k_extent   = k_viewable ? fixed_extent<C>::value : 0;
        using value = std::conditional_t<k_viewable, std::remove_const_t<std::remove_pointer_t<pointer>>, void>;
    };

} // namespace detail


/// A control given at a chain's call: a view of the caller's values, with the stage it drives
/// and its unit in its type. `control<Stage, Unit>(values)` makes one.
template <typename Stage, typename Unit, typename Value, std::size_t Extent>
class control_view {
  public:
    using stage_type                    = Stage;  ///< the stage it drives, by type or by name
    using unit_type                     = Unit;   ///< its unit
    using value_type                    = Value;  ///< what it holds
    static constexpr std::size_t extent = Extent; ///< its length, where its type has one

    /// A view of `values`.
    explicit constexpr control_view(span<const Value> values) noexcept
    : m_values(values) {}

    /// The values.
    constexpr span<const Value> values() const noexcept {
        return m_values;
    }

  private:
    span<const Value> m_values;
};


/// What `control` makes of a container that no span views: refused at the call.
template <typename Stage, typename Unit, std::size_t Extent>
class control_view<Stage, Unit, void, Extent> {
  public:
    using stage_type                    = Stage; ///< the stage it names
    using unit_type                     = Unit;  ///< its unit
    using value_type                    = void;  ///< none
    static constexpr std::size_t extent = 0;     ///< none
};


/// A control for the stage that answers to `Stage`, by its type, its name or what it holds, in `Unit`: a view of
/// `values`, any container a span views, one value for each frame of the call's input. `channel_strip.process(memory,
/// in, out, control<cutoff, unit::frequency>(sweep))`.
template <typename Stage, typename Unit, typename C>
constexpr auto control(const C& values) noexcept {
    using facts = detail::control_values<C>;
    if constexpr (facts::k_viewable) {
        using value = typename facts::value;
        return control_view<Stage, Unit, value, facts::k_extent>(
            span<const value>(std::data(values), std::size(values)));
    }
    else {
        static_cast<void>(values);
        return control_view<Stage, Unit, void, 0>{};
    }
}


/// A key for the stage that answers to `Stage`: a view of `values`, any container a span views,
/// its channels' values interleaved for each frame of the call's input.
/// `channel_strip.process(memory, in, out, key<duck>(voice))`.
template <typename Stage, typename C>
constexpr auto key(const C& values) noexcept {
    return catenae::control<Stage, key_kind>(values);
}


/// A backing given at a chain's reset: a writable view of the caller's values, with the stage it
/// backs in its type. `backing<Stage>(values)` makes one.
template <typename Stage, typename Value, bool Writable, bool Viewable = true>
class backing_view {
  public:
    using stage_type               = Stage; ///< the stage it backs, by its type, its name or its holder's
    using value_type               = Value; ///< what it holds
    static constexpr bool writable = true;  ///< a container the caller can write
    static constexpr bool viewable = true;  ///< a container a span views

    /// A view of `values`.
    explicit constexpr backing_view(span<Value> values) noexcept
    : m_values(values) {}

    /// The values.
    constexpr span<Value> values() const noexcept {
        return m_values;
    }

  private:
    span<Value> m_values;
};


/// What `backing` makes of a const container, a temporary or a value no span views: refused at
/// the reset, each in its own words.
template <typename Stage, typename Value, bool Viewable>
class backing_view<Stage, Value, false, Viewable> {
  public:
    using stage_type               = Stage;    ///< the stage it names
    using value_type               = Value;    ///< what it holds, where a span views it
    static constexpr bool writable = false;    ///< none
    static constexpr bool viewable = Viewable; ///< whether a span views it at all
};


namespace detail {

    /// Whether a container a span views gives its values to be written: asked only of one.
    template <typename C, bool Viewable = control_values<C>::k_viewable>
    struct backing_mutable : std::false_type {};

    template <typename C>
    struct backing_mutable<C, true>
    : std::bool_constant<!std::is_const<std::remove_pointer_t<decltype(std::data(std::declval<C&>()))>>::value> {};

} // namespace detail


/// A backing for the stage of type or name `Stage`, or for the one stage with a backing inside a
/// holder named `Stage`: a view of `values`, any container a span views that is neither const nor a
/// temporary (a span itself, which views, may be one), at least the stage's `backing_size()` values.
/// `echo.reset(memory.state, backing<slapback>(s_line))`.
template <typename Stage, typename C>
constexpr auto backing(C&& values) noexcept {
    using container = std::remove_reference_t<C>;
    using facts     = detail::control_values<container>;
    if constexpr (facts::k_viewable
                  && (std::is_lvalue_reference<C>::value || detail::is_span<std::remove_cv_t<container>>::value)
                  && detail::backing_mutable<container>::value) {
        using value = typename facts::value;
        return backing_view<Stage, value, true>(span<value>(std::data(values), std::size(values)));
    }
    else {
        static_cast<void>(values);
        return backing_view<Stage, typename facts::value, false, facts::k_viewable>{};
    }
}


namespace detail {

    template <typename T>
    struct is_backing_view : std::false_type {};

    template <typename St, typename V, bool W, bool Vw>
    struct is_backing_view<backing_view<St, V, W, Vw>> : std::true_type {};

    /// Whether a backing named `T` is an entry's: `T` is the type or the name of the stage it backs,
    /// or the name of a holder the entry is under.
    template <typename T, typename Entry>
    struct names_entry;

    template <typename T, typename St, typename V>
    struct names_entry<T, backing_at<St, V>> : answers_to<T, St> {};

    template <typename T, typename Name, typename Entry>
    struct names_entry<T, backing_under<Name, Entry>>
    : std::bool_constant<std::is_same<T, Name>::value || names_entry<T, Entry>::value> {};

    /// How many entries of a list a backing named `T` is.
    template <typename T, typename List>
    struct entries_named;

    template <typename T, typename... Es>
    struct entries_named<T, backing_list<Es...>> {
        static constexpr std::size_t k_count =
            (std::size_t{0} + ... + (names_entry<T, Es>::value ? std::size_t{1} : std::size_t{0}));
    };

    /// The one of `Ts` whose backing a reset's `T` binds: `sizeof...(Ts)` where `T` finds none, or
    /// more than one, which the reset refuses.
    template <typename T, typename... Ts>
    constexpr std::size_t member_backed() noexcept {
        const std::size_t named[] = {entries_named<T, typename stage_traits<Ts>::backings>::k_count...};
        std::size_t       total   = 0;
        std::size_t       at      = sizeof...(Ts);
        for (std::size_t i = 0; i < sizeof...(Ts); ++i) {
            total += named[i];
            at = named[i] != 0 ? i : at;
        }
        return total == 1 ? at : sizeof...(Ts);
    }

    /// How a reset's argument meets an entry: whether it names the entry's stage, and whether its
    /// values are the entry's.
    template <typename View, typename Entry, bool = is_backing_view<View>::value>
    struct backing_meets {
        static constexpr bool k_stage = false;
        static constexpr bool k_value = false;
    };

    template <typename View, typename Entry>
    struct backing_meets<View, Entry, true> {
        static constexpr bool k_stage = names_entry<typename View::stage_type, Entry>::value;
        static constexpr bool k_value = std::is_same<typename View::value_type, typename Entry::value_type>::value;
    };

    /// A reset's backings against a chain's list, in the order its refusals are asked.
    template <typename List, typename... Views>
    struct backing_facts;

    template <typename... Es, typename... Views>
    struct backing_facts<backing_list<Es...>, Views...> {
        template <typename E>
        static constexpr std::size_t k_given = (std::size_t{0} + ... + (backing_meets<Views, E>::k_stage ? 1u : 0u));
        template <typename V>
        static constexpr std::size_t k_named = (std::size_t{0} + ... + (backing_meets<V, Es>::k_stage ? 1u : 0u));
        template <typename V>
        static constexpr bool k_value_of = ((!backing_meets<V, Es>::k_stage || backing_meets<V, Es>::k_value) && ...);
        template <typename V, bool = is_backing_view<V>::value>
        struct writable : std::true_type {};
        template <typename V>
        struct writable<V, true> : std::bool_constant<V::writable> {};
        template <typename V, bool = is_backing_view<V>::value>
        struct viewable : std::true_type {};
        template <typename V>
        struct viewable<V, true> : std::bool_constant<V::viewable> {};

        static constexpr bool k_takes    = sizeof...(Es) != 0 || sizeof...(Views) == 0; // 1
        static constexpr bool k_views    = (is_backing_view<Views>::value && ...);      // 2
        static constexpr bool k_viewable = (viewable<Views>::value && ...);             // 2a
        static constexpr bool k_writable = (writable<Views>::value && ...);             // 3
        static constexpr bool k_stage    = ((k_named<Views> != 0) && ...);              // 4
        static constexpr bool k_one      = ((k_named<Views> <= 1) && ...);              // 5
        static constexpr bool k_once     = ((k_given<Es> <= 1) && ...);                 // 6
        static constexpr bool k_all      = ((k_given<Es> != 0) && ...);                 // 7
        static constexpr bool k_values   = (k_value_of<Views> && ...);                  // 8
    };

    /// Whether a reset's backings are those of `List`, each refusal printed alone in a backing's
    /// words. A chain asks it of its own list, and a named chain of that list under its name.
    template <typename List, typename... Bs>
    constexpr bool accepts_backings() noexcept {
        using facts      = backing_facts<List, Bs...>;
        constexpr bool a = facts::k_takes;
        constexpr bool v = a && facts::k_views;
        constexpr bool b = v && facts::k_viewable;
        constexpr bool c = b && facts::k_writable;
        constexpr bool d = c && facts::k_stage;
        constexpr bool e = d && facts::k_one;
        constexpr bool f = e && facts::k_once;
        constexpr bool g = f && facts::k_all;
        constexpr bool h = g && facts::k_values;
        static_assert(a, "catenae: this chain takes no backing");
        static_assert(!a || v, "catenae: a backing is given as backing<Stage>(values)");
        static_assert(!v || b, "catenae: a backing is a container a span views");
        static_assert(!b || c, "catenae: a backing is written: a container that is neither const nor a temporary");
        static_assert(
            !c || d,
            "catenae: a backing names no stage of this chain that takes one: it names the stage by its type or its "
            "name, or by the name of what holds it");
        static_assert(
            !d || e,
            "catenae: a backing's type or name finds more than one stage of this chain that takes one: name each "
            "stage, or its holder, and write that name in the backing (catenae/named.h)");
        static_assert(!e || f, "catenae: a backing is given twice");
        static_assert(!f || g, "catenae: a stage of this chain takes a backing the reset does not give");
        static_assert(!g || h, "catenae: a backing's values are its stage's backing_value");
        return h;
    }

    /// Where the first of a reset's views that names entry E is: `sizeof...(Views)` where none does.
    template <typename E, typename... Views>
    constexpr std::size_t backing_position() noexcept {
        const bool  meets[] = {backing_meets<Views, E>::k_stage..., false};
        std::size_t i       = 0;
        while (i < sizeof...(Views) && !meets[i]) {
            ++i;
        }
        return i;
    }

    /// Entry I of a backing list.
    template <std::size_t I, typename List>
    struct backing_entry;

    template <std::size_t I, typename... Es>
    struct backing_entry<I, backing_list<Es...>> {
        using type = std::tuple_element_t<I, std::tuple<Es...>>;
    };

    /// Where a backing's values are: what the audit level keeps apart from the state, from each
    /// other and from a call's buffers.
    struct backing_place {
        const void* at;    ///< its first value
        std::size_t bytes; ///< the bytes its stage uses
    };

    /// Where entry I of a list is in a reset's views: the values that name its stage, as many as
    /// `size` asks or as the view holds, if fewer.
    template <typename List, std::size_t I, typename... Bs>
    backing_place place_of(std::size_t size, const Bs&... bs) noexcept {
        using entry              = typename backing_entry<I, List>::type;
        constexpr std::size_t at = backing_position<entry, Bs...>();
        if constexpr (at < sizeof...(Bs)) {
            const auto        given  = detail::packed(bs...);
            const auto        values = pack_at<at>::get(given).values();
            const std::size_t used   = values.size() < size ? values.size() : size;
            return {values.data(), used * sizeof(typename entry::value_type)};
        }
        else {
            // A backing not given: the member's reset refuses it with its own message.
            static_cast<void>(size);
            return {nullptr, 0};
        }
    }

    /// One member brought to rest: with the view that names it where it owns a backing, its
    /// length checked at the boundary and its first `backing_size()` values given; through its
    /// own members where it holds a backing; as before where it takes none. Views that name
    /// none of its stages are another member's.
    template <typename T, typename... Bs>
    void reset_member(const T& configuration, state_of<T>& st, const Bs&... bs) noexcept {
        using traits = stage_traits<T>;
        if constexpr (traits::owns_backing) {
            using entry              = backing_at<T, typename T::backing_value>;
            constexpr std::size_t at = backing_position<entry, Bs...>();
            static_assert(at < sizeof...(Bs), "catenae: a stage of this chain takes a backing the reset does not give");
            if constexpr (at < sizeof...(Bs)) {
                const auto        given  = detail::packed(bs...);
                const auto        values = pack_at<at>::get(given).values();
                const std::size_t size   = configuration.backing_size();
                check_always(values.size() >= size, check::backing_length);
                configuration.reset(st, values.first(size));
            }
        }
        else if constexpr (traits::has_backing) {
            configuration.reset_backings(st, bs...);
        }
        else {
            traits::reset(configuration, st);
        }
    }

    /// Each backing's size a member asks, in the order of its list: its own, a holder's members'
    /// through its `backing_sizes()`, or none.
    template <typename T>
    auto backing_sizes_of(const T& configuration) noexcept {
        using traits = stage_traits<T>;
        if constexpr (traits::owns_backing) {
            return std::array<std::size_t, 1>{configuration.backing_size()};
        }
        else if constexpr (traits::has_backing) {
            return configuration.backing_sizes();
        }
        else {
            static_cast<void>(configuration);
            return std::array<std::size_t, 0>{};
        }
    }

    /// Lists of sizes end to end.
    template <std::size_t... Ns>
    std::array<std::size_t, (std::size_t{0} + ... + Ns)>
    join_sizes(const std::array<std::size_t, Ns>&... parts) noexcept {
        std::array<std::size_t, (std::size_t{0} + ... + Ns)> all{};
        std::size_t                                          i   = 0;
        const auto                                           put = [&all, &i](const auto& part) {
            for (const std::size_t v : part) {
                all[i++] = v;
            }
        };
        (put(parts), ...);
        static_cast<void>(put);
        return all;
    }

} // namespace detail


namespace detail {

    template <typename T>
    struct is_control_view : std::false_type {};

    template <typename Stage, typename Unit, typename V, std::size_t E>
    struct is_control_view<control_view<Stage, Unit, V, E>> : std::true_type {};

    /// Whether a call's argument is a key's: its refusals are then printed in a key's words.
    template <typename T>
    struct is_key_view : std::false_type {};

    template <typename Stage, typename V, std::size_t E>
    struct is_key_view<control_view<Stage, key_kind, V, E>> : std::true_type {};

    /// How a call's argument meets an entry: whether it names the entry's stage, whether its
    /// unit is the entry's too, and whether its values are of the entry's port.
    template <typename View, typename Entry, bool = is_control_view<View>::value>
    struct view_meets {
        static constexpr bool k_stage = false;
        static constexpr bool k_entry = false;
        static constexpr bool k_value = false;
    };

    template <typename View, typename St, typename P>
    struct view_meets<View, control_at<St, P>, true> {
        static constexpr bool k_stage = answers_to<typename View::stage_type, St>::value;
        static constexpr bool k_entry = k_stage && std::is_same<typename View::unit_type, typename P::unit_type>::value;
        static constexpr bool k_value = std::is_same<typename View::value_type, typename P::value_type>::value;
    };

    /// A call's controls against a chain's list, in the order the call's refusals are asked.
    /// `Frames` is a fixed extent's frames, or dynamic_extent.
    template <std::size_t Frames, typename List, typename... Views>
    struct call_facts;

    template <std::size_t Frames, typename... Es, typename... Views>
    struct call_facts<Frames, control_list<Es...>, Views...> {
        template <typename E>
        static constexpr std::size_t k_given = (std::size_t{0} + ... + (view_meets<Views, E>::k_entry ? 1u : 0u));
        template <typename V>
        static constexpr std::size_t k_stages = (std::size_t{0} + ... + (view_meets<V, Es>::k_stage ? 1u : 0u));
        template <typename V>
        static constexpr std::size_t k_entries = (std::size_t{0} + ... + (view_meets<V, Es>::k_entry ? 1u : 0u));
        template <typename V>
        static constexpr bool k_values_of = ((!view_meets<V, Es>::k_entry || view_meets<V, Es>::k_value) && ...);

        /// The values a frame of the entry a view meets: 1 for a control, its channels for a key.
        template <typename V>
        static constexpr std::size_t k_width =
            (std::size_t{0} + ... + (view_meets<V, Es>::k_entry ? Es::port_type::values_per_frame : 0u));

        template <typename V, bool = is_control_view<V>::value>
        struct fits {
            static constexpr bool k_value = true;
        };

        template <typename V>
        struct fits<V, true> {
            static constexpr bool k_value =
                Frames == dynamic_extent || V::extent == dynamic_extent || V::extent == Frames * k_width<V>;
        };

        /// Each refusal asked of the controls (`Key` false) or of the key (`Key` true) alone, so
        /// that one about a key is printed in a key's words. A key's stage and unit are one
        /// question: a key names a stage that takes one or names none.
        template <bool Key>
        struct asked {
            template <typename V>
            static constexpr bool k_mine = is_key_view<V>::value == Key;
            template <typename E>
            static constexpr bool k_mine_entry = std::is_same<typename E::port_type::unit_type, key_kind>::value == Key;
            template <typename V>
            static constexpr std::size_t k_named = Key ? k_entries<V> : k_stages<V>;

            // A bare argument is neither's: refused as given bare where the chain takes either.
            static constexpr bool k_none_given = ((!is_control_view<Views>::value || !k_mine<Views>) && ...);
            static constexpr bool k_takes =
                (k_mine_entry<Es> || ...)
                || (Key || sizeof...(Es) != 0 ? k_none_given : ((!k_mine<Views>) && ...));        // 1
            static constexpr bool k_stage   = ((!k_mine<Views> || k_named<Views> != 0) && ...);   // 3
            static constexpr bool k_unit    = ((!k_mine<Views> || k_entries<Views> != 0) && ...); // 4
            static constexpr bool k_once    = ((!k_mine_entry<Es> || k_given<Es> <= 1) && ...);   // 5
            static constexpr bool k_all     = ((!k_mine_entry<Es> || k_given<Es> != 0) && ...);   // 6
            static constexpr bool k_values  = ((!k_mine<Views> || k_values_of<Views>) && ...);    // 7
            static constexpr bool k_lengths = ((!k_mine<Views> || fits<Views>::k_value) && ...);  // 8
        };

        static constexpr bool k_takes   = asked<false>::k_takes && asked<true>::k_takes;     // 1
        static constexpr bool k_views   = (is_control_view<Views>::value && ...);            // 2
        static constexpr bool k_stage   = asked<false>::k_stage && asked<true>::k_stage;     // 3
        static constexpr bool k_unit    = asked<false>::k_unit && asked<true>::k_unit;       // 4
        static constexpr bool k_once    = asked<false>::k_once && asked<true>::k_once;       // 5
        static constexpr bool k_all     = asked<false>::k_all && asked<true>::k_all;         // 6
        static constexpr bool k_values  = asked<false>::k_values && asked<true>::k_values;   // 7
        static constexpr bool k_lengths = asked<false>::k_lengths && asked<true>::k_lengths; // 8

        /// Where entry E's control is among the call's.
        template <typename E>
        static constexpr std::size_t position() noexcept {
            const bool  meets[] = {view_meets<Views, E>::k_entry..., false};
            std::size_t i       = 0;
            while (i < sizeof...(Views) && !meets[i]) {
                ++i;
            }
            return i;
        }
    };

    /// Each control's values, in the list's order, from the call's in any order.
    template <typename List, typename... Views>
    struct ordering;

    template <typename... Es, typename... Views>
    struct ordering<control_list<Es...>, Views...> {
        using facts = call_facts<dynamic_extent, control_list<Es...>, Views...>;

        static constexpr control_spans_t<control_list<Es...>> get(const Views&... views) noexcept {
            if constexpr (sizeof...(Es) == 0) {
                return {};
            }
            else {
                const auto given = detail::packed(views...);
                return detail::packed(pack_at<facts::template position<Es>()>::get(given).values()...);
            }
        }
    };

} // namespace detail


/// What a chain and a chain with its own chunk share: everything but the chunk.
template <std::size_t Chunk, typename... Stages>
class chain_body {
    static_assert(sizeof...(Stages) >= 1, "catenae: a chain has at least one stage");
    static_assert(Chunk >= 1, "catenae: a chain's chunk is at least one frame");
    static_assert((detail::admit<Stages>::k_value && ...), "catenae: a chain's members are stages");
    static_assert(detail::joints<0, Stages...>::value, "catenae: a chain's joints hold");
    static_assert(detail::controls_enter_where_they_may<Stages...>(),
                  "catenae: a stage that takes a control or a key follows only frame-synchronous stages of ratio 1");

    using plan                           = detail::chain_plan<Chunk, Stages...>;
    static constexpr std::size_t k_count = sizeof...(Stages);
    template <std::size_t I>
    using stage_t = typename plan::template stage_t<I>;
    template <std::size_t I>
    using in_views_t = detail::views<typename plan::template in_port_t<I>>;
    template <std::size_t I>
    using out_views_t                      = detail::views<typename plan::template out_port_t<I>>;
    static constexpr std::uint32_t k_ready = 0x52454459u;

  public:
    /// The port the chain reads: its first stage's.
    using input_port = typename stage_traits<stage_t<0>>::input_port;

    /// The port the chain writes: its last stage's.
    using output_port = typename stage_traits<stage_t<k_count - 1>>::output_port;

    /// The controls inside the chain, each with the stage it drives: its stages' lists end to
    /// end, through every holder that carries one (CAT-CONTROL-003).
    using controls = typename detail::concat_controls<typename stage_traits<Stages>::controls...>::type;
    static_assert(detail::entries_distinct<controls>::value,
                  "catenae: a stage with a control or a key has one type or name in its chain, and an emit or an "
                  "overlay its generator's type too: give one of the two a name of its own (catenae/named.h)");

  private:
    static constexpr bool k_has_controls                               = controls::size != 0;
    using control_spans_t                                              = detail::control_spans_t<controls>;
    static constexpr std::array<std::size_t, k_count + 1> k_control_at = detail::control_offsets<Stages...>();
    using in_views                                                     = detail::views<input_port>;
    using out_views                                                    = detail::views<output_port>;
    using in_value                                                     = typename input_port::value_type;
    using out_value                                                    = typename output_port::value_type;
    using in_view_t                                                    = typename input_port::input_view;
    using out_view_t                                                   = typename output_port::output_view;
    static constexpr std::size_t  k_leaf_count                         = plan::k_leaves.size();
    static constexpr detail::pace k_pace = detail::composed_pace(plan::k_leaves.data(), k_leaf_count, 1);

    /// The member whose controls or key a call's `T` reaches, through every holder that carries
    /// one: `k_count` where there is none.
    template <typename T>
    static constexpr std::size_t k_carrying = detail::member_answering<T, controls, k_count>(k_control_at);

    /// The one member that answers to `T`, or the refusal that says why none does.
    template <typename T>
    using found = detail::answering<T, k_carrying<T>, detail::member_backed<T, Stages...>(), Stages...>;

  public:
    /// L/M: the product of the stages' ratios.
    static constexpr ratio rate_ratio = reduce(detail::composed_rate(plan::k_leaves.data(), k_leaf_count));

    /// The smallest n for which the frames reaching every stage are whole groups of it.
    static constexpr std::size_t input_group    = detail::composed_group(plan::k_leaves.data(), k_leaf_count);
    static constexpr ratio       max_shortfall  = k_pace.shortfall; ///< composed
    static constexpr ratio       max_lead       = k_pace.lead;      ///< composed
    static constexpr std::size_t output_quantum = k_pace.quantum;   ///< the q leaving the last stage

    /// n frames in always write exactly n L/M: derived from input_group, never declared.
    static constexpr bool is_frame_synchronous = input_group == 1;

    /// In place when every stage is.
    static constexpr bool is_in_place = (stage_traits<Stages>::is_in_place && ...);

    /// Exact when every stage's latency is.
    static constexpr bool has_exact_latency = (stage_traits<Stages>::has_exact_latency && ...);

    /// The exact latency in output frames, when has_exact_latency; 0 otherwise.
    static constexpr ratio exact_latency =
        has_exact_latency ? detail::composed_exact_latency<Stages...>() : ratio{0, 1};

    /// The frames of its input the chain works on at a time.
    static constexpr std::size_t chunk = Chunk;

    /// The backings its stages take, each with the stage it backs.
    using backings = typename detail::concat_backings<typename stage_traits<Stages>::backings...>::type;

  private:
    /// What a chain with a backing records at the audit level: each backing's size at reset,
    /// which each call compares with its stage's design.
    static constexpr bool k_records = detail::k_audit_level && backings::size != 0;

    struct plain_state {
        /// The chain this is the state of, for a function given a state alone: `chain<Stages...>` at
        /// the default chunk, which a `chunked_chain` of that chunk is too.
        using chain_type =
            std::conditional_t<Chunk == default_chunk, chain<Stages...>, chunked_chain<Chunk, Stages...>>;

        detail::pack<state_of<Stages>...> stages;  ///< each stage's own
        std::uint32_t                     ready;   ///< set by reset, checked at the audit level
        std::uint32_t                     flushed; ///< zero frames a flush has fed so far
    };

    struct recording_state {
        /// The chain this is the state of, as a plain_state's.
        using chain_type =
            std::conditional_t<Chunk == default_chunk, chain<Stages...>, chunked_chain<Chunk, Stages...>>;

        detail::pack<state_of<Stages>...>                 stages;  ///< each stage's own
        std::uint32_t                                     ready;   ///< set by reset, checked at the audit level
        std::uint32_t                                     flushed; ///< zero frames a flush has fed so far
        std::array<std::size_t, backings::size>           bound;   ///< each backing's size at reset
        std::array<detail::backing_place, backings::size> places;  ///< where each backing's values are
    };

  public:
    /// What one instance remembers: its stages' states, whether it was reset, and how far
    /// a flush has gone; at the audit level, a chain with a backing records each one's size.
    /// Plain storage, so a static one is in .bss.
    using state = std::conditional_t<k_records, recording_state, plain_state>;

    /// What a call needs and nothing keeps: the stages' workspaces, the buffers between
    /// them, and a chunk of the zeros a flush feeds. One per thread; never initialised.
    struct workspace {
        detail::pack<workspace_of<Stages>...>                      stages;  ///< each stage's own
        typename plan::buffers                                     buffers; ///< between the stages
        std::array<in_value, Chunk * input_port::values_per_frame> zeros;   ///< what a flush feeds
    };

    /// The chain of these configurations.
    explicit constexpr chain_body(const Stages&... stages) noexcept
    : m_stages(detail::packed(stages...)) {}

    /// The chain of each stage's default configuration, when every stage has one;
    /// `constexpr` when theirs are, so a named chain is written `constexpr C c{};`.
    template <bool Every = (std::is_default_constructible<Stages>::value && ...), std::enable_if_t<Every, int> = 0>
    constexpr chain_body() noexcept
    : m_stages(detail::packed(Stages{}...)) {}

    /// Stage I's configuration.
    template <std::size_t I>
    constexpr const stage_t<I>& stage() const noexcept {
        return detail::pack_at<I>::get(m_stages);
    }

    /// Stage I's configuration, to change a parameter between calls.
    template <std::size_t I>
    constexpr stage_t<I>& stage() noexcept {
        return detail::pack_at<I>::get(m_stages);
    }

    /// Stage I's part of a state: where a meter's reading is read.
    template <std::size_t I>
    static constexpr const state_of<stage_t<I>>& stage_state(const state& st) noexcept {
        return detail::pack_at<I>::get(st.stages);
    }

    /// Stage I's part of a state.
    template <std::size_t I>
    static constexpr state_of<stage_t<I>>& stage_state(state& st) noexcept {
        return detail::pack_at<I>::get(st.stages);
    }

    /// The configuration of the one stage that answers to `T`: of type `T`, named `T`, or with no
    /// name and holding a `T` (`catenae/named.h`): `channel_strip.stage<gain<float, 2>>()`. A chain
    /// with two stages of one type reaches them by position, or by a name each. One of type `T` or
    /// named `T` beside a holder of a `T` with no name is refused, neither preferred, as is such a
    /// holder where a call's control or key of `T` reaches another stage: the holder takes a name.
    template <typename T>
    constexpr const typename found<T>::type& stage() const noexcept {
        return detail::pack_at<found<T>::k_index>::get(m_stages);
    }

    /// The configuration of the one stage that answers to `T`, to change a parameter
    /// between calls.
    template <typename T>
    constexpr typename found<T>::type& stage() noexcept {
        return detail::pack_at<found<T>::k_index>::get(m_stages);
    }

    /// The part of a state that belongs to the one stage that answers to `T`.
    template <typename T>
    static constexpr const state_of<typename found<T>::type>& stage_state(const state& st) noexcept {
        return detail::pack_at<found<T>::k_index>::get(st.stages);
    }

    /// The part of a state that belongs to the one stage that answers to `T`.
    template <typename T>
    static constexpr state_of<typename found<T>::type>& stage_state(state& st) noexcept {
        return detail::pack_at<found<T>::k_index>::get(st.stages);
    }

    /// Each stage resets its own part, in place, and the state is ready. Before the first
    /// process, and afterwards only between calls, on the thread that runs the chain. A chain
    /// whose stages take a backing takes each after the state, as `backing<Stage>(values)`, in
    /// any order, and checks that each holds the stage's `backing_size()` values.
    template <typename... Bs>
    void reset(state& st, const Bs&... bs) const noexcept {
        if constexpr (detail::accepts_backings<backings, Bs...>()) {
            if constexpr (k_records) {
                // Before any stage writes: no two backings share a byte, and none is the state's.
                const auto places = places_of(std::make_index_sequence<backings::size>{}, bs...);
                check_audit(places_apart(places, &st), check::buffers_overlap);
            }
            reset_backings(st, bs...);
        }
    }

    /// The same over one instance's memory.
    template <typename... Bs>
    void reset(memory<state, workspace>& m, const Bs&... bs) const noexcept {
        reset(m.state, bs...);
    }

    /// The trusted form: what an enclosing holder calls with every backing of its own call, each
    /// member taking the views that name its stages.
    template <typename... Bs>
    void reset_backings(state& st, const Bs&... bs) const noexcept {
        reset_from<0>(st, bs...);
        st.ready   = k_ready;
        st.flushed = 0;
        if constexpr (k_records) {
            st.bound  = backing_sizes();
            st.places = places_of(std::make_index_sequence<backings::size>{}, bs...);
        }
    }

    /// Each backing's size its stage's design asks, in the order of `backings`: what a caller
    /// sizes each from.
    std::array<std::size_t, backings::size> backing_sizes() const noexcept {
        return sizes_from(std::make_index_sequence<k_count>{});
    }

    /// The most frames a call of n frames writes, from any state.
    static constexpr std::size_t max_outputs_for(std::size_t n) noexcept {
        return most_out<0>(n);
    }

    /// Exactly what the first n frames write from rest: each stage's count from rest, composed.
    static constexpr std::size_t outputs_from_rest(std::size_t n) noexcept {
        return from_rest<0>(n);
    }

    /// Exactly what the next call of n frames writes.
    constexpr std::size_t outputs_for(const state& st, std::size_t n) const noexcept {
        return out_from<0>(st, n);
    }

    /// The smallest n with outputs_for(n) >= k.
    constexpr std::size_t frames_needed(const state& st, std::size_t k) const noexcept {
        return need_from<k_count - 1>(st, k);
    }

    /// Each stage's latency carried to the output rate, summed.
    stage_latency latency() const noexcept {
        stage_latency total{0.0f, 0.0f};
        latency_from<0>(total);
        return total;
    }

    /// The latency of the stages ahead of the stage `T`, in frames of the rate it runs at: a
    /// direct member of type `T` or named `T`; or a stage with a control, found through every
    /// holder that carries one; or a direct member that holds a `T`, each asked in that order.
    /// Refused, as `stage<T>()` is, where one direct member is of type `T` or named `T` and another
    /// with no name holds a `T` or a stage named `T`. A sum made at run time, as `latency()` is
    /// (CAT-CHAIN-023).
    template <typename T>
    stage_latency latency_before() const noexcept {
        constexpr std::size_t entry = k_carrying<T>;
        if constexpr (detail::k_found_two_ways<T, Stages...>) {
            static_assert(!detail::k_found_two_ways<T, Stages...>,
                          "catenae: latency_before<T>(): T is the type or the name of one stage of this chain, "
                          "and an emit, overlay, steady or tap without a name holds a T, or a stage named T: give "
                          "the holder a name (catenae/named.h)");
            return {};
        }
        else if constexpr (detail::count_by_name<T, Stages...>() != 0) {
            constexpr std::size_t at = found<T>::k_index;
            return latency_ahead<at>();
        }
        else if constexpr (entry < k_count) {
            const stage_latency ahead = latency_ahead<entry>();
            const stage_latency own   = inner_latency_before<T, entry>();
            return {ahead.nominal + own.nominal, ahead.deviation + own.deviation};
        }
        else if constexpr (detail::count_among<T, Stages...>() != 0) {
            constexpr std::size_t at = found<T>::k_index;
            return latency_ahead<at>();
        }
        else {
            static_assert(
                detail::count_among<T, Stages...>() != 0,
                "catenae: latency_before<T>(): this chain has no stage of type T, none named T and no emit, "
                "overlay, steady or tap without a name that holds a T, or a stage named T, among its members or its "
                "controls");
            return {};
        }
    }

    /// Zero input frames after which the output is silence within each stage's residue:
    /// each stage's tail plus what it needs to drain the stages after it. The sum must fit
    /// the flush counter, as must the practical tail when requested (CAT-CHAIN-032).
    std::size_t tail_frames() const noexcept {
        return tail_back<k_count - 1>(0, tail::exact);
    }

    /// The same, from each stage's practical tail.
    std::size_t practical_tail_frames() const noexcept {
        return tail_back<k_count - 1>(0, tail::practical);
    }

    /// The largest of the stages' own residues, each at its own output: a chain does not
    /// carry one through later stages' gains. The residues that are their stages' types' are
    /// compared in a constant expression and the rest by their bits, so the answer is the same
    /// whatever the thread's flush-to-zero bits (CAT-CHAIN-018).
    float flush_residue() const noexcept {
        return residue_from<0>(k_largest_typed_residue);
    }

    /// The trusted form: the work a chunk at a time, no check. What an enclosing chain calls.
    /// A chain with controls takes one view for each entry of its list, in its order, and has
    /// no form without them.
    template <typename... Cs, std::enable_if_t<detail::k_spans_are<controls, Cs...>, int> = 0>
    std::size_t run(state& st, workspace& ws, in_view_t in, out_view_t out, Cs... cs) const noexcept {
        if constexpr (!k_has_controls) {
            const std::size_t frames = in_views::frames(in);
            std::size_t       done   = 0;
            std::size_t       made   = 0;
            while (done < frames) {
                const std::size_t n = std::min(Chunk, frames - done);
                made += step<0>(st, ws, in_views::slice(in, done, n), out, made);
                done += n;
            }
            return made;
        }
        else {
            return run_over(st, ws, in, out, control_spans_t{cs...});
        }
    }

    /// The trusted form with every control held where the last frame left it, or at its rest
    /// before any frame: what a flush runs, and an enclosing holder's held form (CAT-CONTROL-007).
    template <bool Has = k_has_controls, std::enable_if_t<Has, int> = 0>
    std::size_t run_held(state& st, workspace& ws, in_view_t in, out_view_t out) const noexcept {
        return run_over(st, ws, in, out, detail::held_controls{});
    }

    /// The caller's entry: whole frames in, room for what they write, then run. A chain with
    /// controls takes each after `out`, as `control<Stage, Unit>(values)`, in any order, and
    /// checks that each holds one value for each frame of `in` (CAT-CHAIN-021).
    template <typename... Cs>
    [[nodiscard]] std::size_t process(state& st, workspace& ws, in_view_t in, out_view_t out,
                                      const Cs&... cs) const noexcept {
        if constexpr (!k_has_controls && sizeof...(Cs) == 0) {
            check_always(in_views::whole(in), check::input_not_whole_frames);
            const std::size_t frames = in_views::frames(in);
            check_always(out_views::frames(out) >= outputs_for(st, frames), check::output_too_small);
            return enter(st, ws, in, out, frames);
        }
        else if constexpr (accepts<dynamic_extent, Cs...>()) {
            check_always(in_views::whole(in), check::input_not_whole_frames);
            const std::size_t frames = in_views::frames(in);
            (check_length<Cs>(cs, frames), ...);
            check_always(out_views::frames(out) >= outputs_for(st, frames), check::output_too_small);
            return enter_with(st, ws, in, out, frames, cs...);
        }
        else {
            return 0;
        }
    }

    /// The caller's entry, over one instance's memory.
    template <typename... Cs>
    [[nodiscard]] std::size_t process(memory<state, workspace>& m, in_view_t in, out_view_t out,
                                      const Cs&... cs) const noexcept {
        return process(m.state, m.workspace, in, out, cs...);
    }

    /// The caller's entry for planar audio in its own containers: Ch channels in a
    /// `std::array`, or a class derived from one, each channel a container a span views. It
    /// is chosen only where the entry above cannot take the arguments, and its views are
    /// made and then checked as that entry checks them. An output that is const or a
    /// temporary holds views, since nothing is written through a const container
    /// (CAT-CHAIN-019).
    template <typename In, typename Out, typename... Cs,
              std::enable_if_t<detail::k_takes_channels<input_port, output_port, const In&, Out&&>, int> = 0>
    [[nodiscard]] std::size_t process(state& st, workspace& ws, const In& in, Out&& out,
                                      const Cs&... cs) const noexcept {
        detail::out_channels_t<Out>& channels = out;
        return process(st, ws, in_views::in_of_channels(in), out_views::out_of_channels(channels), cs...);
    }

    /// The same, over one instance's memory.
    template <typename In, typename Out, typename... Cs,
              std::enable_if_t<detail::k_takes_channels<input_port, output_port, const In&, Out&&>, int> = 0>
    [[nodiscard]] std::size_t process(memory<state, workspace>& m, const In& in, Out&& out,
                                      const Cs&... cs) const noexcept {
        return process(m.state, m.workspace, in, std::forward<Out>(out), cs...);
    }

    /// The caller's entry for fixed extents: every size checked by the compiler. Through a
    /// chain that is not frame-synchronous it returns the frames written, which depend on
    /// where the calls before it left the state.
    template <std::size_t N, std::size_t M, typename... Cs, typename P = input_port,
              bool Synchronous = is_frame_synchronous,
              std::enable_if_t<!Synchronous && !detail::k_is_planar<P> && !detail::k_is_planar<output_port>, int> = 0>
    [[nodiscard]] std::size_t process(state& st, workspace& ws, const std::array<in_value, N>& in,
                                      std::array<out_value, M>& out, const Cs&... cs) const noexcept {
        return fixed<N, M>(st, ws, in_view_t(in), out_view_t(out), cs...);
    }

    /// A fixed extent in built-in arrays.
    template <std::size_t N, std::size_t M, typename... Cs, typename P = input_port,
              bool Synchronous = is_frame_synchronous,
              std::enable_if_t<!Synchronous && !detail::k_is_planar<P> && !detail::k_is_planar<output_port>, int> = 0>
    [[nodiscard]] std::size_t process(state& st, workspace& ws, const in_value (&in)[N], out_value (&out)[M],
                                      const Cs&... cs) const noexcept {
        return fixed<N, M>(st, ws, in_view_t(in), out_view_t(out), cs...);
    }

    /// A fixed extent in spans.
    template <std::size_t N, std::size_t M, typename... Cs, typename P = input_port,
              bool Synchronous      = is_frame_synchronous,
              std::enable_if_t<!Synchronous && N != dynamic_extent && M != dynamic_extent
                                   && !detail::k_is_planar<P> && !detail::k_is_planar<output_port>,
                               int> = 0>
    [[nodiscard]] std::size_t process(state& st, workspace& ws, span<const in_value, N> in, span<out_value, M> out,
                                      const Cs&... cs) const noexcept {
        return fixed<N, M>(st, ws, in_view_t(in), out_view_t(out), cs...);
    }

    /// A fixed extent, over one instance's memory.
    template <std::size_t N, std::size_t M, typename... Cs, typename P = input_port,
              bool Synchronous = is_frame_synchronous,
              std::enable_if_t<!Synchronous && !detail::k_is_planar<P> && !detail::k_is_planar<output_port>, int> = 0>
    [[nodiscard]] std::size_t process(memory<state, workspace>& m, const std::array<in_value, N>& in,
                                      std::array<out_value, M>& out, const Cs&... cs) const noexcept {
        return process(m.state, m.workspace, in, out, cs...);
    }

    /// A fixed extent through a frame-synchronous chain: nothing is returned, because the
    /// frames written are N L/M by the types, whatever came before (CAT-CHAIN-015).
    template <std::size_t N, std::size_t M, typename... Cs, typename P = input_port,
              bool Synchronous = is_frame_synchronous,
              std::enable_if_t<Synchronous && !detail::k_is_planar<P> && !detail::k_is_planar<output_port>, int> = 0>
    void process(state& st, workspace& ws, const std::array<in_value, N>& in, std::array<out_value, M>& out,
                 const Cs&... cs) const noexcept {
        static_cast<void>(fixed<N, M>(st, ws, in_view_t(in), out_view_t(out), cs...));
    }

    /// The same in built-in arrays.
    template <std::size_t N, std::size_t M, typename... Cs, typename P = input_port,
              bool Synchronous = is_frame_synchronous,
              std::enable_if_t<Synchronous && !detail::k_is_planar<P> && !detail::k_is_planar<output_port>, int> = 0>
    void process(state& st, workspace& ws, const in_value (&in)[N], out_value (&out)[M],
                 const Cs&... cs) const noexcept {
        static_cast<void>(fixed<N, M>(st, ws, in_view_t(in), out_view_t(out), cs...));
    }

    /// The same in spans of static extent.
    template <std::size_t N, std::size_t M, typename... Cs, typename P = input_port,
              bool Synchronous      = is_frame_synchronous,
              std::enable_if_t<Synchronous && N != dynamic_extent && M != dynamic_extent
                                   && !detail::k_is_planar<P> && !detail::k_is_planar<output_port>,
                               int> = 0>
    void process(state& st, workspace& ws, span<const in_value, N> in, span<out_value, M> out,
                 const Cs&... cs) const noexcept {
        static_cast<void>(fixed<N, M>(st, ws, in_view_t(in), out_view_t(out), cs...));
    }

    /// The same, over one instance's memory.
    template <std::size_t N, std::size_t M, typename... Cs, typename P = input_port,
              bool Synchronous = is_frame_synchronous,
              std::enable_if_t<Synchronous && !detail::k_is_planar<P> && !detail::k_is_planar<output_port>, int> = 0>
    void process(memory<state, workspace>& m, const std::array<in_value, N>& in, std::array<out_value, M>& out,
                 const Cs&... cs) const noexcept {
        static_cast<void>(fixed<N, M>(m.state, m.workspace, in_view_t(in), out_view_t(out), cs...));
    }

    /// The entry's checks of a call, and nothing run: what `process` checks of the same
    /// arguments, in its order, the state and the buffers left as they were. In every build, whole
    /// frames in, each control's and the key's length, and room in the output; at the audit level,
    /// a state that was reset, each backing of the size its design asks, no backing over the
    /// input or the output, and no control or key over the output. A caller that runs one call in
    /// parts checks the whole of it here first (CAT-CHAIN-033).
    template <typename... Cs>
    void check_call(const state& st, in_view_t in, out_view_t out, const Cs&... cs) const noexcept {
        if constexpr (!k_has_controls && sizeof...(Cs) == 0) {
            check_always(in_views::whole(in), check::input_not_whole_frames);
            check_always(out_views::frames(out) >= outputs_for(st, in_views::frames(in)), check::output_too_small);
            check_audit(st.ready == k_ready, check::state_not_reset);
            check_bound(st);
            check_apart(st, in, out);
        }
        else if constexpr (accepts<dynamic_extent, Cs...>()) {
            check_always(in_views::whole(in), check::input_not_whole_frames);
            const std::size_t frames = in_views::frames(in);
            (check_length<Cs>(cs, frames), ...);
            check_always(out_views::frames(out) >= outputs_for(st, frames), check::output_too_small);
            check_audit(st.ready == k_ready, check::state_not_reset);
            check_bound(st);
            check_apart(st, in, out);
            (check_audit(apart_from_output(cs, out), check::buffers_overlap), ...);
        }
        else {
            static_cast<void>(st);
            static_cast<void>(in);
            static_cast<void>(out);
            (static_cast<void>(cs), ...);
        }
    }

    /// A call that `check_call` has passed, or a part of one: `process` without its checks of
    /// the caller's buffers, so the same frames, the same state, and a flush's tail started
    /// again by new input. It takes each control and the key as `process` does, in any order.
    /// It trusts that the input is whole frames, that each control and the key has the part's
    /// length and that the output has room; at the audit level it makes the entry's other
    /// checks again, of the state and the backings as they then are (CAT-CHAIN-034).
    template <typename... Cs>
    std::size_t run_call(state& st, workspace& ws, in_view_t in, out_view_t out, const Cs&... cs) const noexcept {
        if constexpr (!k_has_controls && sizeof...(Cs) == 0) {
            return enter(st, ws, in, out, in_views::frames(in));
        }
        else if constexpr (accepts<dynamic_extent, Cs...>()) {
            return enter_with(st, ws, in, out, in_views::frames(in), cs...);
        }
        else {
            return 0;
        }
    }

    /// The end of the stream, resumable: feeds zeros until the output cannot take another
    /// burst or the tail is fed, and returns the frames written (which may be 0 while a
    /// segmented stage fills). It is finished when flush_remaining is 0.
    [[nodiscard]] std::size_t flush(state& st, workspace& ws, out_view_t out,
                                    tail which = tail::practical) const noexcept {
        check_always(out_views::frames(out) >= max_outputs_for(1), check::flush_output_too_small);
        return drain(st, ws, out, which);
    }

    /// The end of the stream, over one instance's memory.
    [[nodiscard]] std::size_t flush(memory<state, workspace>& m, out_view_t out,
                                    tail which = tail::practical) const noexcept {
        return flush(m.state, m.workspace, out, which);
    }

    /// The end of the stream into a fixed extent, which the compiler checks holds a burst.
    template <std::size_t M, typename P = output_port, std::enable_if_t<!detail::k_is_planar<P>, int> = 0>
    [[nodiscard]] std::size_t flush(state& st, workspace& ws, std::array<out_value, M>& out,
                                    tail which = tail::practical) const noexcept {
        static_assert(M >= max_outputs_for(1) * output_port::values_per_frame,
                      "catenae: a flush's output holds at least one burst, max_outputs_for(1) frames");
        return drain(st, ws, out_view_t(out), which);
    }

    /// The end of the stream into planar channels in the caller's own containers, taken as
    /// process takes them (CAT-CHAIN-019).
    template <typename Out, std::enable_if_t<detail::k_flushes_into_channels<output_port, Out&&>, int> = 0>
    [[nodiscard]] std::size_t flush(state& st, workspace& ws, Out&& out, tail which = tail::practical) const noexcept {
        detail::out_channels_t<Out>& channels = out;
        return flush(st, ws, out_views::out_of_channels(channels), which);
    }

    /// The same, over one instance's memory.
    template <typename Out, std::enable_if_t<detail::k_flushes_into_channels<output_port, Out&&>, int> = 0>
    [[nodiscard]] std::size_t flush(memory<state, workspace>& m, Out&& out,
                                    tail which = tail::practical) const noexcept {
        return flush(m.state, m.workspace, std::forward<Out>(out), which);
    }

    /// Zero frames still to feed before the flush is finished.
    std::size_t flush_remaining(const state& st, tail which = tail::practical) const noexcept {
        const std::size_t total = which == tail::exact ? tail_frames() : practical_tail_frames();
        const std::size_t fed   = st.flushed;
        return fed >= total ? 0 : total - fed;
    }

  private:
    template <std::size_t N, std::size_t M>
    static constexpr void fixed_block() noexcept {
        static_assert(N % input_port::values_per_frame == 0,
                      "catenae: a fixed input extent is a whole number of frames");
        static_assert((N / input_port::values_per_frame) % input_group == 0,
                      "catenae: a fixed extent must be a whole number of the chain's input groups; "
                      "wrap the chain in steady<>");
        static_assert(M >= max_outputs_for(N / input_port::values_per_frame) * output_port::values_per_frame,
                      "catenae: a fixed output extent holds max_outputs_for of the input extent");
    }

    /// Whether a call's controls are what the chain takes: each refusal asked in turn, the first
    /// that fails the one printed (CAT-CHAIN-022).
    template <std::size_t Frames, typename... Cs>
    static constexpr bool accepts() noexcept {
        using facts      = detail::call_facts<Frames, controls, Cs...>;
        constexpr bool a = facts::k_takes;
        constexpr bool b = a && facts::k_views;
        constexpr bool c = b && facts::k_stage;
        constexpr bool d = c && facts::k_unit;
        constexpr bool e = d && facts::k_once;
        constexpr bool f = e && facts::k_all;
        constexpr bool g = f && facts::k_values;
        constexpr bool h = g && facts::k_lengths;
        using ctl        = typename facts::template asked<false>;
        using key        = typename facts::template asked<true>;
        // Each refusal is asked of the controls and printed in a control's words, then, where
        // the controls pass it, asked of the key and printed in a key's.
        static_assert(ctl::k_takes, "catenae: this chain takes no control");
        static_assert(!ctl::k_takes || key::k_takes, "catenae: this chain takes no key");
        static_assert(!a || b,
                      "catenae: a control is given as control<Stage, Unit>(values), a key as key<Stage>(values)");
        static_assert(!b || ctl::k_stage, "catenae: a control names no one controlled stage of this chain");
        static_assert(!b || !ctl::k_stage || key::k_stage, "catenae: a key names no one keyed stage of this chain");
        static_assert(!c || d, "catenae: a control's unit is not one its stage takes");
        static_assert(!d || ctl::k_once, "catenae: a control is given twice");
        static_assert(!d || !ctl::k_once || key::k_once, "catenae: a key is given twice");
        static_assert(!e || ctl::k_all, "catenae: a stage of this chain takes a control the call does not give");
        static_assert(!e || !ctl::k_all || key::k_all,
                      "catenae: a stage of this chain takes a key the call does not give");
        static_assert(!f || ctl::k_values,
                      "catenae: a control's values are a contiguous container of its port's sample type");
        static_assert(!f || !ctl::k_values || key::k_values,
                      "catenae: a key's values are a contiguous container of its stage's sample type");
        static_assert(!g || ctl::k_lengths, "catenae: a control's length is the buffer's frames");
        static_assert(!g || !ctl::k_lengths || key::k_lengths,
                      "catenae: a key's length is the buffer's frames times its channels");
        return h;
    }

    /// A fixed extent: every size checked by the compiler, and a control's where its type has
    /// one; a control whose length its type does not have is checked as it enters.
    template <std::size_t N, std::size_t M, typename... Cs>
    std::size_t fixed(state& st, workspace& ws, in_view_t in, out_view_t out, const Cs&... cs) const noexcept {
        fixed_block<N, M>();
        constexpr std::size_t frames = N / input_port::values_per_frame;
        if constexpr (!k_has_controls && sizeof...(Cs) == 0) {
            // enter()'s work written out, not called: a call with no control is as deep as
            // before controls, which GCC's inlining on the M55 counts.
            check_audit(st.ready == k_ready, check::state_not_reset);
            check_bound(st);
            check_apart(st, in, out);
            if constexpr (frames > 0) {
                st.flushed = 0; // new input: a later flush starts its tail again
            }
            return run(st, ws, in, out);
        }
        else if constexpr (accepts<frames, Cs...>()) {
            (check_fixed_length<Cs>(cs, frames), ...);
            return enter_with(st, ws, in, out, frames, cs...);
        }
        else {
            return 0;
        }
    }

    /// A control's length, one value a frame, or a key's, its channels' values a frame, each
    /// refused by a code of its own.
    template <typename C>
    static void check_length(const C& c, std::size_t frames) noexcept {
        if constexpr (detail::is_key_view<C>::value) {
            using facts = detail::call_facts<dynamic_extent, controls, C>;
            check_always(c.values().size() == frames * facts::template k_width<C>, check::key_length);
        }
        else {
            check_always(c.values().size() == frames, check::control_length);
        }
    }

    /// A control or a key in a fixed-extent call: checked where its length is in no type.
    template <typename C>
    static void check_fixed_length(const C& c, std::size_t frames) noexcept {
        if constexpr (C::extent == dynamic_extent) {
            check_length<C>(c, frames);
        }
        else {
            static_cast<void>(c);
            static_cast<void>(frames);
        }
    }

    /// Whether a control's values and the output are apart, which a control assumes: a stage
    /// ahead of the one it drives may write `out` before the control is read.
    template <typename C>
    static bool apart_from_output(const C& c, out_view_t out) noexcept {
        const auto values = c.values();
        return out_views::apart(out, values.data(), values.size() * sizeof(values[0]));
    }

    template <typename... Cs>
    std::size_t enter_with(state& st, workspace& ws, in_view_t in, out_view_t out, std::size_t frames,
                           const Cs&... cs) const noexcept {
        check_audit(st.ready == k_ready, check::state_not_reset);
        check_bound(st);
        check_apart(st, in, out);
        (check_audit(apart_from_output(cs, out), check::buffers_overlap), ...);
        if (frames > 0) {
            st.flushed = 0; // new input: a later flush starts its tail again
        }
        return run_over(st, ws, in, out, detail::ordering<controls, Cs...>::get(cs...));
    }

    /// The work a chunk at a time with controls, each stage handed the same frames of each of
    /// its entries' controls; or with every control held.
    template <typename Controls>
    std::size_t run_over(state& st, workspace& ws, in_view_t in, out_view_t out, const Controls& cs) const noexcept {
        const std::size_t frames = in_views::frames(in);
        std::size_t       done   = 0;
        std::size_t       made   = 0;
        while (done < frames) {
            const std::size_t n = std::min(Chunk, frames - done);
            made += step_with<0>(st, ws, in_views::slice(in, done, n), out, made, cs, done);
            done += n;
        }
        return made;
    }

    std::size_t enter(state& st, workspace& ws, in_view_t in, out_view_t out, std::size_t frames) const noexcept {
        check_audit(st.ready == k_ready, check::state_not_reset);
        check_bound(st);
        check_apart(st, in, out);
        if (frames > 0) {
            st.flushed = 0; // new input: a later flush starts its tail again
        }
        return run(st, ws, in, out);
    }

    std::size_t drain(state& st, workspace& ws, out_view_t out, tail which) const noexcept {
        check_audit(st.ready == k_ready, check::state_not_reset);
        check_bound(st);
        check_apart(st, out);
        std::fill(ws.zeros.begin(), ws.zeros.end(), in_value{});
        const std::size_t total = which == tail::exact ? tail_frames() : practical_tail_frames();
        const std::size_t room  = out_views::frames(out);
        std::size_t       made  = 0;
        while (st.flushed < total) {
            // The most zeros whose output fits: outputs_for is exact and non-decreasing.
            std::size_t       lo  = 0;
            const std::size_t fed = st.flushed;
            std::size_t       hi  = std::min(Chunk, total - fed);
            while (lo < hi) {
                const std::size_t mid = lo + (hi - lo + 1) / 2;
                if (outputs_for(st, mid) <= room - made) {
                    lo = mid;
                }
                else {
                    hi = mid - 1;
                }
            }
            if (lo == 0) {
                break;
            }
            if constexpr (k_has_controls) {
                made += step_with<0>(st, ws, in_views::in_of(ws.zeros.data(), Chunk, lo), out, made,
                                     detail::held_controls{}, 0);
            }
            else {
                made += step<0>(st, ws, in_views::in_of(ws.zeros.data(), Chunk, lo), out, made);
            }
            st.flushed += narrow<std::uint32_t>(lo);
        }
        return made;
    }

    /// One chunk through stage I and those after it; `at` is where the chunk's output
    /// starts in the caller's output.
    template <std::size_t I>
    std::size_t step(state& st, workspace& ws, typename in_views_t<I>::in_view in, out_view_t out,
                     std::size_t at) const noexcept {
        const stage_t<I>&     configuration = stage<I>();
        state_of<stage_t<I>>& mine          = detail::pack_at<I>::get(st.stages);
        auto&                 work          = detail::pack_at<I>::get(ws.stages);
        const std::size_t     arriving      = in_views_t<I>::frames(in);
        if constexpr (I < plan::k_writer) {
            // Into a buffer of the workspace: its own, or the one its input is in.
            constexpr std::size_t cap    = plan::k_bounds[plan::k_buffers.owner[plan::k_buffers.slot[I]]];
            auto&                 buffer = detail::pack_at<plan::k_buffers.slot[I]>::get(ws.buffers);
            const std::size_t made = configuration.run(mine, work, in, out_views_t<I>::out_of(buffer.data(), cap, cap));
            check_audit(made <= stage_t<I>::max_outputs_for(arriving), check::outputs_exceeded);
            return step<I + 1>(st, ws, out_views_t<I>::in_of(buffer.data(), cap, made), out, at);
        }
        else {
            // The writer into the caller's output; an in-place stage after it over that output.
            const std::size_t room = I == plan::k_writer ? out_views::frames(out) - at : arriving;
            const std::size_t made = configuration.run(mine, work, in, out_views::slice(out, at, room));
            check_audit(made <= stage_t<I>::max_outputs_for(arriving), check::outputs_exceeded);
            if constexpr (I + 1 < k_count) {
                return step<I + 1>(st, ws, out_views::as_in(out_views::slice(out, at, made)), out, at);
            }
            else {
                return made;
            }
        }
    }

    /// Stage I's run, with the frames of its entries' controls this chunk's input is, or held.
    template <std::size_t I, typename In, typename Out, std::size_t... J>
    std::size_t call(state& st, workspace& ws, In in, Out out, const control_spans_t& cs, std::size_t done,
                     std::index_sequence<J...>) const noexcept {
        auto& mine = detail::pack_at<I>::get(st.stages);
        auto& work = detail::pack_at<I>::get(ws.stages);
        if constexpr (sizeof...(J) == 0) {
            static_cast<void>(cs);
            static_cast<void>(done);
            return stage<I>().run(mine, work, in, out);
        }
        else {
            const std::size_t n = in_views_t<I>::frames(in);               // the call's own frames (CAT-CONTROL-005)
            constexpr auto    w = detail::entry_widths<controls>::k_value; // a key's channels a frame
            return stage<I>().run(mine, work, in, out,
                                  detail::pack_at<k_control_at[I] + J>::get(cs).subspan(done * w[k_control_at[I] + J],
                                                                                        n * w[k_control_at[I] + J])...);
        }
    }

    template <std::size_t I, typename In, typename Out, std::size_t... J>
    std::size_t call(state& st, workspace& ws, In in, Out out, const detail::held_controls&, std::size_t,
                     std::index_sequence<J...>) const noexcept {
        auto& mine = detail::pack_at<I>::get(st.stages);
        auto& work = detail::pack_at<I>::get(ws.stages);
        if constexpr (sizeof...(J) == 0) {
            return stage<I>().run(mine, work, in, out);
        }
        else {
            return stage<I>().run_held(mine, work, in, out);
        }
    }

    /// One chunk through stage I and those after it, with controls: `step`'s plan, each stage
    /// run by `call`.
    template <std::size_t I, typename Controls>
    std::size_t step_with(state& st, workspace& ws, typename in_views_t<I>::in_view in, out_view_t out, std::size_t at,
                          const Controls& cs, std::size_t done) const noexcept {
        constexpr auto    entries  = std::make_index_sequence<k_control_at[I + 1] - k_control_at[I]>{};
        const std::size_t arriving = in_views_t<I>::frames(in);
        if constexpr (I < plan::k_writer) {
            constexpr std::size_t cap    = plan::k_bounds[plan::k_buffers.owner[plan::k_buffers.slot[I]]];
            auto&                 buffer = detail::pack_at<plan::k_buffers.slot[I]>::get(ws.buffers);
            const std::size_t     made =
                call<I>(st, ws, in, out_views_t<I>::out_of(buffer.data(), cap, cap), cs, done, entries);
            check_audit(made <= stage_t<I>::max_outputs_for(arriving), check::outputs_exceeded);
            return step_with<I + 1>(st, ws, out_views_t<I>::in_of(buffer.data(), cap, made), out, at, cs, done);
        }
        else {
            const std::size_t room = I == plan::k_writer ? out_views::frames(out) - at : arriving;
            const std::size_t made = call<I>(st, ws, in, out_views::slice(out, at, room), cs, done, entries);
            check_audit(made <= stage_t<I>::max_outputs_for(arriving), check::outputs_exceeded);
            if constexpr (I + 1 < k_count) {
                return step_with<I + 1>(st, ws, out_views::as_in(out_views::slice(out, at, made)), out, at, cs, done);
            }
            else {
                return made;
            }
        }
    }

    /// The latency of the members ahead of member `At`, carried to its input's rate.
    template <std::size_t At>
    stage_latency latency_ahead() const noexcept {
        stage_latency total{0.0f, 0.0f};
        if constexpr (At > 0) {
            ahead_from<0, At>(total);
        }
        return total;
    }

    template <std::size_t I, std::size_t At>
    void ahead_from(stage_latency& total) const noexcept {
        static constexpr std::array<ratio, k_count> factors = detail::carried_to<Stages...>(At);
        const stage_latency                         own     = stage<I>().latency();
        const float factor = static_cast<float>(factors[I].up) / static_cast<float>(factors[I].down);
        total.nominal += own.nominal * factor;
        total.deviation += own.deviation * factor;
        if constexpr (I + 1 < At) {
            ahead_from<I + 1, At>(total);
        }
    }

    /// The latency ahead of `T` inside member `At`, a holder that carries it.
    template <typename T, std::size_t At>
    stage_latency inner_latency_before() const noexcept {
        if constexpr (stage_traits<stage_t<At>>::publishes_members) {
            return stage<At>().template latency_before<T>();
        }
        else {
            return stage_latency{0.0f, 0.0f}; // the member is the stage itself
        }
    }

    template <std::size_t I, typename... Bs>
    void reset_from(state& st, const Bs&... bs) const noexcept {
        detail::reset_member(stage<I>(), detail::pack_at<I>::get(st.stages), bs...);
        if constexpr (I + 1 < k_count) {
            reset_from<I + 1>(st, bs...);
        }
    }

    /// At the audit level, that each backing's stage asks the size it was bound with: a design
    /// whose longest is not the state's is refused, on every call.
    void check_bound(const state& st) const noexcept {
        if constexpr (k_records) {
            check_audit(st.bound == backing_sizes(), check::backing_changed);
        }
        else {
            static_cast<void>(st);
        }
    }

    /// At the audit level, that no backing shares a byte with a call's output, nor with its input
    /// where it has one.
    template <typename... Views>
    static void check_apart(const state& st, const Views&... views) noexcept {
        if constexpr (k_records) {
            for (const detail::backing_place& p : st.places) {
                check_audit((views_apart(views, p) && ...), check::buffers_overlap);
            }
        }
        else {
            static_cast<void>(st);
            (static_cast<void>(views), ...);
        }
    }

    static bool views_apart(in_view_t in, const detail::backing_place& p) noexcept {
        return in_views::apart(in, p.at, p.bytes);
    }

    static bool views_apart(out_view_t out, const detail::backing_place& p) noexcept {
        return out_views::apart(out, p.at, p.bytes);
    }

    /// Where each backing of a reset is, in the order of `backings`.
    template <std::size_t... I, typename... Bs>
    std::array<detail::backing_place, backings::size> places_of(std::index_sequence<I...>,
                                                                const Bs&... bs) const noexcept {
        const auto sizes = backing_sizes();
        static_cast<void>(sizes);
        return {{detail::place_of<backings, I>(sizes[I], bs...)...}};
    }

    /// Whether no two places share a byte, and none shares one with the state.
    static bool places_apart(const std::array<detail::backing_place, backings::size>& places,
                             const state*                                             st) noexcept {
        for (std::size_t i = 0; i < places.size(); ++i) {
            if (!detail::bytes_apart(places[i].at, places[i].bytes, st, sizeof(state))) {
                return false;
            }
            for (std::size_t j = i + 1; j < places.size(); ++j) {
                if (!detail::bytes_apart(places[i].at, places[i].bytes, places[j].at, places[j].bytes)) {
                    return false;
                }
            }
        }
        return true;
    }

    template <std::size_t... I>
    std::array<std::size_t, backings::size> sizes_from(std::index_sequence<I...>) const noexcept {
        return detail::join_sizes(detail::backing_sizes_of(stage<I>())...);
    }

    template <std::size_t I>
    static constexpr std::size_t most_out(std::size_t n) noexcept {
        const std::size_t made = stage_t<I>::max_outputs_for(n);
        if constexpr (I + 1 < k_count) {
            return most_out<I + 1>(made);
        }
        else {
            return made;
        }
    }

    template <std::size_t I>
    static constexpr std::size_t from_rest(std::size_t n) noexcept {
        const std::size_t made = stage_traits<stage_t<I>>::outputs_from_rest(n);
        if constexpr (I + 1 < k_count) {
            return from_rest<I + 1>(made);
        }
        else {
            return made;
        }
    }

    template <std::size_t I>
    constexpr std::size_t out_from(const state& st, std::size_t n) const noexcept {
        const std::size_t made = stage<I>().outputs_for(detail::pack_at<I>::get(st.stages), n);
        if constexpr (I + 1 < k_count) {
            return out_from<I + 1>(st, made);
        }
        else {
            return made;
        }
    }

    template <std::size_t I>
    constexpr std::size_t need_from(const state& st, std::size_t k) const noexcept {
        const std::size_t n = stage<I>().frames_needed(detail::pack_at<I>::get(st.stages), k);
        if constexpr (I > 0) {
            return need_from<I - 1>(st, n);
        }
        else {
            return n;
        }
    }

    template <std::size_t I>
    void latency_from(stage_latency& total) const noexcept {
        const stage_latency own    = stage<I>().latency();
        constexpr ratio     after  = plan::k_after[I];
        const float         factor = static_cast<float>(after.up) / static_cast<float>(after.down);
        total.nominal += own.nominal * factor;
        total.deviation += own.deviation * factor;
        if constexpr (I + 1 < k_count) {
            latency_from<I + 1>(total);
        }
    }

    template <std::size_t I>
    std::size_t stage_tail(tail which) const noexcept {
        if (which == tail::exact) {
            return stage<I>().tail_frames();
        }
        return stage<I>().practical_tail_frames();
    }

    template <std::size_t I>
    std::size_t tail_back(std::size_t after, tail which) const noexcept {
        using tr               = stage_traits<stage_t<I>>;
        const std::size_t own  = stage_tail<I>(which);
        const std::size_t need = detail::most_frames_in(tr::rate_ratio, tr::max_shortfall, tr::max_lead, after);
        // Neither an intermediate sum nor the final input count may wrap. A wider
        // size_t can represent a count that the resumable flush cannot consume.
        check_always(need <= std::numeric_limits<std::size_t>::max() - own, check::argument_out_of_range);
        const std::size_t total = own + need;
        if constexpr (I > 0) {
            return tail_back<I - 1>(total, which);
        }
        else {
            if constexpr (sizeof(std::size_t) > sizeof(std::uint32_t)) {
                check_always(total <= 0xFFFFFFFFu, check::argument_out_of_range);
            }
            return total;
        }
    }

    /// The largest residue among the stages whose residue is their type's, 0 where none is.
    static constexpr float k_largest_typed_residue = detail::largest_typed_residue<Stages...>();

    /// The largest so far and the residues of stage I and after that are their objects'.
    template <std::size_t I>
    float residue_from(float largest) const noexcept {
        float held = largest;
        if constexpr (!detail::residue_is_typed<stage_t<I>>::value) {
            held = detail::larger_residue(stage<I>().flush_residue(), largest);
        }
        if constexpr (I + 1 < k_count) {
            return residue_from<I + 1>(held);
        }
        else {
            return held;
        }
    }

    detail::pack<Stages...> m_stages; // the configurations: all a chain object holds
};


/// A chain of stages, in chunks of default_chunk frames. `a | b | c` builds one.
template <typename... Stages>
class chain : public chain_body<default_chunk, Stages...> {
  public:
    using chain_body<default_chunk, Stages...>::chain_body;
};


/// `chain(s)` is a chain of one; `chain(a, b)` of two.
template <typename... Stages>
chain(Stages...) -> chain<Stages...>;


/// A chain that works in chunks of its own length; with_chunk makes one. As an
/// operand of `|` it is one stage, not flattened, and keeps its chunk.
template <std::size_t Chunk, typename... Stages>
class chunked_chain : public chain_body<Chunk, Stages...> {
  public:
    using chain_body<Chunk, Stages...>::chain_body;
};


template <typename... Stages>
struct is_stage<chain<Stages...>> : std::true_type {};

template <typename... Stages>
struct is_chain<chain<Stages...>> : std::true_type {};

template <std::size_t Chunk, typename... Stages>
struct is_stage<chunked_chain<Chunk, Stages...>> : std::true_type {};

template <std::size_t Chunk, typename... Stages>
struct is_chain<chunked_chain<Chunk, Stages...>> : std::true_type {};

/// A chain holds a view when any of its stages does.
template <typename... Stages>
struct holds_view<chain<Stages...>> : std::integral_constant<bool, (holds_view<Stages>::value || ...)> {};


template <std::size_t Chunk, typename... Stages>
struct holds_view<chunked_chain<Chunk, Stages...>> : std::integral_constant<bool, (holds_view<Stages>::value || ...)> {
};


/// Stage `I` of a chain, the one `c.stage<I>()` reaches, const from a const chain. A function
/// of the namespace takes no `template` before its name where the chain's type depends on a
/// template parameter: `stage<0>(m_chain)`, as `std::get<0>` reads a tuple (CAT-CHAIN-020).
template <std::size_t I, typename Chain>
constexpr auto& stage(Chain& c) noexcept {
    return c.template stage<I>();
}


/// The one stage that answers to `T`, the one `c.stage<T>()` reaches, const from a const
/// chain: `stage<fader>(m_chain)` (CAT-CHAIN-020).
template <typename T, typename Chain>
constexpr auto& stage(Chain& c) noexcept {
    return c.template stage<T>();
}


namespace detail {

    template <typename T, typename Design>
    using takes_design_op = decltype(std::declval<T&>().set_design(std::declval<const Design&>()));

    /// A stage's `set_design(design)`, and catenae's own refusal where it has none that takes it.
    template <typename T, typename Design>
    constexpr void give_design(T& stage, const Design& design) noexcept {
        constexpr bool k_takes = k_is_detected<takes_design_op, std::remove_const_t<T>, Design>;
        static_assert(k_takes,
                      "catenae: apply_design(): the stage found has no set_design() that takes this design: an "
                      "emit, overlay, steady or tap has one only where what it holds is made from its design "
                      "alone, and is otherwise reached through it, as by inner() (catenae/steady.h)");
        if constexpr (k_takes) {
            stage.set_design(design);
        }
    }

} // namespace detail


/// Gives stage `I` of a chain a design, between calls: `stage<I>(c).set_design(design)`, as
/// `apply_design<0>(m_chain, design)` (CAT-CHAIN-020).
template <std::size_t I, typename Chain, typename Design>
constexpr void apply_design(Chain& c, const Design& design) noexcept {
    detail::give_design(catenae::stage<I>(c), design);
}


/// Gives the one stage that answers to `T` a design, between calls:
/// `apply_design<fader>(m_chain, design)` (CAT-CHAIN-020).
template <typename T, typename Chain, typename Design>
constexpr void apply_design(Chain& c, const Design& design) noexcept {
    detail::give_design(catenae::stage<T>(c), design);
}


namespace detail {

    template <typename T>
    struct is_flat_chain : std::false_type {};

    template <typename... Stages>
    struct is_flat_chain<chain<Stages...>> : std::true_type {};

    /// An operand that `|` keeps whole: a stage that is not a plain chain.
    template <typename T>
    inline constexpr bool k_is_whole = is_stage<T>::value && !is_flat_chain<T>::value;

    template <typename... As, typename... Bs, std::size_t... I, std::size_t... J>
    constexpr chain<As..., Bs...> joined(const chain<As...>& a, const chain<Bs...>& b, std::index_sequence<I...>,
                                         std::index_sequence<J...>) noexcept {
        return chain<As..., Bs...>(catenae::stage<I>(a)..., catenae::stage<J>(b)...);
    }

} // namespace detail


/// Two chains, flattened: `(a | b) | (c | d)` is `chain<A, B, C, D>`.
template <typename... As, typename... Bs>
constexpr chain<As..., Bs...> operator|(const chain<As...>& a, const chain<Bs...>& b) noexcept {
    return detail::joined(a, b, std::index_sequence_for<As...>{}, std::index_sequence_for<Bs...>{});
}


/// A chain and a stage after it.
template <typename... As, typename B, std::enable_if_t<detail::k_is_whole<B>, int> = 0>
constexpr chain<As..., B> operator|(const chain<As...>& a, const B& b) noexcept {
    return a | chain<B>(b);
}


/// A stage and a chain after it.
template <typename A, typename... Bs, std::enable_if_t<detail::k_is_whole<A>, int> = 0>
constexpr chain<A, Bs...> operator|(const A& a, const chain<Bs...>& b) noexcept {
    return chain<A>(a) | b;
}


/// Two stages.
template <typename A, typename B, std::enable_if_t<detail::k_is_whole<A> && detail::k_is_whole<B>, int> = 0>
constexpr chain<A, B> operator|(const A& a, const B& b) noexcept {
    return chain<A, B>(a, b);
}


/// One side a stage and the other not: refused with catenae's own message.
template <typename A, typename B, std::enable_if_t<is_stage<A>::value != is_stage<B>::value, int> = 0>
constexpr void operator|(const A&, const B&) noexcept {
    static_assert(!(is_junction<A>::value || is_junction<B>::value) || detail::k_never<A, B>,
                  "catenae: a junction is never inside a chain: feeding and fed_by join a chain to one (D19)");
    static_assert(is_junction<A>::value || is_junction<B>::value || detail::k_never<A, B>,
                  "catenae: both sides of | are stages; a type opts in by specialising is_stage (D10)");
}


namespace detail {

    template <std::size_t Chunk, std::size_t Old, typename... Ss, std::size_t... I>
    constexpr chunked_chain<Chunk, Ss...> rechunk_from(const chain_body<Old, Ss...>& c,
                                                       std::index_sequence<I...>) noexcept {
        return chunked_chain<Chunk, Ss...>(catenae::stage<I>(c)...);
    }

} // namespace detail


/// A chain that works in chunks of Chunk frames of its input.
template <std::size_t Chunk, typename... Ss>
constexpr chunked_chain<Chunk, Ss...> with_chunk(const chain<Ss...>& c) noexcept {
    return detail::rechunk_from<Chunk>(c, std::index_sequence_for<Ss...>{});
}


/// The same chain in another chunk.
template <std::size_t Chunk, std::size_t Old, typename... Ss>
constexpr chunked_chain<Chunk, Ss...> with_chunk(const chunked_chain<Old, Ss...>& c) noexcept {
    return detail::rechunk_from<Chunk>(c, std::index_sequence_for<Ss...>{});
}


/// One stage, as a chain of one in chunks of Chunk frames.
template <std::size_t Chunk, typename S, std::enable_if_t<detail::k_is_whole<S>, int> = 0>
constexpr chunked_chain<Chunk, S> with_chunk(const S& s) noexcept {
    return chunked_chain<Chunk, S>(s);
}


CATENAE_END_NAMESPACE

#endif // CATENAE_CHAIN_H
