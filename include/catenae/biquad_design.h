/// @file biquad_design.h
/// @brief Recursive designs: a biquad section from the Audio EQ Cookbook, an even-order
/// Butterworth low-pass as a cascade of them, and a checked table (D37, PLAN.md 3.3, 9.2).
///
/// | Contract    |                                                                             |
/// |-------------|-----------------------------------------------------------------------------|
/// | A design    | `biquad_design<S, Sections>`: each section's b0, b1, b2, a1, a2 in the kernel's |
/// |             | type, and the numbers its stage reports; made only by `make()` or `from_table()` |
/// | Cookbook    | `biquad_design<S>::make(biquad_spec)`: low-pass, high-pass, band-pass of skirt |
/// |             | gain Q and of 0 dB peak, notch, all-pass, peaking, low and high shelf, at f0 and |
/// |             | Q, the last three with a gain in dB (Bristow-Johnson, "Cookbook formulae for   |
/// |             | audio EQ biquad filter coefficients"; the shelves in its Q form)               |
/// | Butterworth | `butterworth_design<S, Order>::make(cutoff)`: even orders 2 to 16, -3 dB at the |
/// |             | cutoff, bilinear with pre-warping, poles in increasing radius (Oppenheim and  |
/// |             | Schafer, "Discrete-Time Signal Processing", 3rd ed., 7.2; DspTap, NOTICE.md)  |
/// | Frequencies | cycles per sample, `min_frequency<S>` to 1/2 less it: 1e-5 in double, 1e-4  |
/// |             | in float, q31 and Q4.27, 1e-3 in q15 (its reasons beside it)                  |
/// | Rejects     | `status::invalid_argument`: a NaN or infinite argument, a Q not above 0;      |
/// |             | `status::out_of_range`: a frequency outside the bounds, coefficients that in S |
/// |             | are not finite or put a pole on or outside the unit circle, and in fixed point |
/// |             | what the class's card names                                                   |
/// | Latency     | `{nominal, deviation}` in frames, of the double design: the group delay at DC |
/// |             | (Nyquist for the high-pass, f0 for the band-passes), and its largest departure |
/// |             | over the points of 1,025 from 0 to 1/2 within 3 dB of the largest gain (all of |
/// |             | them for peaking, shelving and all-pass); a Butterworth's over 1,025 points  |
/// |             | from 0 to its cutoff, DspTap's definition                                     |
/// | Tails       | of the coefficients in S, plus one frame per section: exact, where DspTap's    |
/// |             | binary search over A^(2^j) finds ln(S's largest) + ln ||A^n|| below ln(S's    |
/// |             | smallest normal); practical, where it finds ln ||A^n|| below ln 1e-6 (120 dB)  |
/// | Limits      | ||A^n|| rises and falls within the slowest pole's period: the search's n lies   |
/// |             | between the first frame the bound holds and the last it fails (18 frames short |
/// |             | at order 8, 0.01, float); from full scale a state decays far sooner than that  |
/// | Residue     | 256 times S's smallest normal after the exact tail (DspTap's bound), pinned at |
/// |             | the battery's designs under either flush-to-zero setting                      |
/// | Cost        | `make()` runs in the caller's frame, outside the audio path. Cortex-M33, worst |
/// |             | call (Bench run 45837885047; order 4's stack 46089381559): a cookbook section   |
/// |             | 28.2 M, 1,380 B; order 2, 4, 8, 16: 9.8, 16.8, 33.0, 74.8 M, 1,300, 2,168, 6,120, 22,008 B |
/// | Table       | `from_table(rows, numbers)` checks, exactly in S, each row's poles inside the |
/// |             | unit circle and its coefficients finite: a failing table does not initialise a |
/// |             | constant, and one met at run time reaches `check::table_rejected`              |
/// | Formats     | float, double, q15, q31 and Q4.27, the fixed-point ones on the class's card  |
/// | Rationale   | D24, D37, D47, D54, PLAN.md 3.3                                               |
///
/// @req{CAT-BIQUAD-DESIGN-001} Each of the cookbook's nine is its formula: at the battery's
/// f0, Q and gains its coefficients are the printed formula's within rounding, its gain at f0
/// the response's (Q, 0 dB, zero, the gain, half of it for a shelf; unity everywhere for the
/// all-pass), and its nominal latency its group delay at the reference frequency.
/// @req{CAT-BIQUAD-DESIGN-002} A Butterworth of order N is -3.0103 dB at its cutoff, unity at
/// DC and zero at Nyquist; its sections are the cookbook low-pass at the Butterworth Qs within
/// rounding, in increasing pole radius.
/// @req{CAT-BIQUAD-DESIGN-003} `make()` rejects what its card names with the status it names,
/// and accepts the bounds at every order.
/// @req{CAT-BIQUAD-DESIGN-004} Each tail lies between the first frame its bound holds and the
/// last frame it fails, counted by multiplying the kernel's own transition in frame by frame,
/// plus one per section; the plan's figures (14,736 and 149,085 frames) are reproduced.
/// @req{CAT-BIQUAD-DESIGN-005} `from_table` accepts a stable table bit for bit and refuses a
/// pole on or outside the unit circle or a coefficient that is not finite: in a constant it does
/// not compile (`compile_fail/biquad_table_unstable.cpp`), at run time `check::table_rejected`.

// Copyright 2026 Timothy Place and the catenae contributors
#ifndef CATENAE_BIQUAD_DESIGN_H
#define CATENAE_BIQUAD_DESIGN_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <type_traits>

#include "catenae/check.h"
#include "catenae/detail/abi.h"
#include "catenae/detail/biquad_kernel.h"
#include "catenae/detail/convert.h"
#include "catenae/detail/iir_fixed.h"
#include "catenae/detail/recursive_tail.h"
#include "catenae/detail/shift.h"
#include "catenae/expected.h"
#include "catenae/sample_format.h"
#include "catenae/span.h"
#include "catenae/stage_traits.h"

namespace catenae {
    inline namespace CATENAE_ABI {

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

        /// What the cookbook designs one section from.
        struct biquad_spec {
            biquad_response response;  ///< which formula
            double          frequency; ///< f0, in cycles per sample
            double          q;         ///< Q, above 0 (the shelves take the cookbook's Q form too)
            double          gain_db;   ///< peaking and shelving: the gain in dB; unread otherwise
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
        /// design within 0.045 dB of the double one at every order (at 1e-5 a Butterworth's b0 is
        /// about one LSB). In q15 1e-3, where the noise of its Q2.29 joints, which poles near
        /// z = 1 amplify, leaves every order at least 12 bits (-71.6 dBFS at order 16).
        template <typename S>
        inline constexpr double min_frequency =
            std::is_same<S, double>::value ? 1e-5 : (std::is_same<S, q15>::value ? 1e-3 : 1e-4);

        namespace detail {
            /// A section's coefficient: the sample's own type when it floats, Q2.30 in an int32
            /// for a fixed-point format (the recursive kernel's coefficients; arithmetic at C6).
            template <typename S>
            using biquad_coefficient_t =
                std::conditional_t<format_traits<S>::is_fixed_point, std::int32_t, storage_t<S>>;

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
                    constexpr std::int64_t one = detail::shift_left(std::int64_t{1}, 30);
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

            /// Whether a stored number is finite and, for a residue, not negative.
            constexpr bool finite_number(float x) noexcept {
                return x <= std::numeric_limits<float>::max() && x >= -std::numeric_limits<float>::max();
            }

            // The compiled designers (src/biquad_design.cpp): design-time arithmetic in double.

            /// The cookbook's section for `spec`, normalised by a0, in double; the statuses of
            /// the card. Checks the arguments, not the format: `make()` does that.
            expected<biquad_row<double>, status> cookbook_section(const biquad_spec& spec, double low) noexcept;
            /// The sections of an order-N Butterworth low-pass at `cutoff`, in increasing pole
            /// radius, into `out` (N / 2 of them). Precondition: an even N from 2 to 16 and a
            /// cutoff within the double bounds.
            void butterworth_sections(std::size_t order, double cutoff, span<biquad_row<double>> out) noexcept;
            /// The cascade's group delay at f cycles per sample, in frames.
            double cascade_group_delay(span<const biquad_row<double>> sections, double f) noexcept;
            /// The cascade's magnitude at f.
            double cascade_magnitude(span<const biquad_row<double>> sections, double f) noexcept;
            /// A cookbook section's latency, by the card's rule.
            stage_latency cookbook_latency(const biquad_row<double>& section, const biquad_spec& spec) noexcept;
            /// A Butterworth's latency: the group delay at DC and the largest departure from it
            /// over 1,025 points from 0 to the cutoff.
            stage_latency butterworth_latency(span<const biquad_row<double>> sections, double cutoff) noexcept;
            /// The peak magnitude of each partial cascade, sections 0 to i, over [0, 1/2]: the
            /// largest of 1,025 uniform points and of 65 about each complex pole pair's angle, over
            /// 8 of its bandwidths 1 - r either side, each scan's largest refined by golden section.
            void cascade_partial_peaks(span<const biquad_row<double>> sections, span<double> peaks) noexcept;
            /// The L-infinity distribution (Jackson 1970): section i's numerator scaled so that the
            /// cascade to its output peaks at 1, for every section but the last, which carries the
            /// rest so the cascade is unchanged. Returns the whole cascade's peak.
            double linf_scale(span<biquad_row<double>> sections) noexcept;
            /// Each coefficient times 2^30, rounded half away from zero, into `rows`, the last
            /// section's numerator times 2^-k for the least gain shift k, 0 to 3, that puts it in
            /// Q2.30's [-2, 2): k, or -1 where no k does or another coefficient is outside it.
            int to_q2_30(span<const biquad_row<double>> exact, span<biquad_row<std::int32_t>> rows) noexcept;

            /// A design's gain shift: none in floating point, k in fixed point.
            template <bool Fixed>
            class biquad_gain_shift {
              public:
                constexpr explicit biquad_gain_shift(int) noexcept {}
                /// 0: a floating cascade's output is its last section's.
                static constexpr int gain_shift() noexcept { return 0; }
            };
            template <>
            class biquad_gain_shift<true> {
              public:
                constexpr explicit biquad_gain_shift(int k) noexcept
                    : m_shift(static_cast<std::uint8_t>(k)) {}
                /// k: the output is the last joint times 2^k.
                constexpr int gain_shift() const noexcept { return m_shift; }

              private:
                std::uint8_t m_shift;
            };

            /// The residue bound after the exact tail, as a float: 256 times S's smallest
            /// normal value, and float's smallest positive value where that rounds to zero.
            template <typename S>
            constexpr float residue_bound() noexcept {
                const double bound = 256.0 * static_cast<double>(std::numeric_limits<S>::min());
                const auto   f     = static_cast<float>(bound);
                return f > 0.0f ? f : std::numeric_limits<float>::denorm_min();
            }

            /// The peak gain at which a fixed-point design is refused: the joints' two guard bits,
            /// so a full-scale sine never takes the last joint past them.
            inline constexpr double k_fixed_gain_limit = 4.0;

            /// A design's exact tail: S's for a floating format; for a fixed-point one, from the
            /// joints' largest, 4, to one LSB of a joint, 2^-29 or 2^-60, plus a frame a section.
            template <typename S, std::size_t K>
            std::size_t design_exact_tail(const std::array<biquad_row<double>, K>& rounded) noexcept {
                if constexpr (format_traits<S>::is_fixed_point) {
                    return fixed_exact_tail_frames<K>(rounded, iir_ladder<storage_t<S>>::k_joint_frac_bits);
                }
                else {
                    return exact_tail_frames<S, K>(rounded);
                }
            }

            /// A design's residue after its exact tail: S's bound when it floats, none in fixed
            /// point, whose magnitude truncation drains every joint to zero there (the battery pins
            /// it at its designs).
            template <typename S>
            constexpr float design_residue() noexcept {
                if constexpr (format_traits<S>::is_fixed_point) {
                    return 0.0f;
                }
                else {
                    return residue_bound<S>();
                }
            }
        } // namespace detail

        template <typename S, std::size_t Order>
        class butterworth_design;
        template <typename S>
        class k_weighting_design; // catenae/loudness_design.h

        /// @brief `Sections` biquad sections in S's kernel type, with the numbers its stage
        /// reports. A class, not an aggregate: only `make()` and `from_table()` produce one.
        ///
        /// | Fixed point |                                                                    |
        /// |-------------|--------------------------------------------------------------------|
        /// | Rows        | Q2.30 in int32, the same for q15, q31 and Q4.27, rounded half away |
        /// |             | from zero; the stability check holds in them                       |
        /// | Scaling     | `make()` scales the sections by the L-infinity rule (Jackson 1970), |
        /// |             | each inner joint's peak gain 1 and the last carrying the design's   |
        /// |             | own, G: the cascade is the double design's (DspTap's               |
        /// |             | `apply_section_gains`). Peaks: 257 uniform points over [0, 1/2] and |
        /// |             | 65 over 8 bandwidths, 1 - r, either side of each complex pole pair's |
        /// |             | angle, a scan within 0.98 of the peak refined by golden section     |
        /// | Gain shift  | k, 0 to 3: the last numerator times 2^-k for the least k that puts  |
        /// |             | it in Q2.30, the stage's output times 2^k. K-weighting's is 1; a    |
        /// |             | high shelf's b1 passes -2 from about +2 dB at 0.03 of the rate      |
        /// | Refuses     | `status::out_of_range` where G is 4 or more, the joints' guard bits |
        /// |             | (a +12.04 dB peak), or a coefficient is outside Q2.30 for every k   |
        /// | Lowest      | 1e-4 in q31 and Q4.27: Q2.30's numerator keeps the response within  |
        /// |             | 0.0060 dB (order 2) to 0.0448 (16) of the double design there, 1.7 dB |
        /// |             | at 3e-5. 1e-3 in q15: its joints' noise (`biquad.h`) keeps 12 bits   |
        /// | Tails       | exact: from joints of 4 full scales to an LSB of one (2^-29, 2^-60),|
        /// |             | plus a frame a section; practical as floating. Residue 0: after the |
        /// |             | exact tail the output is zero (`biquad.h`'s limit for the joints)    |
        /// | Table       | `from_table(rows, numbers, k)`, k 0 to 3; a floating table takes 0  |
        /// | Cost        | outside the audio path, in double; Cortex-M33, worst call (Bench run |
        /// |             | FILL): cookbook FILL; order 2, 4, 8, 16: FILL                        |
        ///
        /// @req{CAT-BIQUAD-DESIGN-006} In fixed point every inner joint of a design `make()` gives
        /// peaks at 1 and the last at the design's peak, within the rows' rounding, and the rounded
        /// design is the double one within the card's bound at the lowest frequency.
        /// @req{CAT-BIQUAD-DESIGN-007} In fixed point `make()` refuses a peak gain of 4 or more and
        /// coefficients outside Q2.30 for every gain shift, choosing the least shift that fits, and
        /// refuses a frequency below the format's lowest.
        /// @req{CAT-BIQUAD-DESIGN-008} The peak search finds each partial cascade's peak within
        /// 1e-8 of a dense search, never below it by more, a resonance far narrower than its uniform
        /// scan included; scaled, every inner partial peaks at 1.
        /// @req{CAT-BIQUAD-DESIGN-009} `from_table` takes a gain shift of 0 to 3 in fixed point and
        /// none in floating point: any other does not initialise a constant and at run time reaches
        /// `check::table_rejected`; the examples' tables are `make()`'s.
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
            static expected<biquad_design, status> make(const biquad_spec& spec) noexcept {
                static_assert(Sections == 1, "catenae: make(biquad_spec) designs one section; a cascade is a chain "
                                             "of them, a Butterworth or a table");
                const expected<detail::biquad_row<double>, status> designed =
                    detail::cookbook_section(spec, min_frequency<S>);
                if (!designed) {
                    return unexpected(designed.error());
                }
                const std::array<detail::biquad_row<double>, 1> exact = {{*designed}};
                return from_double(exact, detail::cookbook_latency(*designed, spec));
            }

            /// A design from its rows and numbers, checked: every row's poles inside the unit
            /// circle and its coefficients finite, in S; the latency finite; in fixed point a gain
            /// shift of 0 to 3, in floating point none. A table that fails does not initialise a
            /// constant; at run time it reaches the handler.
            static constexpr biquad_design from_table(const table_type& rows, const biquad_numbers& numbers,
                                                      int gain_shift = 0) noexcept {
                detail::check_always(detail::stable_table(rows) && detail::finite_number(numbers.nominal_latency)
                                         && detail::finite_number(numbers.latency_deviation)
                                         && detail::finite_number(numbers.flush_residue) && gain_shift >= 0
                                         && gain_shift <= (k_fixed ? detail::k_max_gain_shift : 0),
                                     check::table_rejected);
                return biquad_design(rows, numbers, gain_shift);
            }

            /// The sections, in the order they run.
            constexpr const table_type& table() const noexcept { return m_rows; }
            /// The stored numbers.
            constexpr const biquad_numbers& numbers() const noexcept { return m_numbers; }
            /// `{nominal, deviation}`, in frames.
            constexpr stage_latency latency() const noexcept {
                return {m_numbers.nominal_latency, m_numbers.latency_deviation};
            }
            /// The exact tail, in frames.
            constexpr std::size_t tail_frames() const noexcept { return m_numbers.tail_frames; }
            /// The practical tail, in frames.
            constexpr std::size_t practical_tail_frames() const noexcept { return m_numbers.practical_tail_frames; }
            /// The residue bound after the exact tail.
            constexpr float flush_residue() const noexcept { return m_numbers.flush_residue; }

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

            /// The design of the double sections in S: rounded, checked, its tails from the
            /// rounded coefficients and its latency the double design's.
            static expected<biquad_design, status>
            from_double(const std::array<detail::biquad_row<double>, Sections>& exact, stage_latency latency) noexcept {
                table_type                                       rows{};
                std::array<detail::biquad_row<double>, Sections> rounded{};
                int                                              shift = 0;
                if constexpr (k_fixed) {
                    // Scaled by the L-infinity rule, the last numerator's excess factored out as 2^k;
                    // refused where the cascade's own peak reaches the joints' two guard bits or a
                    // coefficient leaves Q2.30 whatever k is (PLAN.md 3.3).
                    std::array<detail::biquad_row<double>, Sections> scaled = exact;
                    const double gain = detail::linf_scale(span<detail::biquad_row<double>>(scaled));
                    shift = detail::to_q2_30(span<const detail::biquad_row<double>>(scaled), span<row_type>(rows));
                    if (!(gain < detail::k_fixed_gain_limit) || shift < 0) {
                        return unexpected(status::out_of_range);
                    }
                    for (std::size_t s = 0; s < Sections; ++s) {
                        for (std::size_t j = 0; j < 5; ++j) {
                            rounded[s][j] = static_cast<double>(rows[s][j]) / 1073741824.0; // 2^30
                        }
                    }
                }
                else {
                    for (std::size_t s = 0; s < Sections; ++s) {
                        for (std::size_t j = 0; j < 5; ++j) {
                            rows[s][j]    = static_cast<coefficient_type>(exact[s][j]);
                            rounded[s][j] = static_cast<double>(rows[s][j]);
                        }
                    }
                }
                if (!detail::stable_table(rows)) {
                    return unexpected(status::out_of_range);
                }
                const biquad_numbers numbers = {
                    latency.nominal, latency.deviation, detail::design_exact_tail<S, Sections>(rounded),
                    detail::practical_tail_frames<Sections>(rounded), detail::design_residue<S>()};
                return biquad_design(rows, numbers, shift);
            }

            table_type     m_rows;
            biquad_numbers m_numbers;
        };

        /// @brief The even-order Butterworth low-pass in S, as `Order / 2` biquad sections.
        template <typename S, std::size_t Order>
        class butterworth_design {
            static_assert(Order >= 2 && Order <= 16 && Order % 2 == 0,
                          "catenae: a Butterworth is of even order 2 to 16");

          public:
            using design_type                  = biquad_design<S, Order / 2>; ///< what make() returns
            static constexpr std::size_t order = Order;                       ///< its order

            /// The design at `cutoff` cycles per sample, its -3 dB point (the card's statuses).
            /// Outside the audio path: its stack and instruction count are on the card.
            static expected<design_type, status> make(double cutoff) noexcept {
                if (!(cutoff <= std::numeric_limits<double>::max() && cutoff >= -std::numeric_limits<double>::max())) {
                    return unexpected(status::invalid_argument);
                }
                if (cutoff < min_frequency<S> || cutoff > 0.5 - min_frequency<S>) {
                    return unexpected(status::out_of_range);
                }
                std::array<detail::biquad_row<double>, Order / 2> exact{};
                detail::butterworth_sections(Order, cutoff, span<detail::biquad_row<double>>(exact));
                return design_type::from_double(
                    exact, detail::butterworth_latency(span<const detail::biquad_row<double>>(exact), cutoff));
            }
        };

    } // namespace CATENAE_ABI
} // namespace catenae

#endif // CATENAE_BIQUAD_DESIGN_H
