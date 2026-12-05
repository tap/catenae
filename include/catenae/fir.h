/// @file fir.h
/// @brief `fir`: a direct-form FIR, linear phase by its type; `fir_any`, any FIR, its latency its design's.
///
/// `fir` runs each channel of a `port<S, Ch>` through a direct-form FIR of `Taps` taps from a
/// `fir_design` (`fir_design.h`: a Kaiser-windowed low-pass, high-pass, band-pass or band-stop,
/// or a checked table). It is linear phase by its type, so its latency is exact, (Taps - 1) / 2
/// frames, half a frame at an even count, and `parallel` aligns it by type; `fir_any` runs any
/// FIR, its latency its design's `{nominal, deviation}`. The design's taps are held by value while
/// they fit 512 bytes, 128 in float and 256 in q15 at linear phase, and are otherwise a view of
/// the caller's table, so the stage `holds_view`. The sum is the kernel's (`detail/fir_kernel.h`):
/// four partial sums in float and double, and in q15, q31 and Q4.27 `sample_traits`' exact or
/// Q45 sum and its one rounding, saturated. Q4.27's arithmetic is q31's: the kernel does not know
/// the binary point, so its floor is q31's less 24 dB of headroom. A design set between calls
/// applies from the next call to the history as it is. After Taps - 1 frames of silence the
/// history is silence, so the stage has no residue. It is pinned at contraction off; a header
/// template, it compiles under the caller's flags, where a fused multiply-add moves the last bits,
/// so a float FIR has a floor and a tolerance, not a bit pin across targets. It assumes that `in`
/// and `out` are one buffer or do not overlap.
///
/// | Contract    |                                                                                                  |
/// |-------------|--------------------------------------------------------------------------------------------------|
/// | Ports       | `port<S, Ch>` in and out                                                                         |
/// | Ratio       | 1:1, in place, input group 1                                                                     |
/// | Configured  | a `fir_design<S, Taps, Phase>`, by value to 512 bytes, else a view; `set_design()` between calls |
/// | State       | per channel a line of 2 Taps values, and one write index; rests at zero                          |
/// | Workspace   | none                                                                                             |
/// | Latency     | `fir`: exactly (Taps - 1) / 2 frames, a constant of the type; `fir_any`: its design's, not exact |
/// | Tail        | Taps - 1 frames, exact and practical; the residue 0                                              |
/// | Formats     | float, double, q15, q31, Q4.27                                                                   |
/// | Contraction | pinned with it off; under a caller's flags a fused multiply-add moves the last bits              |
/// | Limits      | a value that is not finite                                                                       |
///
/// Its requirements, @reqref{CAT-FIR-001} to @reqref{CAT-FIR-006}, are in `requirements/fir.sdoc`,
/// its limit @reqref{CAT-FIR-006}.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_FIR_H
#define CATENAE_FIR_H

#include "catenae/detail/fir_kernel.h"
#include "catenae/detail/made.h"
#include "catenae/fir_design.h"
#include "catenae/stage.h"

CATENAE_BEGIN_NAMESPACE


/// A direct-form FIR of `Taps` taps over a `port<S, Ch>`, from a design.
template <typename S, std::size_t Ch, std::size_t Taps, fir_phase Phase = fir_phase::linear>
class fir : public one_to_one {
    static_assert(Ch >= 1, "catenae: an FIR has at least one channel");

  public:
    using input_port  = port<S, Ch>;                ///< what it reads
    using output_port = port<S, Ch>;                ///< what it writes
    using design_type = fir_design<S, Taps, Phase>; ///< what it runs

  private:
    using value_type = storage_t<S>;

  public:
    static constexpr bool is_in_place       = true;
    static constexpr bool has_exact_latency = Phase == fir_phase::linear; ///< linear phase only

    /// (Taps - 1) / 2 frames for linear phase, reduced; 0 otherwise.
    static constexpr ratio exact_latency =
        has_exact_latency ? reduce(ratio{static_cast<std::uint32_t>(Taps - 1), 2}) : ratio{0, 1};
    static constexpr bool rests_at_zero = true; ///< an empty history

    /// Every channel's line, channel after channel, and the slot the next frame takes.
    struct state {
        std::array<value_type, Ch * 2 * Taps> lines; ///< 2 Taps values per channel
        std::uint32_t                         write; ///< from 0 to Taps - 1
    };

    using workspace = no_workspace; ///< nothing

    /// An FIR running `design`.
    explicit constexpr fir(const design_type& design) noexcept
    : m_design(design) {}

    /// The stage of the design `design_type::make(spec)` makes, held by value, or the
    /// designer's status. Outside the audio path.
    template <typename Spec>
    static expected<fir, status> make(const Spec& spec) noexcept {
        return detail::made<fir>(design_type::make(spec));
    }

    /// The stage of a longer design, its taps written into `table`, which the stage views,
    /// through `workspace`; or the designer's status. Outside the audio path.
    template <typename Spec>
    static expected<fir, status> make(const Spec& spec, span<typename design_type::coefficient_type, Taps> table,
                                      span<double, design_type::workspace_size> workspace) noexcept {
        return detail::made<fir>(design_type::make(spec, table, workspace));
    }

    /// The design it runs.
    constexpr const design_type& design() const noexcept {
        return m_design;
    }

    /// A new design, applied from the next run() to the history as it stands. Between
    /// calls only; it cannot fail.
    constexpr void set_design(const design_type& design) noexcept {
        m_design = design;
    }

    /// Every frame through the taps.
    std::size_t run(state& st, workspace&, span<const value_type> in, span<value_type> out) const noexcept {
        if constexpr (detail::k_audit_level) {
            detail::check_audit(out.size() >= in.size(), check::index_out_of_range);
            detail::check_audit(st.write < Taps, check::invariant);
        }
        const std::size_t frames = in.size() / Ch;
        detail::fir_block<value_type, Taps, Ch>(m_design.data(), st.lines.data(), st.write, in.data(), frames,
                                                out.data());
        return frames;
    }

    /// The design's `{nominal, deviation}`: (Taps - 1) / 2 and 0 for linear phase.
    stage_latency latency() const noexcept {
        return m_design.latency();
    }

    /// Taps - 1.
    std::size_t tail_frames() const noexcept {
        return Taps - 1;
    }

    /// Taps - 1.
    std::size_t practical_tail_frames() const noexcept {
        return Taps - 1;
    }

    /// None: the history is silence after the tail.
    float flush_residue() const noexcept {
        return 0.0f;
    }

  private:
    design_type m_design;
};


template <typename S, std::size_t Ch, std::size_t Taps>
using fir_any = fir<S, Ch, Taps, fir_phase::any>; ///< any FIR

template <typename S, std::size_t Ch, std::size_t Taps, fir_phase Phase>
struct is_stage<fir<S, Ch, Taps, Phase>> : std::true_type {};

/// An FIR whose taps are too many to hold by value views the caller's.
template <typename S, std::size_t Ch, std::size_t Taps, fir_phase Phase>
struct holds_view<fir<S, Ch, Taps, Phase>> : std::bool_constant<!fir_design<S, Taps, Phase>::holds_by_value> {};


CATENAE_END_NAMESPACE

#endif // CATENAE_FIR_H
