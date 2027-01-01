/// @file biquad_rows.h
/// @brief `biquad_rows`: a caller's own sections, from which a `biquad_design` works out its numbers.
///
/// A design's table (`biquad_design::from_table()`) is rows and numbers that its author vouches
/// for. `biquad_rows` is rows alone: `biquad_design<S, K>::from_rows(rows)` holds them in S and
/// works out from the words it holds the latency, the tails and the residue, as `from_spec()` does
/// of a section it designs. Each row is b0, b1, b2, a1 and a2, normalised by a0, in `double`
/// whatever the format, in the order the sections run. `reference_frequency` is where the nominal
/// latency is read and `band` the frequencies its deviation is read over (`latency_band`); a caller
/// who knows the latency states it, `from_rows(rows, latency)`, and neither is read. It is called
/// outside the audio path, returns the design or a status, and stops no program.
///
/// A design is made or refused by what its stage would be. Refused as `invalid_argument`: a word,
/// the reference or a stated latency that is not finite, and a band that names none. As
/// `out_of_range`: a reference outside 0 to 1/2; a stated deviation below 0, by its bits; a pole on
/// or outside the unit circle; a row whose poles' corner is below the format's lowest frequency or
/// above 1/2 less it; in fixed point what `from_spec()` refuses, a cascade's gain of 4 or a
/// coefficient past Q2.30, and a cascade with a joint whose words peak at 4; a numerator held as
/// zeros and not given as zeros, which is silence; numerators that multiply to 1e50 or more; a
/// latency worked out that no float holds; an exact tail of 2^31 frames or more, a ramp's frames
/// with it, half of what a chain's flush can count, so a chain of one design made here and as much
/// again does not stop when it is asked for its tail; and a residue of full scale or more. A
/// subnormal word is read as 0 on a thread that flushes them. A row's corner is the root of
/// (1 + a1 + a2) / (1 - a1 + a2), a tangent, which for two real poles is the geometric mean of
/// theirs. That lets through rows whose words are another filter, as `from_spec()` does: a `float`
/// bell of +6 dB at 1e-4 and a Q of 2 holds words 1.593 dB from its rows, and a q31 cascade of
/// two, the first at such a corner and scaled to a numerator of a last bit or two, held words up to 29
/// dB from its own. What a design holds is there to be read: `response_at(design, f)` and
/// `group_delay_at(design, f)` (`catenae/response.h`) beside the rows' own.
///
/// In fixed point the scaling bounds the cascade's answer to a sine. A cascade of all-passes peaks
/// at 1 and can still pass q15's joint of 4 full scales on an input whose samples add up in it, as two at
/// 0.02 with a Q of 0.7 ask for 4.25: the stage wraps there, and with `biquad_overflow::saturates` clips.
///
/// A nominal asked where the filter passes nothing is the words' delay there, which rounding can
/// make anything: a q31 Butterworth low-pass at 0.05 reads -2.156e7 frames at Nyquist. Trailing rows
/// that are exactly {1, 0, 0, 0, 0} pass their input in every format and are counted in no number, so
/// sections that are not needed are left as they stand in `biquad_rows<K>{}`. The rows are in `double`
/// alone: on a core without a double unit the entry links software double in every format, as
/// `biquad_design::from_spec()` does, and a design of four bells takes about 14 million instructions on a
/// Cortex-M4F (`callmax_design_biquad_rows_4`).
///
/// | Contract    |                                                                                              |
/// |-------------|----------------------------------------------------------------------------------------------|
/// | Rows        | b0, b1, b2, a1, a2 of each section, normalised by a0, in double                              |
/// | Latency     | worked out: the nominal at `reference_frequency`, the deviation over `band`; or stated       |
/// | Default     | rows that pass their input, read at 0, everywhere                                            |
/// | Statuses    | `invalid_argument` and `out_of_range`, as above; no design stops the program                 |
/// | Round trip  | the rows `from_spec()` made in double give its design, bit for bit, unless they are refused  |
/// | Limits      | words off their rows at a low corner; a nominal where nothing passes; what the round trip    |
/// |             | leaves out; one fixed-point row's words past 4; an input that adds up; the deviation's own,  |
/// |             | @reqref{CAT-ROWS-SCAN-003} and @reqref{CAT-ROWS-SCAN-004}                                    |
///
/// Its requirements, @reqref{CAT-BIQUAD-ROWS-001} to @reqref{CAT-BIQUAD-ROWS-014}, are in
/// `requirements/biquad_rows.sdoc`, its limits from @reqref{CAT-BIQUAD-ROWS-010}.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_BIQUAD_ROWS_H
#define CATENAE_BIQUAD_ROWS_H

#include <array>
#include <cstddef>

#include "catenae/detail/biquad_kernel.h"
#include "catenae/expected.h"
#include "catenae/latency_band.h"
#include "catenae/namespace.h"
#include "catenae/span.h"
#include "catenae/stage_traits.h"
#include "catenae/with.h"

CATENAE_BEGIN_NAMESPACE


/// A caller's own sections, 1 to 8 of them. `biquad_rows<K>{}` passes its input unchanged.
template <std::size_t Sections>
struct biquad_rows {
    static_assert(Sections >= 1 && Sections <= 8, "catenae: biquad_rows holds 1 to 8 sections");

    using table_type = std::array<std::array<double, 5>, Sections>; ///< every section, in order

    /// Sections that pass their input unchanged.
    static constexpr table_type unity() noexcept {
        table_type rows{};
        for (std::array<double, 5>& row : rows) {
            row = {1.0, 0.0, 0.0, 0.0, 0.0};
        }
        return rows;
    }

    table_type   rows                = unity(); ///< b0, b1, b2, a1 and a2 of each section
    double       reference_frequency = 0.0;     ///< where the nominal latency is read, 0 to 1/2 of a cycle per sample
    latency_band band                = latency_band::everywhere; ///< the frequencies its deviation is read over

    /// A copy with these `rows`.
    constexpr biquad_rows with_rows(const table_type& value) const noexcept {
        return with(*this, &biquad_rows::rows, value);
    }

    /// A copy with this `reference_frequency`.
    constexpr biquad_rows with_reference_frequency(double value) const noexcept {
        return with(*this, &biquad_rows::reference_frequency, value);
    }

    /// A copy with this `band`.
    constexpr biquad_rows with_band(latency_band value) const noexcept {
        return with(*this, &biquad_rows::band, value);
    }
};


namespace detail {

    /// What a rows entry is asked beside its rows.
    struct biquad_rows_asked {
        double        reference; ///< where the nominal latency is read
        latency_band  band;      ///< what its deviation is read over
        bool          stated;    ///< the latency is the caller's, and the two above are not read
        stage_latency latency;   ///< the caller's, where `stated`
        double        lowest;    ///< the format's lowest frequency
    };

    /// The card's refusals that are of the rows as given; or how many of them, from the first, are
    /// the filter: the rest, at the end, are exactly {1, 0, 0, 0, 0}.
    expected<std::size_t, status> biquad_rows_checked(span<const biquad_row<double>> rows,
                                                      const biquad_rows_asked&       asked) noexcept;

    /// The latency of the rows a design holds, each given as the double it is exactly: the stated
    /// one, or what the rows' scan reads of them (src/rows_scan.h). At most eight rows.
    stage_latency biquad_rows_latency(span<const biquad_row<double>> held, const biquad_rows_asked& asked) noexcept;

    /// The frames the slowest pole of the rows takes to fall by `nepers`, from 1 less its radius
    /// with no subtraction of nearly equal numbers; 0 where no row has a pole, and `size_t`'s
    /// largest where the count does not fit.
    std::size_t slowest_pole_frames(span<const biquad_row<double>> held, double nepers) noexcept;

    /// The L-infinity scaling of `linf_scale()` over a caller's sections, whose partial cascades can
    /// peak where no designer's do: each peak is sought over the rows' scan's points too, and the
    /// larger of the two is taken where it is over the other by more than a 1,024th. Returns the
    /// whole cascade's peak.
    double rows_linf_scale(span<biquad_row<double>> sections) noexcept;

    /// Whether no numerator that passes something is held as zeros, which pass nothing.
    bool rows_numerators_ok(span<const biquad_row<double>> given, span<const biquad_row<double>> held) noexcept;

    /// Whether no joint of a fixed-point cascade peaks at the gain `from_spec()` refuses or more by the
    /// rows it holds, sought as the scaling's peaks are: the rounding of a narrow resonance moves them.
    bool rows_joints_ok(span<const biquad_row<double>> held) noexcept;

    /// Whether the numerators of the rows a design holds multiply to under 1e50, each counted as 1
    /// or more, so that nothing the searches for its tails form is past what a double holds.
    bool rows_products_ok(span<const biquad_row<double>> held) noexcept;

    /// Whether the numerators after the first, those in a row whose product is largest, multiply to
    /// over 1,024, as no designer's sections do: a tail is then sought over `rows_coupling()`.
    bool rows_loud(span<const biquad_row<double>> held) noexcept;

    /// b1 - a1 b0 and b2 - a2 b0, each rounded once.
    std::array<double, 2> rows_coupling(const biquad_row<double>& c) noexcept;

} // namespace detail


CATENAE_END_NAMESPACE

#endif // CATENAE_BIQUAD_ROWS_H
