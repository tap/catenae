/// @file biquad_design.h
/// @brief Recursive designs: a cookbook biquad, a Butterworth of any order to 16, and a checked table.
///
/// A design is what a `biquad` runs: each section's b0, b1, b2, a1 and a2 in the kernel's type, and
/// the numbers its stage reports, its latency, tails and residue. `biquad_design<S>::from_spec()`
/// makes a section from the Audio EQ Cookbook (Bristow-Johnson, "Cookbook formulae for audio EQ
/// biquad filter coefficients"; the shelves in its Q form): a low-pass, a high-pass, a band-pass of
/// skirt gain Q or of 0 dB peak, a notch, an all-pass, a peaking section, and a low or a high
/// shelf, at f0 and Q, the last three with a gain in dB.
/// `butterworth_design<S, Order>::from_spec()` makes a Butterworth low-pass or high-pass of order 1
/// to 16, -3 dB at its cutoff, by the bilinear transform with pre-warping, as a cascade of sections
/// in increasing pole radius (Oppenheim and Schafer, "Discrete-Time Signal Processing", 3rd ed.,
/// 7.2; DspTap, NOTICE.md): a pair of poles to a section, an odd order's one alone first, its b2
/// and a2 zeros. A spec's `order` asks a type for a lower one, the sections it does not need
/// passing their input by the row {1, 0, 0, 0, 0}, in no tail and no scaling, so one type runs
/// every order up to its own. `svf_spec` (`svf_design.h`) asks the other family for the same two
/// cuts in the same words, `lowpass` and `highpass`, and differs so: its order goes to twice its
/// sections, 8 at most, and one section with no order has the spec's `q`; it has a `resonance`, a
/// ramp and eight more responses; its numbers are in the designer's type; and its member is
/// `frequency` where this one's is `cutoff`. What each costs and where each is accurate is on its own card.
/// `from_table()` takes rows and numbers, checking exactly in S each row's poles inside the unit
/// circle and its coefficients finite. Frequencies are in cycles per sample, from
/// `min_frequency<S>` to 1/2 less it: 1e-5 in double, 1e-4 in float (whose gain holds from 1e-3),
/// q31 and Q4.27, and 1e-3 in q15, the reasons beside it. The latency is that of the rows the
/// design holds, as they are rounded, read in double: `{nominal, deviation}` in frames, the group
/// delay at DC (Nyquist for a high-pass, f0 for the band-passes), and its largest departure over
/// the band, the points within 3.08 dB of the largest gain (every point for peaking, shelving and
/// all-pass), points placed by each section's own corners. So a design states what its stage does,
/// and not what was asked for where rounding parts the two. Fixed point, the tails, the residue and
/// what `from_spec()` costs are the class's card's.
///
/// | Contract    |                                                                                                 |
/// |-------------|-------------------------------------------------------------------------------------------------|
/// | Design      | `biquad_design<S, Sections>`: rows b0, b1, b2, a1, a2 and its numbers, made only as below       |
/// | Cookbook    | `biquad_design<S>::from_spec(biquad_spec)`: nine responses at f0 and Q, three with a gain in dB |
/// | Butterworth | `butterworth_design<S, Order>::from_spec(butterworth_spec)`, Order 1 to 16: a low-pass or a     |
/// |             | high-pass, -3 dB at `cutoff`, of the type's order or of a lower one, the spec's `order`         |
/// | Frequencies | `min_frequency<S>` to 1/2 less it: 1e-5 in double, 1e-4 in float, q31 and Q4.27, 1e-3 in q15    |
/// | Rejects     | `status::invalid_argument`: a bad argument; `status::out_of_range`: a bad frequency, order or   |
/// |             | design                                                                                          |
/// | Latency     | its rows' `{nominal, deviation}`: the group delay at the reference, and its departure           |
/// | Read at     | `response_at()` and `group_delay_at()`, at any frequency (`catenae/response.h`)                 |
/// | Table       | `from_table(rows, numbers)`, checked exactly in S; in fixed point a gain shift of 0 to 3 too    |
/// | Deviation   | a table's: finite and not below 0 by its bits, whatever the thread flushes; -0 is stated as 0   |
/// | Formats     | float, double, q15, q31 and Q4.27                                                               |
/// | Limits      | a float design below 1e-3 of the rate; a tail short of the last frame its bound fails           |
///
/// Its requirements, @reqref{CAT-BIQUAD-DESIGN-001} to @reqref{CAT-BIQUAD-DESIGN-018}, are in
/// `requirements/biquad_design.sdoc`, its limits @reqref{CAT-BIQUAD-DESIGN-011} and
/// @reqref{CAT-BIQUAD-DESIGN-012}.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_BIQUAD_DESIGN_H
#define CATENAE_BIQUAD_DESIGN_H

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <type_traits>

#include "catenae/biquad_rows.h"
#include "catenae/check.h"
#include "catenae/compiler.h"
#include "catenae/detail/biquad_kernel.h"
#include "catenae/detail/iir_fixed.h"
#include "catenae/detail/recursive_tail.h"
#include "catenae/detail/stated_bound.h"
#include "catenae/expected.h"
#include "catenae/namespace.h"
#include "catenae/sample_format.h"
#include "catenae/shift.h"
#include "catenae/span.h"
#include "catenae/stage_traits.h"
#include "catenae/with.h"

CATENAE_BEGIN_NAMESPACE


/// The cookbook's responses.
enum class biquad_response : std::uint8_t {
    lowpass,        ///< low-pass, -3 dB-ish at f0 by Q (Q = 0.7071 is Butterworth)
    highpass,       ///< high-pass
    bandpass_skirt, ///< band-pass, constant skirt gain: its peak gain is Q
    bandpass_peak,  ///< band-pass, constant 0 dB peak gain
    notch,          ///< notch: zero gain at f0
    allpass,        ///< all-pass: unity gain, its phase turning through f0
    peaking,        ///< peaking EQ: the gain at f0, unity far from it
    low_shelf,      ///< low shelf: the gain below f0, unity above
    high_shelf,     ///< high shelf: the gain above f0, unity below
};


/// A Butterworth's response: which of the two cuts.
enum class butterworth_response : std::uint8_t {
    lowpass, ///< passes what is below the cutoff
    highpass ///< passes what is above it
};


/// What the cookbook designs one section from. `biquad_spec{}` is a Butterworth low-pass at 1 kHz
/// at a rate of 48 kHz.
struct biquad_spec {
    biquad_response response  = biquad_response::lowpass; ///< which formula
    double          frequency = 1.0 / 48.0;               ///< f0, in cycles per sample
    double          q         = 0.7071067811865476;       ///< Q, above 0 (the shelves take the cookbook's Q form too)
    double          gain_db   = 0.0;                      ///< peaking and shelving: the gain in dB; unread otherwise

    /// A copy with this `response`.
    constexpr biquad_spec with_response(biquad_response value) const noexcept {
        return with(*this, &biquad_spec::response, value);
    }

    /// A copy with this `frequency`.
    constexpr biquad_spec with_frequency(double value) const noexcept {
        return with(*this, &biquad_spec::frequency, value);
    }

    /// A copy with this `q`.
    constexpr biquad_spec with_q(double value) const noexcept {
        return with(*this, &biquad_spec::q, value);
    }

    /// A copy with this `gain_db`.
    constexpr biquad_spec with_gain_db(double value) const noexcept {
        return with(*this, &biquad_spec::gain_db, value);
    }
};


/// The numbers a recursive design stores beside its coefficients, and a stage reports.
struct biquad_numbers {
    float       nominal_latency;       ///< frames
    float       latency_deviation;     ///< frames
    std::size_t tail_frames;           ///< the exact tail
    std::size_t practical_tail_frames; ///< 120 dB of decay
    float       flush_residue;         ///< the bound after the exact tail
};


/// The lowest frequency a design in S is made at, and the highest's distance from 1/2,
/// in cycles per sample. In float 1e-4: its rounding of a1 and a2 loses a Butterworth pole
/// to the unit circle below 4.7e-5 (DspTap's measurement), and 1e-4 keeps 4.4 times that
/// margin. In double 1e-5. In q31 and Q4.27 1e-4, where Q2.30's numerator keeps the rounded
/// design within 0.062 dB of the double one at every order, and a little above it within 0.35
/// (at 1e-5 a Butterworth's b0 is about one LSB). In q15 1e-3, where the noise of its Q2.29
/// joints, which poles near z = 1 amplify, leaves every order at least 12 bits (-71.6 dBFS at
/// order 16).
///
/// Float's 1e-4 is stability alone. Single precision in a direct form: below about 1e-3 of the
/// rate a float design's gain at and below its frequency departs from the double design's, by an
/// amount that depends on the signal's level. The settled gain of a Butterworth low-pass (orders
/// 2 and 8) and of a +6 dB low shelf from a step of 0, -40 and -80 dBFS, the worst of 12
/// frequencies a band: 0.002 dB from 5e-3, 0.026 from 2e-3, 0.077 from 1e-3, 0.19 from 5e-4, 0.90
/// from 2e-4 and 4.28 dB from 1e-4 to 2e-4 (a 20 Hz low-pass at 192 kHz: -4.3 dB at -80 dBFS), as
/// `biquad_design.AFloatDesignsLowFrequencyGainIsAsStated` prints them. A resonance there can be
/// another filter: a peaking section of +12 dB and Q 10 at 20 Hz of 192 kHz holds rows that give
/// 4.22 dB, and its stage gives 9.56 dB to an impulse of 1 and 5.42 dB to one of 1e-3. Below 1e-3
/// double, q31 and Q4.27 hold.
template <typename S>
inline constexpr double min_frequency =
    std::is_same<S, double>::value ? 1e-5 : (std::is_same<S, q15>::value ? 1e-3 : 1e-4);


namespace detail {

    /// A section's coefficient: the sample's own type when it floats, Q2.30 in an int32
    /// for a fixed-point format (the recursive kernel's coefficients).
    template <typename S>
    using biquad_coefficient_t = std::conditional_t<format_traits<S>::is_fixed_point, std::int32_t, storage_t<S>>;

    /// Whether c < 1 + a, exactly: the sum split into its rounded value and its error
    /// (Knuth's two-sum), so a pole a rounding away from the unit circle is judged by
    /// the coefficients as they are.
    template <typename C>
    constexpr bool below_one_plus(C c, C a) noexcept {
        const C s   = C{1} + a;
        const C bb  = s - C{1};
        const C err = (C{1} - (s - bb)) + (a - bb);
        return c < s || (!(c > s) && err > C{0});
    }

    /// Whether every coefficient is finite (false for a NaN).
    template <typename C>
    constexpr bool finite_row(const biquad_row<C>& r) noexcept {
        bool ok = true;
        for (const C c : r) {
            ok = ok && c <= std::numeric_limits<C>::max() && c >= -std::numeric_limits<C>::max();
        }
        return ok;
    }

    /// Whether the row's poles, of 1 + a1 z^-1 + a2 z^-2, are inside the unit circle:
    /// |a2| < 1 and |a1| < 1 + a2 (the stability triangle), judged exactly in the row's
    /// own type; in Q2.30, against 2^30.
    template <typename C>
    constexpr bool stable_row(const biquad_row<C>& r) noexcept {
        if constexpr (std::is_floating_point<C>::value) {
            return finite_row(r) && r[4] < C{1} && r[4] > C{-1} && below_one_plus(r[3], r[4])
                   && below_one_plus(-r[3], r[4]);
        }
        else {
            constexpr std::int64_t one = shift_left(std::int64_t{1}, 30);
            const std::int64_t     a1  = r[3];
            const std::int64_t     a2  = r[4];
            return a2 < one && a2 > -one && a1 < one + a2 && -a1 < one + a2;
        }
    }

    /// Whether every row of a table is.
    template <typename C, std::size_t K>
    constexpr bool stable_table(const std::array<biquad_row<C>, K>& t) noexcept {
        bool ok = true;
        for (const biquad_row<C>& r : t) {
            ok = ok && stable_row(r);
        }
        return ok;
    }

    /// Whether a stored number is finite.
    constexpr bool finite_number(float x) noexcept {
        return x <= std::numeric_limits<float>::max() && x >= -std::numeric_limits<float>::max();
    }

    // The compiled designers (src/biquad_design.cpp): design-time arithmetic in double.

    /// The cookbook's section for `spec`, normalised by a0, in double; the statuses of
    /// the card. Checks the arguments, not the format: `from_spec()` does that.
    expected<biquad_row<double>, status> cookbook_section(const biquad_spec& spec, double low) noexcept;

    /// The sections of an order-N Butterworth cut at `cutoff` into `out`, in increasing pole radius:
    /// an odd order's section of one pole, `{b0, b1, 0, a1, 0}`, then its N / 2 pairs, and in the rows
    /// past them `{1, 0, 0, 0, 0}`, which passes its input. Precondition: N from 1 to 16, (N + 1) / 2
    /// rows or more, and a cutoff within the double bounds.
    void butterworth_sections(std::size_t order, double cutoff, butterworth_response response,
                              span<biquad_row<double>> out) noexcept;

    /// The sections a Butterworth of order `Order` runs, a pair of poles to each and an odd order's
    /// one alone. Of an order there is none of it is one, so that the message is this one alone.
    template <std::size_t Order>
    struct butterworth_sections_of {
        static constexpr bool k_order = Order >= 1 && Order <= 16;
        static_assert(k_order, "catenae: a Butterworth is of order 1 to 16");
        static constexpr std::size_t k_value = k_order ? (Order + 1) / 2 : std::size_t{1};
    };

    /// Where a design's nominal latency is read, and whether its deviation is read at every
    /// frequency or over the band alone.
    struct latency_reference {
        double frequency;  ///< cycles per sample
        bool   everywhere; ///< a response with no stopband
    };

    /// A cookbook section's reference: DC, Nyquist for the high-pass and f0 for the band-passes;
    /// everywhere for peaking, shelving and all-pass.
    latency_reference cookbook_reference(const biquad_spec& spec) noexcept;

    /// The latency of the rows a design holds, each given as the double it is exactly: the
    /// delay of those rows at the reference, and its largest departure over the band, read by the
    /// designers' one scan (src/latency_scan.h). At most eight rows are read.
    stage_latency held_latency(span<const biquad_row<double>> held, latency_reference at) noexcept;

    /// A bound, in smallest normal values, of what a floating cascade of the rows a design holds
    /// can keep moving under flush-to-zero once its input has been zero long enough: each
    /// section's nine operations a frame can each lose less than one smallest normal value where
    /// its result is flushed, what the section's poles make of that is bounded by the sum of the
    /// magnitudes of its recursion's impulse response, and the sections after it by theirs. The
    /// rounding of the results that are not flushed is left out, so it is no proof: it is measured
    /// against the stage (tools/residue/biquad_residue.cpp). Held to the largest float, where it
    /// would pass it and where a pole is too close to the circle for the sums to be formed.
    double held_residue_bound(span<const biquad_row<double>> held) noexcept;

    /// The residue a floating design of those rows states: the larger of 256 and that bound,
    /// times `least`, the format's smallest normal value, as a float; float's smallest positive
    /// value where that rounds to zero.
    float held_residue(span<const biquad_row<double>> held, double least) noexcept;

    /// The peak magnitude of each partial cascade, sections 0 to i, over [0, 1/2]: the
    /// largest of 1,025 uniform points and of 65 about each complex pole pair's angle, over
    /// 8 of its bandwidths 1 - r either side, each scan's largest refined by golden section.
    void cascade_partial_peaks(span<const biquad_row<double>> sections, span<double> peaks) noexcept;

    /// The L-infinity distribution (Jackson 1970): section i's numerator scaled so that the
    /// cascade to its output peaks at 1, for every section but the last, which carries the
    /// rest so the cascade is unchanged. Returns the whole cascade's peak.
    double linf_scale(span<biquad_row<double>> sections) noexcept;

    /// That scaling by the partial cascades' peaks as given, one a section. A partial cascade whose
    /// peak is 0 passes nothing, and its last section and the one after it are left as they are.
    void scale_to_peaks(span<biquad_row<double>> sections, span<const double> peaks) noexcept;

    /// The rule's form: some sections scaled where they stand, and their cascade's peak.
    using linf_rule = double (*)(span<biquad_row<double>>) noexcept;

    /// Each coefficient times 2^30, rounded half away from zero, into `rows`, the last
    /// section's numerator times 2^-k for the least gain shift k, 0 to 3, that puts it in
    /// Q2.30's [-2, 2): k, or -1 where no k does or another coefficient is outside it. A
    /// numerator with a zero at z = 1 or z = -1 keeps it exactly: b1 as rounded, and b2
    /// what b0 leaves of it, within an LSB of its own rounding.
    int to_q2_30(span<const biquad_row<double>> exact, span<biquad_row<std::int32_t>> rows) noexcept;

    /// A design's gain shift: none in floating point, k in fixed point.
    template <bool Fixed>
    class biquad_gain_shift {
      public:
        constexpr explicit biquad_gain_shift(int) noexcept {}

        /// 0: a floating cascade's output is its last section's.
        static constexpr int gain_shift() noexcept {
            return 0;
        }
    };

    template <>
    class biquad_gain_shift<true> {
      public:
        constexpr explicit biquad_gain_shift(int k) noexcept
        : m_shift(static_cast<std::uint8_t>(k)) {}

        /// k: the output is the last joint times 2^k.
        constexpr int gain_shift() const noexcept {
            return m_shift;
        }

      private:
        std::uint8_t m_shift;
    };

    /// The peak gain at which a fixed-point design is refused: the joints' two guard bits,
    /// so a full-scale sine in the steady state never takes the last joint past them; its
    /// onset can, at a low Q near the limit (CAT-BIQUAD-017).
    inline constexpr double k_fixed_gain_limit = 4.0;

    /// The nepers a design's exact tail falls by: from S's largest value to its smallest normal
    /// one, or from 4 full scales to a joint's last bit.
    template <typename S>
    constexpr double design_tail_nepers() noexcept {
        constexpr double k_ln_two = 0.6931471805599453;
        if constexpr (format_traits<S>::is_fixed_point) {
            return k_ln_two * static_cast<double>(2 + iir_ladder<storage_t<S>>::k_joint_frac_bits);
        }
        else {
            return k_ln_two
                   * static_cast<double>(std::numeric_limits<S>::max_exponent - std::numeric_limits<S>::min_exponent
                                         + 1);
        }
    }

    /// A count of frames, or the slowest pole's own decay where that is longer.
    template <typename S>
    std::size_t with_pole_decay(std::size_t frames, span<const biquad_row<double>> rounded) noexcept {
        const std::size_t pole = detail::slowest_pole_frames(rounded, design_tail_nepers<S>());
        return pole > frames ? pole : frames;
    }

    /// A design's two tails.
    struct design_tails {
        std::size_t exact;
        std::size_t practical;
    };

    /// A cascade's two tails from the searches over every row it holds, `idle` of them at its end
    /// passing their input. Such a row is in no tail: its two states are 0 two frames after anything,
    /// so it adds nothing to a search but the frame a section that is taken back here.
    constexpr design_tails active_tails(std::size_t exact, std::size_t practical, std::size_t idle) noexcept {
        return {exact - idle, practical - idle};
    }

    /// A design's tails, `run` those of its rows that are the filter. The exact is S's for a floating
    /// format; for a fixed-point one, from the joints' largest, 4, to one LSB of a joint, 2^-29 or
    /// 2^-60, plus a frame a section. In double the search can end before the slowest pole's own
    /// decay, by up to an eighth where a pole is under 1e-6 from the circle, and the larger of the two
    /// is taken.
    template <typename S, std::size_t K>
    design_tails design_tail_counts(const std::array<biquad_row<double>, K>& rounded,
                                    span<const biquad_row<double>>           run) noexcept {
        const std::size_t idle = K - run.size();
        if constexpr (format_traits<S>::is_fixed_point) {
            return detail::active_tails(
                fixed_exact_tail_frames<K>(rounded, iir_ladder<storage_t<S>>::k_joint_frac_bits),
                practical_tail_frames<K>(rounded), idle);
        }
        else {
            design_tails tails =
                detail::active_tails(exact_tail_frames<S, K>(rounded), practical_tail_frames<K>(rounded), idle);
            if constexpr (std::is_same<S, double>::value) {
                tails.exact = with_pole_decay<S>(tails.exact, run);
            }
            return tails;
        }
    }

    /// The tails of rows that are loud, which no fixed-point row is. Out of line: its matrix is in no
    /// other path's frame.
    template <typename S, std::size_t K>
    CATENAE_NOINLINE design_tails loud_rows_tails(const std::array<biquad_row<double>, K>& rounded,
                                                  std::size_t                              idle) noexcept {
        std::array<std::array<double, 2>, K> couplings{};
        for (std::size_t s = 0; s < K; ++s) {
            couplings[s] = detail::rows_coupling(rounded[s]);
        }
        const auto a = [&rounded, &couplings]() noexcept { return detail::coupled_transition<K>(rounded, couplings); };
        return detail::active_tails(
            detail::transition_decay_frames<K>(a, std::log(static_cast<double>(std::numeric_limits<S>::max())),
                                               std::log(static_cast<double>(std::numeric_limits<S>::min()))),
            detail::transition_decay_frames<K>(a, 0.0, std::log(1e-6)), idle);
    }

    /// The tails of the rows a caller's design holds, `run` those of them that are the filter.
    template <typename S, std::size_t K>
    design_tails rows_tails(const std::array<biquad_row<double>, K>& rounded,
                            span<const biquad_row<double>>           run) noexcept {
        if constexpr (!format_traits<S>::is_fixed_point && K > 1) {
            if (detail::rows_loud(run)) {
                return detail::loud_rows_tails<S, K>(rounded, K - run.size());
            }
        }
        return detail::design_tail_counts<S, K>(rounded, run);
    }

    /// A design's residue after its exact tail. When S floats, the larger of 256 and the bound
    /// made from the rows it holds, in S's smallest normal values, as a float. None in fixed
    /// point, whose magnitude truncation drains the joints to zero there at the battery's
    /// designs; a section whose pole is very close to the circle can hold a cycle of an LSB or
    /// two at q15's output (CAT-BIQUAD-016).
    template <typename S>
    float design_residue(span<const biquad_row<double>> rounded) noexcept {
        if constexpr (format_traits<S>::is_fixed_point) {
            static_cast<void>(rounded);
            return 0.0f;
        }
        else {
            return detail::held_residue(rounded, static_cast<double>(std::numeric_limits<S>::min()));
        }
    }

} // namespace detail


template <typename S, std::size_t Order>
class butterworth_design;
template <typename S>
class k_weighting_design; // catenae/loudness_design.h


/// `Sections` biquad sections in S's kernel type, with the numbers its stage
/// reports. A class, not an aggregate: only `from_spec()`, `from_rows()` and `from_table()` produce one.
///
/// In fixed point its rows are Q2.30 in int32, the same for q15, q31 and Q4.27, rounded half away
/// from zero, and the stability check holds in them. A numerator's zero at z = 1 or z = -1 is kept
/// exact, b2 taking what b0 leaves of the rounded b1, within an LSB of its own rounding: a
/// high-pass passes no DC, a low-pass nothing at Nyquist. `from_spec()` scales the sections by the
/// L-infinity rule (Jackson 1970), those that pass their input left out, each inner joint's peak
/// gain 1 and the last carrying the design's own, G: the cascade is the double design's (DspTap's
/// `apply_section_gains`). The peaks are found over 257 uniform points over [0, 1/2] and 65 over 8
/// bandwidths, 1 - r, either side of each complex pole pair's angle, a scan within 0.98 of the peak
/// refined by golden section. The gain shift k, 0 to 3, multiplies the last numerator by 2^-k for
/// the least k that puts it in Q2.30, and the stage's output by 2^k: K-weighting's is 1, and a high
/// shelf's b1 passes -2 from about +2 dB at 0.03 of the rate. `from_spec()` refuses G of 4 or more,
/// the joints' guard bits (a +12.04 dB peak), and a coefficient outside Q2.30 for every k. The
/// lowest frequency is 1e-4 in q31 and Q4.27, where Q2.30's numerator keeps a Butterworth within
/// 0.062 dB of the double design at every order, and a little above it within 0.35, where the words
/// round worse (1.7 dB at 3e-5); and 1e-3 in q15, whose joints' noise (`biquad.h`) keeps 12 bits there.
///
/// The tails are of the rounded coefficients, plus a frame a section that is not one of a cut's
/// that pass their input. The exact tail is where DspTap's binary search over A^(2^j) finds ln(the
/// largest state) + ln of A^n's infinity norm below ln(the smallest): S's largest and smallest
/// normal floating, and 4 full scales and a joint's LSB (2^-29, 2^-60) fixed. The practical tail is
/// below ln 1e-6 (120 dB) from full scale. That norm rises and falls within the slowest pole's
/// period, so the search's n lies between the first frame the bound holds and the last it fails: 18
/// frames short of the last at order 8, 0.01, float. The residue, floating, is the larger of 256
/// and a bound made from the rows, in S's smallest normal values: under flush-to-zero each of a
/// section's nine operations a frame can lose one, and the recursion and the sections after it pass
/// on at most the sums of their impulse responses' magnitudes. It is an argument and no proof, run
/// against the stage over tens of thousands of designs; near the unit circle it is far above what a
/// stage keeps. Fixed point has none, its output zero after the exact tail (`biquad.h` pins its one
/// q31 cycle, whose output is silent).
///
/// `from_spec()` runs on the caller's stack, outside the audio path. On the Cortex-M33 its worst call
/// (the key `m33` of `scripts/icount.py` and `scripts/ceilings.py`) is, for a cookbook section,
/// 0.91 M instructions and 2,600 B of stack; for a low-pass of order 2, 4, 8 and 16, 0.67, 1.73,
/// 5.73 and 23.8 M and 2,520, 2,656, 6,400 and 22,448 B; in q31, 3.67 M and 2,624 B, and 3.47, 7.77,
/// 24.1 and 96.9 M, order 16's 22,608 B. An odd order costs more: over every order and both responses
/// a type of order 8 takes at most 6.85 M, one of 16 25.5 M, and one of 8 in q31 25.0 M.
///
/// | Contract   |                                                                                                  |
/// |------------|--------------------------------------------------------------------------------------------------|
/// | Rows       | fixed: Q2.30 in int32, rounded half away from zero; a numerator's zero at z = 1 or -1 kept exact |
/// | Scaling    | fixed: the L-infinity rule, each inner joint peaking at 1 and the last at the design's own, G    |
/// | Gain shift | fixed: the least k of 0 to 3 that puts the last numerator in Q2.30, the output times 2^k         |
/// | Refuses    | fixed: G of 4 or more (+12.04 dB), or a coefficient outside Q2.30 for every k                    |
/// | Lowest     | fixed: 1e-4 in q31 and Q4.27, 1e-3 in q15                                                        |
/// | Tails      | exact, from S's largest to smallest normal, or 4 full scales to a joint's LSB; practical, 120 dB |
/// | Residue    | floating: the larger of 256 smallest normals of S and the rows' bound; fixed: 0, the output zero |
/// | Limits     | a tail short of the last frame its bound fails                                                   |
///
/// Its requirements on fixed point, the tails and the residue, CAT-BIQUAD-DESIGN-004,
/// CAT-BIQUAD-DESIGN-006 to CAT-BIQUAD-DESIGN-010 and CAT-BIQUAD-DESIGN-015, and its limit,
/// CAT-BIQUAD-DESIGN-012, are in `requirements/biquad_design.sdoc`, which the file's card links.
template <typename S, std::size_t Sections = 1>
class biquad_design : public detail::biquad_gain_shift<format_traits<S>::is_fixed_point> {
    static_assert(Sections >= 1 && Sections <= 8, "catenae: a biquad design has 1 to 8 sections");
    static_assert(std::is_same<S, float>::value || std::is_same<S, double>::value || std::is_same<S, q15>::value
                      || std::is_same<S, q31>::value || std::is_same<S, q4_27>::value,
                  "catenae: a biquad design is float, double, q15, q31 or Q4.27");

  public:
    using coefficient_type                = detail::biquad_coefficient_t<S>;      ///< one coefficient
    using row_type                        = detail::biquad_row<coefficient_type>; ///< b0, b1, b2, a1, a2
    using table_type                      = std::array<row_type, Sections>;       ///< every section, in order
    static constexpr std::size_t sections = Sections;                             ///< how many

    /// One section from the cookbook (the card's statuses). Outside the audio path.
    static expected<biquad_design, status> from_spec(const biquad_spec& spec) noexcept {
        static_assert(Sections == 1, "catenae: from_spec(biquad_spec) designs one section; a cascade is a chain "
                                     "of them, a Butterworth or a table");
        const expected<detail::biquad_row<double>, status> designed = detail::cookbook_section(spec, min_frequency<S>);
        if (!designed) {
            return unexpected(designed.error());
        }
        const std::array<detail::biquad_row<double>, 1> exact = {{*designed}};
        return from_double(exact, detail::cookbook_reference(spec));
    }

    /// The design of a caller's own sections, its latency, tails and residue worked out from the rows
    /// it holds, or the status `biquad_rows.h` lists. Outside the audio path.
    static expected<biquad_design, status> from_rows(const biquad_rows<Sections>& rows) noexcept {
        return from_checked(rows.rows,
                            {rows.reference_frequency, rows.band, false, stage_latency{0.0f, 0.0f}, min_frequency<S>});
    }

    /// The same with the latency stated by a caller who knows it: nothing is read for it, and the
    /// rows' reference and band are not looked at. Its nominal may be below 0.
    static expected<biquad_design, status> from_rows(const biquad_rows<Sections>& rows,
                                                     stage_latency                latency) noexcept {
        return from_checked(rows.rows, {0.0, latency_band::everywhere, true, latency, min_frequency<S>});
    }

    /// A design from its rows and numbers, checked: every row's poles inside the unit
    /// circle and its coefficients finite, in S; the latency finite and its deviation not below 0;
    /// in fixed point a gain shift of 0 to 3, in floating point none. A table that fails does not
    /// initialise a constant; at run time it reaches the handler. The deviation is read by its
    /// bits, whatever the thread's flush-to-zero setting: a subnormal one below 0 is refused, one
    /// above 0 is stated as given, and -0 is stated as 0.
    static constexpr biquad_design from_table(const table_type& rows, const biquad_numbers& numbers,
                                              int gain_shift = 0) noexcept {
        check_always(detail::stable_table(rows) && detail::finite_number(numbers.nominal_latency)
                         && detail::stated_bound_ok(numbers.latency_deviation)
                         && detail::finite_number(numbers.flush_residue) && gain_shift >= 0
                         && gain_shift <= (k_fixed ? detail::k_max_gain_shift : 0),
                     check::table_rejected);
        return biquad_design(rows, numbers, gain_shift, detail::from_a_table{});
    }

    /// The sections, in the order they run.
    constexpr const table_type& table() const noexcept {
        return m_rows;
    }

    /// The stored numbers.
    constexpr const biquad_numbers& numbers() const noexcept {
        return m_numbers;
    }

    /// `{nominal, deviation}`, in frames.
    constexpr stage_latency latency() const noexcept {
        return {m_numbers.nominal_latency, m_numbers.latency_deviation};
    }

    /// The exact tail, in frames.
    constexpr std::size_t tail_frames() const noexcept {
        return m_numbers.tail_frames;
    }

    /// The practical tail, in frames.
    constexpr std::size_t practical_tail_frames() const noexcept {
        return m_numbers.practical_tail_frames;
    }

    /// The residue bound after the exact tail.
    constexpr float flush_residue() const noexcept {
        return m_numbers.flush_residue;
    }

  private:
    template <typename, std::size_t>
    friend class butterworth_design;
    template <typename>
    friend class k_weighting_design;

    static constexpr bool k_fixed = format_traits<S>::is_fixed_point;

    constexpr biquad_design(const table_type& rows, const biquad_numbers& numbers, int gain_shift) noexcept
    : detail::biquad_gain_shift<k_fixed>(gain_shift)
    , m_rows(rows)
    , m_numbers(numbers) {}

    /// A table's design: the same, the deviation stated by `stated_bound()` where it stands.
    constexpr biquad_design(const table_type& rows, const biquad_numbers& numbers, int gain_shift,
                            detail::from_a_table) noexcept
    : biquad_design(rows, numbers, gain_shift) {
        detail::state_deviation(m_numbers);
    }

    /// The rows a design holds of some double sections, and each as the double it is exactly.
    struct held_rows {
        table_type                                       rows{};
        std::array<detail::biquad_row<double>, Sections> rounded{};
        int                                              shift = 0;
    };

    /// The double sections in S, rounded and checked: false where a row is not stable in S or, in
    /// fixed point, the cascade's peak or a coefficient is past what the joints hold. The first
    /// `active` are the filter; the rest pass their input and are scaled by nothing. `Scale` is the
    /// L-infinity rule's over a designer's sections or over a caller's, a template argument so that
    /// an image of floating-point designs, which are not scaled, links neither.
    template <detail::linf_rule Scale>
    static bool hold(const std::array<detail::biquad_row<double>, Sections>& exact, std::size_t active,
                     held_rows& held) noexcept {
        table_type& rows = held.rows;
        if constexpr (k_fixed) {
            // Scaled by the L-infinity rule, the last numerator's excess factored out as 2^k;
            // refused where the cascade's own peak reaches the joints' two guard bits or a
            // coefficient leaves Q2.30 whatever k is.
            std::array<detail::biquad_row<double>, Sections> scaled = exact;
            const double gain = Scale(span<detail::biquad_row<double>>(scaled.data(), active));
            held.shift        = detail::to_q2_30(span<const detail::biquad_row<double>>(scaled.data(), active),
                                                 span<row_type>(rows.data(), active));
            if (!(gain < detail::k_fixed_gain_limit) || held.shift < 0) {
                return false;
            }
            for (std::size_t s = active; s < Sections; ++s) {
                rows[s][0] = 1073741824; // 2^30, 1: the joint handed on as it is
            }
            for (std::size_t s = 0; s < Sections; ++s) {
                for (std::size_t j = 0; j < 5; ++j) {
                    held.rounded[s][j] = static_cast<double>(rows[s][j]) / 1073741824.0; // 2^30
                }
            }
        }
        else {
            static_cast<void>(active);
            for (std::size_t s = 0; s < Sections; ++s) {
                for (std::size_t j = 0; j < 5; ++j) {
                    rows[s][j]         = static_cast<coefficient_type>(exact[s][j]);
                    held.rounded[s][j] = static_cast<double>(rows[s][j]);
                }
            }
        }
        return detail::stable_table(rows);
    }

    /// The design of the double sections in S: rounded, checked, and its latency and its tails
    /// those of the rounded coefficients, the rows it holds. The first `active` are the filter; the
    /// rest pass their input, and are in no number.
    static expected<biquad_design, status> from_double(const std::array<detail::biquad_row<double>, Sections>& exact,
                                                       detail::latency_reference reference,
                                                       std::size_t               active = Sections) noexcept {
        held_rows held;
        if (!hold<&detail::linf_scale>(exact, active, held)) {
            return unexpected(status::out_of_range);
        }
        const span<const detail::biquad_row<double>> run(held.rounded.data(), active);
        const stage_latency                          latency = detail::held_latency(run, reference);
        const detail::design_tails                   tails = detail::design_tail_counts<S, Sections>(held.rounded, run);
        const biquad_numbers numbers = {latency.nominal, latency.deviation, tails.exact, tails.practical,
                                        detail::design_residue<S>(run)};
        return biquad_design(held.rows, numbers, held.shift);
    }

    /// The design of a caller's sections, refused as `biquad_rows.h` says. The rows at the end that
    /// pass their input are in no number.
    static expected<biquad_design, status> from_checked(const std::array<detail::biquad_row<double>, Sections>& exact,
                                                        const detail::biquad_rows_asked& asked) noexcept {
        const expected<std::size_t, status> active =
            detail::biquad_rows_checked(span<const detail::biquad_row<double>>(exact), asked);
        if (!active) {
            return unexpected(active.error());
        }
        held_rows held;
        if (!hold<&detail::rows_linf_scale>(exact, *active, held)) {
            return unexpected(status::out_of_range);
        }
        const span<const detail::biquad_row<double>> run(held.rounded.data(), *active);
        if (!detail::rows_numerators_ok(span<const detail::biquad_row<double>>(exact.data(), *active), run)) {
            return unexpected(status::out_of_range);
        }
        // Asked before the searches: of a pole a rounding from the circle their powers' own rounding
        // is more than its decay, and a search would not end.
        if (!detail::rows_products_ok(run) || detail::with_pole_decay<S>(0, run) >= detail::k_rows_tail_limit) {
            return unexpected(status::out_of_range);
        }
        if constexpr (k_fixed) {
            // Of a cascade alone: one row is held as from_spec() holds its section, and comes back.
            if (*active > 1 && !detail::rows_joints_ok(run)) {
                return unexpected(status::out_of_range);
            }
        }
        const stage_latency        latency = detail::biquad_rows_latency(run, asked);
        const detail::design_tails tails   = detail::rows_tails<S, Sections>(held.rounded, run);
        const biquad_numbers       numbers = {latency.nominal, latency.deviation,
                                              detail::with_pole_decay<S>(tails.exact, run), tails.practical,
                                              detail::design_residue<S>(run)};
        if (!detail::rows_numbers_ok(latency.nominal, latency.deviation, numbers.tail_frames,
                                     numbers.practical_tail_frames, numbers.flush_residue)) {
            return unexpected(status::out_of_range);
        }
        return biquad_design(held.rows, numbers, held.shift);
    }

    table_type     m_rows;
    biquad_numbers m_numbers;
};


/// What a Butterworth is asked for: its cutoff, which of the two cuts, and its order.
/// `butterworth_spec{}` is a low-pass at 1 kHz at a rate of 48 kHz, of its type's order.
///
/// Its order is its type's unless the spec names one. An order from 1 to the type's makes a
/// Butterworth of that order, the sections it does not need passing their input, and one above the
/// type's is `out_of_range`.
struct butterworth_spec {
    double               cutoff   = 1.0 / 48.0;                    ///< the -3 dB point, in cycles per sample
    butterworth_response response = butterworth_response::lowpass; ///< which cut
    std::uint32_t        order    = 0;                             ///< 1 to the type's order; 0 is the type's own

    /// A copy with this `cutoff`.
    constexpr butterworth_spec with_cutoff(double value) const noexcept {
        return with(*this, &butterworth_spec::cutoff, value);
    }

    /// A copy with this `response`.
    constexpr butterworth_spec with_response(butterworth_response value) const noexcept {
        return with(*this, &butterworth_spec::response, value);
    }

    /// A copy with this `order`.
    constexpr butterworth_spec with_order(std::uint32_t value) const noexcept {
        return with(*this, &butterworth_spec::order, value);
    }
};


/// The Butterworth low-pass or high-pass of order `Order`, or of a lower one its spec names, in S,
/// as `(Order + 1) / 2` biquad sections.
template <typename S, std::size_t Order>
class butterworth_design {
    static constexpr std::size_t k_sections = detail::butterworth_sections_of<Order>::k_value;

  public:
    using design_type                  = biquad_design<S, k_sections>; ///< what from_spec() returns
    static constexpr std::size_t order = Order;                        ///< the highest order it makes

    /// The design at the spec's cutoff, its -3 dB point (the card's statuses).
    /// Outside the audio path: its stack and instruction count are on the card.
    static expected<design_type, status> from_spec(const butterworth_spec& spec) noexcept {
        const double cutoff   = spec.cutoff;
        const bool   highpass = spec.response == butterworth_response::highpass;
        if (!(cutoff <= std::numeric_limits<double>::max() && cutoff >= -std::numeric_limits<double>::max())
            || !(highpass || spec.response == butterworth_response::lowpass)) {
            return unexpected(status::invalid_argument);
        }
        if (cutoff < min_frequency<S> || cutoff > 0.5 - min_frequency<S> || spec.order > Order) {
            return unexpected(status::out_of_range);
        }
        const std::size_t                                  poles = spec.order == 0 ? Order : std::size_t{spec.order};
        std::array<detail::biquad_row<double>, k_sections> exact{};
        detail::butterworth_sections(poles, cutoff, spec.response, span<detail::biquad_row<double>>(exact));
        // Read where its gain is 1: at DC, and a high-pass's at Nyquist.
        return design_type::from_double(exact, detail::latency_reference{highpass ? 0.5 : 0.0, false}, (poles + 1) / 2);
    }
};


CATENAE_END_NAMESPACE

#endif // CATENAE_BIQUAD_DESIGN_H
