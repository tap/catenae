/// @file svf_rows.h
/// @brief `svf_rows`: a caller's own sections of the state-variable filter, from which an `svf_design`
/// works out its numbers.
///
/// `svf_design<S, K>::from_rows(rows)` holds a caller's rows in S's words and works out from them
/// the latency, the tails and the residue, as `from_spec()` does of a response it designs. Each row
/// is `g`, `k`, `m0`, `m1` and `m2`, as `svf_design::rows()` gives them: `g` the tangent of pi times
/// the corner in cycles per sample, `k` 1/Q, and the three mixes of the input, the band and the
/// low-pass node. They are in the type the designer works in, `double` for a `double` stage and
/// `float` for every other, so a `float` design from rows has not one operation in `double`.
/// `reference_frequency` is where the nominal latency is read and `band` the frequencies its
/// deviation is read over (`latency_band`); a caller who knows the latency states it,
/// `from_rows(rows, latency)`, and neither is read. `ramp_frames` is the design's. The entry is
/// called outside the audio path, returns the design or a status, and stops no program.
///
/// Refused as `invalid_argument`: a word, the reference or a stated latency that is not finite, and
/// a band that names none. As `out_of_range`: a reference outside 0 to 1/2; a stated deviation below
/// 0, by its bits; a `g` or a `k` outside the kernel's range, and words that are not damped as their
/// row asks; a ramp past 2^24 frames; in fixed point what `from_spec()` refuses, a mix past its word
/// and states or joints that could pass their limits, and mixes that all round to zeros, which is
/// silence; an exact tail of 2^31 frames or more, half of what a chain's flush can count; a latency
/// worked out that no float holds; and a residue of full scale or more. A subnormal, of a word or a
/// product, is 0 on a thread that flushes them. The kernel keeps its poles inside the circle for
/// every `g` and `k` it takes, so a corner needs no other guard. The mixes may be of any size a word
/// holds: the band and the delay are of their shape, and where one is past 256 its power of two is
/// taken out before they are read, and put back in the tail and the residue as a bound.
///
/// In fixed point a row whose `m2` is 1 less its `m0`, as a high shelf's is, keeps their sum at 1 in
/// its words, so its gain at DC stays 1. A nominal asked where the filter passes nothing is the
/// words' delay there. Trailing rows whose `k` is 2 and whose mixes are exactly 1, 0 and 0 pass
/// their input whatever their `g`, and are counted in no number of a `float` or a `double` design;
/// in fixed point their roundings are in the residue.
///
/// | Contract    |                                                                                              |
/// |-------------|----------------------------------------------------------------------------------------------|
/// | Rows        | g, k, m0, m1, m2 of each of 1, 2, 3 or 4 sections, in the type the designer works in         |
/// | Latency     | worked out: the nominal at `reference_frequency`, the deviation over `band`; or stated       |
/// | Default     | rows that pass their input, read at 0, everywhere, with no ramp                              |
/// | Statuses    | `invalid_argument` and `out_of_range`, as above; no design stops the program                 |
/// | Round trip  | the rows `from_spec()` made in that type give its design, bit for bit, unless refused; in    |
/// |             | fixed point a lower order's residue can be one of the sample's last bit more                 |
/// | Limits      | a `double` design whose tail is past the limit does not come back; and the deviation's own,  |
/// |             | @reqref{CAT-ROWS-SCAN-003} and @reqref{CAT-ROWS-SCAN-004}                                    |
///
/// Its requirements, @reqref{CAT-SVF-ROWS-001} to @reqref{CAT-SVF-ROWS-012}, are in
/// `requirements/svf_rows.sdoc`, its limits @reqref{CAT-SVF-ROWS-011} and @reqref{CAT-SVF-ROWS-012}.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_SVF_ROWS_H
#define CATENAE_SVF_ROWS_H

#include <array>
#include <cstddef>
#include <cstdint>

#include "catenae/detail/svf_kernel.h"
#include "catenae/latency_band.h"
#include "catenae/namespace.h"
#include "catenae/with.h"

CATENAE_BEGIN_NAMESPACE


/// A caller's own sections of the state-variable filter. `svf_rows<S, K>{}` passes its input
/// unchanged, its corners a quarter of the rate.
template <typename S, std::size_t Sections = 1>
struct svf_rows {
    static_assert(Sections >= 1 && Sections <= 4, "catenae: svf_rows holds 1, 2, 3 or 4 sections");

    using real       = detail::svf_real_t<S>;                     ///< what the designer works in
    using table_type = std::array<std::array<real, 5>, Sections>; ///< every section, in order

    /// Sections that pass their input unchanged.
    static constexpr table_type unity() noexcept {
        table_type rows{};
        for (std::array<real, 5>& row : rows) {
            row = {real{1}, real{2}, real{1}, real{0}, real{0}};
        }
        return rows;
    }

    table_type    rows                = unity();                  ///< g, k, m0, m1 and m2 of each section
    real          reference_frequency = real{0};                  ///< where the nominal latency is read, 0 to 1/2
    latency_band  band                = latency_band::everywhere; ///< the frequencies its deviation is read over
    std::uint32_t ramp_frames         = 0;                        ///< frames a stage takes to reach it, at most 2^24

    /// A copy with these `rows`.
    constexpr svf_rows with_rows(const table_type& value) const noexcept {
        return with(*this, &svf_rows::rows, value);
    }

    /// A copy with this `reference_frequency`.
    constexpr svf_rows with_reference_frequency(real value) const noexcept {
        return with(*this, &svf_rows::reference_frequency, value);
    }

    /// A copy with this `band`.
    constexpr svf_rows with_band(latency_band value) const noexcept {
        return with(*this, &svf_rows::band, value);
    }

    /// A copy with this `ramp_frames`.
    constexpr svf_rows with_ramp_frames(std::uint32_t value) const noexcept {
        return with(*this, &svf_rows::ramp_frames, value);
    }
};


CATENAE_END_NAMESPACE

#endif // CATENAE_SVF_ROWS_H
