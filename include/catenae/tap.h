/// @file tap.h
/// @brief `tap<Ch, Analyzer>`: an analyzer in a chain, its input passed through unchanged.
///
/// A tap holds an analyzer, which reads a signal and writes none, and puts it in a chain: each
/// call's input is analyzed, then copied to `out` unless the two are one buffer, so the output is
/// the input bit for bit. Its state is its analyzer's, reached in a chain by
/// `stage_state<I>(state)`, and it rests as its analyzer does: by the analyzer's `reset`, or at
/// zero where the analyzer rests at zero. `tap{analyzer}` deduces `Ch` from the analyzer's port.
/// It assumes its results are read on the chain's thread between calls; they leave that thread
/// through a mailbox. With no name on it, a tap answers to its analyzer's type `A` as to its own:
/// `stage<A>()` reaches it. Where the analyzer has the whole of a design's surface the tap has it
/// too: made from that design alone it holds the analyzer so made, and its `set_design()` is the
/// analyzer's. It holds a view where its analyzer does, and a mailbox refuses it then.
///
/// | Contract   |                                                                                        |
/// |------------|----------------------------------------------------------------------------------------|
/// | Ports      | the analyzer's input port, in and out: interleaved audio or a spectrum, `Ch` channels  |
/// | Ratio      | 1:1, in place, input group 1                                                           |
/// | Configured | the analyzer, a trivially copyable constant; `analyzer()` reaches it                   |
/// | Found by   | its type, a name on it, or with no name its analyzer's type                            |
/// | Design     | the analyzer's `design_type`, `design()` and `set_design()`, whole or not at all       |
/// | State      | the analyzer's; `reset` is the analyzer's, or zero where the analyzer rests at zero    |
/// | Workspace  | none                                                                                   |
/// | Latency    | exactly 0                                                                              |
/// | Tail       | 0 frames                                                                               |
/// | Results    | `result(state)` and `results_ready(state)`, the analyzer's                             |
/// | Formats    | the analyzer's                                                                         |
///
/// Its requirements, @reqref{CAT-TAP-001} to @reqref{CAT-TAP-008}, are in `requirements/tap.sdoc`.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_TAP_H
#define CATENAE_TAP_H

#include "catenae/analyzer_traits.h"
#include "catenae/stage.h"

CATENAE_BEGIN_NAMESPACE


/// An analyzer over a `Ch`-channel port in a chain: the input passes through.
template <std::size_t Ch, typename Analyzer>
class tap : public detail::held_design<Analyzer, one_to_one_immediate> {
    using traits = analyzer_traits<Analyzer>;
    static_assert(traits::opted_in, "catenae: a tap holds an analyzer: one that specialises is_analyzer");
    using port_type = typename traits::input_port;
    static_assert(port_type::channels == Ch, "catenae: a tap's channel count is its analyzer's port's");
    static_assert(std::is_same<typename port_type::input_view, span<const typename port_type::value_type>>::value,
                  "catenae: a tap passes one span through: interleaved audio or a spectrum");
    using value_type = typename port_type::value_type;

  public:
    using input_port    = port_type;                    ///< the analyzer's
    using output_port   = port_type;                    ///< the same
    using analyzer_type = Analyzer;                     ///< what it holds
    using result_type   = typename traits::result_type; ///< the analyzer's
    using state         = typename traits::state;       ///< the analyzer's
    using workspace     = no_workspace;                 ///< nothing

    static constexpr bool is_in_place = true;

    /// A tap over `analyzer`.
    explicit constexpr tap(const Analyzer& analyzer) noexcept
    : m_analyzer(analyzer) {}

    /// A tap over a default analyzer, for one with nothing to configure.
    constexpr tap() noexcept
    : m_analyzer(Analyzer{}) {}

    /// A tap over the analyzer a design makes, where the analyzer has the whole of a design's
    /// surface: the analyzer as its own constructor makes it from that design alone. The design is
    /// given as its own type, with no conversion.
    template <typename D, std::enable_if_t<detail::is_design_of<D, Analyzer>::value, int> = 0>
    explicit constexpr tap(const D& design) noexcept(std::is_nothrow_constructible<Analyzer, const D&>::value)
    : m_analyzer(Analyzer(design)) {}

    /// The analyzer.
    constexpr const Analyzer& analyzer() const noexcept {
        return m_analyzer;
    }

    /// The analyzer, to change between calls.
    constexpr Analyzer& analyzer() noexcept {
        return m_analyzer;
    }

    /// The analyzer's design, where it has the whole of a design's surface.
    template <typename A = Analyzer,
              std::enable_if_t<std::is_same<A, Analyzer>::value && detail::has_design_surface<A>::value, int> = 0>
    constexpr decltype(auto) design() const noexcept {
        return m_analyzer.design();
    }

    /// A new design for the analyzer, where it has that surface: the analyzer's own `set_design()`,
    /// which keeps what its design does not hold. Between calls only.
    template <typename A = Analyzer,
              std::enable_if_t<std::is_same<A, Analyzer>::value && detail::has_design_surface<A>::value, int> = 0>
    constexpr void set_design(const typename A::design_type& design) noexcept {
        m_analyzer.set_design(design);
    }

    /// At rest as the analyzer is: its own reset, or zero, in place, where it rests at zero.
    void reset(state& st) const noexcept {
        if constexpr (traits::rests_at_zero) {
            std::memset(&st, 0, sizeof(state)); // the memset behind rests_at_zero (DEV-006)
        }
        else {
            m_analyzer.reset(st);
        }
    }

    /// The input analyzed, then passed through.
    std::size_t run(state& st, workspace&, span<const value_type> in, span<value_type> out) const noexcept {
        m_analyzer.analyze(st, in);
        if (in.data() != out.data() && !in.empty()) {
            std::memcpy(out.data(), in.data(), in.size() * sizeof(value_type));
        }
        return in.size() / port_type::values_per_frame;
    }

    /// The analyzer's latest result.
    decltype(auto) result(const state& st) const noexcept {
        return m_analyzer.result(st);
    }

    /// The analyzer's results since reset, a count that wraps.
    std::uint32_t results_ready(const state& st) const noexcept {
        return m_analyzer.results_ready(st);
    }

  private:
    Analyzer m_analyzer;
};


/// `tap{analyzer}`: the channel count is the analyzer's port's.
template <typename Analyzer>
tap(const Analyzer&) -> tap<analyzer_traits<Analyzer>::input_port::channels, Analyzer>;

template <std::size_t Ch, typename Analyzer>
struct is_stage<tap<Ch, Analyzer>> : std::true_type {};

/// A tap holds a view when its analyzer does.
template <std::size_t Ch, typename Analyzer>
struct holds_view<tap<Ch, Analyzer>> : holds_view<Analyzer> {};


namespace detail {

    /// A chain finds a tap by its analyzer's type too. A tap has no control, so no control is
    /// found by it: an analyzer that took one would need its `entry_key` here, as an emit has.
    template <std::size_t Ch, typename Analyzer>
    struct holds_a<Analyzer, tap<Ch, Analyzer>> : std::true_type {};

} // namespace detail


CATENAE_END_NAMESPACE

#endif // CATENAE_TAP_H
