/// @file filter_bank_design.cpp
/// @brief The filter bank's designer, in float and in double: the sections of a Butterworth band-pass
/// from each band's centre and Q, and the latency, the tails and the residue of the bank they make;
/// and the coefficient of a band meter's time constant.
//
// Copyright 2026 Timothy Place
//
// A band is two numbers, `g`, its centre through the tangent, and `d`, its width over that. Its
// sections are the analogue low-pass prototype's poles p taken through `s -> (s^2 + 1) / (d s)`, s in
// units of `g`: the two roots r of `s^2 - p d s + 1`, whose product is 1, are each a section of corner
// `g |r|` and damping `-2 Re(r) / |r|`, its band node scaled by `d / |r|`; an odd prototype's real pole
// is one section, of corner `g` and damping `d`. The band's power is then 1 at `g` and one half where
// the prototype's frequency is 1, at `g (sqrt(1 + d^2 / 4) -+ d / 2)`.
//
// The group delay is exact through the bilinear map: with x = w / g, a section's is
// `k (1 + x^2) / ((1 - x^2)^2 + k^2 x^2) / g`, times `(1 + w^2) / 2`, w the tangent of half the
// frequency.
//
// A band's tail is the sum of its sections', each the one `svf_design` states for that corner and Q:
// a section's tail is stated from any memory the format holds, so once the section ahead of it is at
// rest it needs its own and no more. Its residue is each section's, as `svf_design` states it, through
// the sections after it, `band_gain()` the most a section makes of a bounded input.
//
// A band meter's coefficient is `1 - exp(-1 / T)`, here `-expm1(-1 / T)`, which keeps its precision
// where T is long.
//
// Everything is in the type R the bank's words are in, each constant written in R, so the float
// designer calls the maths library in single precision alone and links no software double.

#include "catenae/filter_bank_design.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <type_traits>

#include "catenae/band_meter.h"
#include "catenae/compiler.h"
#include "catenae/detail/band_nodes.h"
#include "catenae/detail/svf_kernel.h"
#include "catenae/expected.h"
#include "catenae/span.h"
#include "catenae/svf_design.h"
#include "svf_design_parts.h"

CATENAE_BEGIN_NAMESPACE


namespace detail {

    namespace {

        /// The most sections a band has.
        constexpr std::size_t k_most_sections = 4;

        /// The steps a band's delay is read at from its lower edge to its upper: a 64th of their ratio.
        constexpr int k_delay_steps = 64;

        /// A band's sections, the first `count` of them.
        template <typename R>
        struct band_rows {
            std::array<band_section<R>, k_most_sections> row;
            std::size_t                                  count;
        };

        /// A band's centre through the tangent and its width over that.
        template <typename R>
        struct band_shape {
            R g;
            R d;
        };

        /// The shape of a band from its centre and its Q, or why it has none.
        template <typename R>
        expected<band_shape<R>, status> shape_of(R centre, R q, band_fit fit) noexcept {
            if (!svf_finite(centre) || !svf_finite(q) || !(centre > R{0}) || !(q > R{0})) {
                return unexpected(status::invalid_argument);
            }
            if (q < k_band_q_low<R>) {
                return unexpected(status::out_of_range);
            }
            if (fit == band_fit::centre) {
                if (centre < svf_min_frequency<R> || centre > svf_max_frequency<R>) {
                    return unexpected(status::out_of_range);
                }
                return band_shape<R>{g_of(centre), R{1} / q};
            }
            // The two edges, centre (sqrt(1 + h^2) -+ h) with h = 1 / (2 Q), the lower by its
            // reciprocal, so that a wide band's does not cancel.
            const R h     = R{1} / (q + q);
            const R reach = std::sqrt(R{1} + h * h) + h;
            const R low   = centre / reach;
            const R asked = centre * reach;
            const R most  = filter_bank_highest_edge<R>;
            static_assert(filter_bank_highest_edge<R> <= svf_max_frequency<R>, "catenae: the held edge has a tangent");
            if (low < svf_min_frequency<R> || !(centre < most)) {
                return unexpected(status::out_of_range);
            }
            const R t1 = g_of(low);
            const R t2 = g_of(asked < most ? asked : most);
            const R g  = std::sqrt(t1 * t2);
            return band_shape<R>{g, (t2 - t1) / g};
        }

        /// A complex number, for the prototype's poles and the map's roots.
        template <typename R>
        struct cx {
            R re;
            R im;
        };

        /// The square root in the right half plane of `z`, which is not 0: the larger part by a sum that
        /// does not cancel, the smaller by a quotient.
        template <typename R>
        cx<R> root_of(const cx<R>& z) noexcept {
            const R larger_part = std::sqrt((std::hypot(z.re, z.im) + magnitude(z.re)) / R{2});
            const R other       = magnitude(z.im) / (larger_part + larger_part);
            const R re          = z.re >= R{0} ? larger_part : other;
            const R im          = z.re >= R{0} ? other : larger_part;
            return {re, z.im < R{0} ? -im : im};
        }

        /// A section more in `rows`, or false where the kernel does not run it.
        template <typename R>
        bool add_section(band_rows<R>& rows, R g, R k, R m1) noexcept {
            const svf_pair<R>     derived = svf_derived(g, k);
            const band_section<R> made    = {g, k, m1, derived[0], derived[1]};
            rows.row[rows.count]          = made;
            ++rows.count;
            return band_section_accepted(made);
        }

        /// A band's sections: the real pole's first where `count` is odd, then each pair's two, the pairs
        /// in ascending Q and in each the lower corner first. False where the kernel does not run one.
        template <typename R>
        bool sections_of(const band_shape<R>& band, std::size_t count, band_rows<R>& rows) noexcept {
            bool ok = true;
            if (count % 2 != 0) {
                ok = add_section(rows, band.g, band.d, band.d);
            }
            for (std::size_t i = 0; ok && i < count / 2; ++i) {
                // The pole of pair i in the upper half plane, times d.
                const R     half = R{1} / (R{2} * butterworth_q<R>(count, i));
                const cx<R> a    = {-band.d * half, band.d * std::sqrt(R{1} - half * half)};
                // The root of s^2 - a s + 1 outside the unit circle, by the sum that does not cancel.
                const cx<R> s      = root_of(cx<R>{a.re * a.re - a.im * a.im - static_cast<R>(4), R{2} * a.re * a.im});
                const R     sign   = a.re * s.re + a.im * s.im < R{0} ? R{-1} : R{1};
                const cx<R> root   = {(a.re + sign * s.re) / R{2}, (a.im + sign * s.im) / R{2}};
                const R     radius = std::sqrt(root.re * root.re + root.im * root.im);
                // The other root is its reciprocal: 1 / radius, and the same angle from the real axis.
                const R k = R{-2} * root.re / radius;
                ok        = add_section(rows, band.g / radius, k, band.d * radius)
                     && add_section(rows, band.g * radius, k, band.d / radius);
            }
            return ok;
        }

        /// A band's group delay, in frames, at the frequency whose tangent is `w`.
        template <typename R>
        R delay_at(const band_rows<R>& rows, R w) noexcept {
            R sum = R{0};
            for (std::size_t s = 0; s < rows.count; ++s) {
                const R x2  = (w / rows.row[s].g) * (w / rows.row[s].g);
                const R k   = rows.row[s].k;
                const R gap = R{1} - x2;
                sum += k * (R{1} + x2) / (gap * gap + k * k * x2) / rows.row[s].g;
            }
            return sum * (R{1} + w * w) / R{2};
        }

        /// The least and the greatest delay of the bands seen.
        template <typename R>
        struct delay_span {
            R least    = std::numeric_limits<R>::max();
            R greatest = R{0};

            void see(R delay) noexcept {
                least    = smaller(least, delay);
                greatest = larger(greatest, delay);
            }
        };

        /// A band's delays across its pass band, into `seen`: at its centre, its two edges and the 63
        /// frequencies between them that divide their ratio evenly, since the delay of two sections or
        /// more is greatest between the centre and an edge.
        template <typename R>
        CATENAE_NOINLINE void see_delays(const band_shape<R>& band, const band_rows<R>& rows,
                                         delay_span<R>& seen) noexcept {
            const R half  = band.d / R{2};
            const R reach = std::sqrt(R{1} + half * half) + half;
            seen.see(delay_at(rows, band.g));
            seen.see(delay_at(rows, band.g * reach));
            // The edges stand `reach` squared apart, whose 64th root is five square roots of `reach`.
            R step = reach;
            for (int i = 0; i < 5; ++i) {
                step = std::sqrt(step);
            }
            R w = band.g / reach;
            for (int i = 0; i < k_delay_steps; ++i) {
                seen.see(delay_at(rows, w));
                w *= step;
            }
        }

        /// The sum of two counts of frames, the largest of 32 bits where it does not fit.
        std::uint32_t sum_of(std::uint32_t a, std::size_t b) noexcept {
            const std::uint32_t most = std::numeric_limits<std::uint32_t>::max();
            return b >= most - a ? most : a + static_cast<std::uint32_t>(b);
        }

        /// The most a section makes of a bounded input at its scaled band node, the sum of its impulse
        /// response's magnitudes: crossover_design.cpp's bound, `most + sqrt(pi most slope)`, `most` the
        /// response's peak, `1 / k`, and `slope` a bound on its derivative in frequency. On s = j x that
        /// is `(1 + x^2) / u` times `(1 + g^2 x^2) / (2 g)`, u the denominator's square, which is at
        /// least `(1 + x^2)^2` times the lesser of 1 and `k^2 / 4`.
        template <typename R>
        R band_gain(const band_section<R>& s) noexcept {
            const R most  = R{1} / s.k;
            const R slope = (R{1} / s.g + s.g) / R{2} * larger(R{1}, static_cast<R>(4) * most * most);
            return s.m1 * (most + std::sqrt(k_svf_pi<R> * most * slope));
        }

        /// The band-pass section `svf_design` makes at the corner and the Q of a section's words, each
        /// brought within what that takes, since a corner back from its tangent may round out of it.
        template <typename R>
        CATENAE_NOINLINE expected<svf_design<R, 1>, status> as_svf(const band_section<R>& s) noexcept {
            svf_spec<R> spec{};
            const R     corner = std::atan(s.g) / k_svf_pi<R>;
            spec.response      = svf_response::bandpass;
            spec.frequency     = larger(svf_min_frequency<R>, smaller(svf_max_frequency<R>, corner));
            spec.q             = larger(k_band_q_low<R>, smaller(static_cast<R>(100), R{1} / s.k));
            return svf_design<R, 1>::from_spec(spec);
        }

        /// A bank's tails, and in float what a band's flushed values can hold its output at, in units of
        /// the smallest normal value. A double band's is under what a float holds, whatever it is.
        template <typename R>
        struct tail_span {
            std::uint32_t exact     = 0;
            std::uint32_t practical = 0;
            R             held      = R{0};

            /// A band's tails and what it is held at, where the bank's are less. False where
            /// `svf_design` refuses one of its sections. Kept out of line for the stack frame of
            /// `designed()`, which GCC on Arm would otherwise carry past 512 bytes.
            CATENAE_NOINLINE bool see(const band_rows<R>& rows) noexcept {
                std::uint32_t mine      = 0;
                std::uint32_t mine_120  = 0;
                R             mine_held = R{0};
                for (std::size_t s = 0; s < rows.count; ++s) {
                    const expected<svf_design<R, 1>, status> one = as_svf(rows.row[s]);
                    if (!one) {
                        return false;
                    }
                    mine     = sum_of(mine, one->tail_frames());
                    mine_120 = sum_of(mine_120, one->practical_tail_frames());
                    if constexpr (std::is_same<R, float>::value) {
                        const R own = one->flush_residue() / std::numeric_limits<R>::min();
                        mine_held   = mine_held * band_gain(rows.row[s]) + own * rows.row[s].m1;
                    }
                }
                exact     = mine > exact ? mine : exact;
                practical = mine_120 > practical ? mine_120 : practical;
                held      = larger(held, mine_held);
                return true;
            }

            /// The residue: float's smallest positive value where it is below what a float holds.
            float residue() const noexcept {
                if constexpr (std::is_same<R, float>::value) {
                    if (held >= R{1}) {
                        return held * std::numeric_limits<float>::min();
                    }
                }
                return std::numeric_limits<float>::denorm_min();
            }
        };

        template <typename R>
        filter_bank_answer designed(const filter_bank_request<R>& request, span<band_section<R>> out,
                                    filter_bank_numbers& numbers) noexcept {
            const std::size_t bands = request.centre.size();
            delay_span<R>     delays;
            tail_span<R>      tails;
            for (std::size_t b = 0; b < bands; ++b) {
                const expected<band_shape<R>, status> shape = shape_of(request.centre[b], request.q[b], request.fit);
                if (!shape) {
                    return {false, shape.error(), b};
                }
                band_rows<R> rows{};
                if (!sections_of(*shape, request.sections, rows) || !tails.see(rows)) {
                    return {false, status::out_of_range, b};
                }
                see_delays(*shape, rows, delays);
                if (!out.empty()) {
                    for (std::size_t s = 0; s < rows.count; ++s) {
                        out[b * rows.count + s] = rows.row[s];
                    }
                }
            }
            numbers = {static_cast<float>((delays.least + delays.greatest) / R{2}),
                       static_cast<float>((delays.greatest - delays.least) / R{2}), tails.exact, tails.practical,
                       tails.residue()};
            return {true, status::out_of_range, bands};
        }

    } // namespace

    filter_bank_answer filter_bank_designed(const filter_bank_request<float>& request, span<band_section<float>> rows,
                                            filter_bank_numbers& numbers) noexcept {
        return designed(request, rows, numbers);
    }

    filter_bank_answer filter_bank_designed(const filter_bank_request<double>& request, span<band_section<double>> rows,
                                            filter_bank_numbers& numbers) noexcept {
        return designed(request, rows, numbers);
    }

    float band_meter_coefficient(float frames) noexcept {
        return -std::expm1(-1.0f / frames);
    }

    double band_meter_coefficient(double frames) noexcept {
        return -std::expm1(-1.0 / frames);
    }

} // namespace detail


CATENAE_END_NAMESPACE
