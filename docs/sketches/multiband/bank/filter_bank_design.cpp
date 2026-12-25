// Copyright 2026 Timothy Place

/// @file filter_bank_design.cpp
/// @brief The filter bank's compiled designer, in `float` and in `double`, and the band meter's
/// coefficient.
///
/// Throwaway (docs/sketches/multiband). Each designer is in its own type throughout: the `float` one
/// calls the maths library in single precision and nothing in `double`, so a `float` bank designed
/// at run time on a core without a double-precision unit links no software double
/// (bank/README.md has the image that shows it). Built with contraction off, as the library's core
/// is.
///
/// A band is two numbers, `g0` and `d`, and its sections follow from the Butterworth low-pass
/// prototype's poles by the analogue low-pass to band-pass map `s -> (s^2 + 1) / (d s)` of the
/// frequency normalised to `g0`, and then the bilinear map (Oppenheim and Schafer, "Discrete-Time
/// Signal Processing", 7.2, has the prototype and the bilinear map; its table of transformations is
/// the digital filter's, in z, and is not this one): a prototype pole p gives the two roots r of
/// `s^2 - p d s + 1`, whose product is 1, each a second-order section of corner `g0 |r|` and damping
/// `-2 Re(r) / |r|`, its band node scaled by `d / |r|`; the real pole of an odd prototype gives the
/// one section of corner `g0` and damping `d`. The band's gain is then 1 at `g0` and one half, in
/// power, where the prototype's frequency is 1: at `g0 (sqrt(1 + d^2 / 4) -+ d / 2)`.
///
/// Read by its edges, a band whose upper edge would pass 0.49 of the rate
/// (`filter_bank_highest_edge`) has it held there, whichever band of the list it is, and its lower
/// edge where it was asked for: `g0` and `d` are then the held band's, and so are its delay and its
/// tail. Read by its centre nothing is held.
///
/// The latency is the group delay, which the bilinear map carries exactly: a section's at the
/// warped frequency w is `k (1 + x^2) / ((1 - x^2)^2 + k^2 x^2) / g`, x = w / g, times
/// `(1 + w^2) / 2`. Each band's is taken across its own pass band, at its centre, its two -3 dB
/// edges and 63 frequencies between them, evenly spaced by ratio (a Butterworth band-pass's delay
/// peaks between its centre and an edge, not at either); the nominal is the middle of the least and
/// the greatest over every band and the deviation half their spread.
///
/// The designer writes the caller's rows a band at a time, each band's only once that band is
/// accepted, and writes none where it is given no rows: that is how a spec is judged whole before
/// a table a bank may still view is touched (`filter_bank_design::from_spec(spec, table)`).
///
/// The tails are the sketch's stand-in for the library's recurrence over a cascade, which its
/// designer keeps private: a band's is the sum of its sections', each the tail
/// `catenae::svf_design` reports for a section of that corner and Q, and the bank's is the slowest
/// band's. The residue is an estimate: each section's own, as `svf_design` reports it, through the
/// sections after it at `m1 (4 / k + 2)` each.

#include <cmath>
#include <limits>

#include "catenae/svf_design.h"
#include "sketch/band_meter.h"
#include "sketch/filter_bank.h"

namespace sketch {
    namespace detail {

        namespace {

            template <typename R>
            constexpr R k_pi = static_cast<R>(3.141592653589793238462643383279502884);

            template <typename R>
            bool finite(R x) noexcept {
                return catenae::detail::svf_finite(x);
            }

            /// A band's two numbers: its centre through the tangent and its width over that.
            template <typename R>
            struct band_numbers {
                R g0; ///< the band's centre, warped
                R d;  ///< the band's width over its centre, warped: 1 / Q of the prototype
            };

            /// The band's two numbers from a centre and a Q, or false and why not.
            template <typename R>
            bool band_numbers_of(R centre, R q, band_fit fit, band_numbers<R>& out, catenae::status& why) noexcept {
                if (!finite(centre) || !finite(q) || !(centre > R{0}) || !(q > R{0})) {
                    why = catenae::status::invalid_argument;
                    return false;
                }
                why               = catenae::status::out_of_range;
                const R low_bound = catenae::svf_min_frequency<R>;
                if (fit == band_fit::centre) {
                    if (centre < low_bound || centre > catenae::svf_max_frequency<R>) {
                        return false;
                    }
                    out.g0 = g_of(centre);
                    out.d  = R{1} / q;
                    return true;
                }
                // The two edges whose geometric mean is the centre and whose difference is the centre
                // over Q: centre (sqrt(1 + h^2) -+ h), h = 1 / (2 Q), the lower by its reciprocal so
                // that a wide band's does not cancel.
                const R h     = R{1} / (q + q);
                const R root  = std::sqrt(R{1} + h * h);
                const R low   = centre / (root + h);
                const R asked = centre * (root + h);
                // An upper edge past 0.49 of the rate is held there, and the lower one stays where it was
                // asked for, so the band stands under the edge and is narrower than its Q. A band whose
                // centre is not below the held edge has nothing to hold it to.
                const R held = filter_bank_highest_edge<R>;
                static_assert(filter_bank_highest_edge<R> <= catenae::svf_max_frequency<R>,
                              "sketch: the held edge is a frequency the format has");
                if (!finite(low) || low < low_bound || !(centre < held)) {
                    return false;
                }
                const R high = asked < held ? asked : held;
                const R t1   = g_of(low);
                const R t2   = g_of(high);
                out.g0       = std::sqrt(t1 * t2);
                out.d        = (t2 - t1) / out.g0;
                return true;
            }

            /// A complex number, for the prototype's poles and the map's roots.
            template <typename R>
            struct cx {
                R re;
                R im;
            };

            /// The principal square root, the larger part first and the smaller by a quotient.
            template <typename R>
            cx<R> root_of(const cx<R>& z) noexcept {
                const R modulus = std::hypot(z.re, z.im);
                if (!(modulus > R{0})) {
                    return {R{0}, R{0}};
                }
                const R v = std::sqrt((modulus + std::fabs(z.re)) / R{2});
                if (z.re >= R{0}) {
                    return {v, z.im / (v + v)};
                }
                return {std::fabs(z.im) / (v + v), z.im < R{0} ? -v : v};
            }

            /// The Q of pair `i` of the Butterworth of `order`, 1 to 4, from a table in R made in
            /// a constant expression: the seam's `butterworth_q` casts its double table where it is
            /// called, which with an order known only at run time is a conversion from double on the
            /// target, software double where a float designer must link none.
            template <typename R>
            R pair_q(std::size_t order, std::size_t i) noexcept {
                static constexpr R table[5][2] = {{R{0}, R{0}},
                                                  {R{0}, R{0}},
                                                  {butterworth_q<R>(2, 0), R{0}},
                                                  {butterworth_q<R>(3, 0), R{0}},
                                                  {butterworth_q<R>(4, 0), butterworth_q<R>(4, 1)}};
                return table[order][i];
            }

            /// One section's five words from its corner over `g0`, its damping and its mix.
            template <typename R>
            bool section_of(R g, R k, R m1, band_section<R>& out) noexcept {
                if (!finite(g) || !finite(k) || !finite(m1) || !two_pole_accepted(g, k)) {
                    return false;
                }
                const pair<R> derived = two_pole_derived(g, k);
                out                   = {g, k, m1, derived[0], derived[1]};
                return true;
            }

            /// A band's sections from its two numbers: the real pole's first where the prototype's
            /// order is odd, then each pair's two, the pairs in ascending Q, the lower corner first.
            template <typename R>
            bool sections_of(const band_numbers<R>& band, std::size_t count, band_section<R>* out) noexcept {
                std::size_t at = 0;
                if (butterworth_has_real_pole(count)) {
                    if (!section_of(band.g0, band.d, band.d, out[at])) {
                        return false;
                    }
                    ++at;
                }
                for (std::size_t i = 0; i < butterworth_pairs(count); ++i) {
                    // The pole of pair i in the upper half plane, times d.
                    const R     half = R{1} / (R{2} * pair_q<R>(count, i));
                    const cx<R> a    = {-band.d * half, band.d * std::sqrt(R{1} - half * half)};
                    // The roots of s^2 - a s + 1: the larger by the sum that does not cancel, the
                    // smaller its reciprocal.
                    cx<R> s = root_of(cx<R>{a.re * a.re - a.im * a.im - R{4}, R{2} * a.re * a.im});
                    if (a.re * s.re + a.im * s.im < R{0}) {
                        s = {-s.re, -s.im};
                    }
                    const cx<R> upper   = {(a.re + s.re) / R{2}, (a.im + s.im) / R{2}};
                    const R     squared = upper.re * upper.re + upper.im * upper.im;
                    const R     radius  = std::sqrt(squared);
                    // The upper root's section, and the lower's: 1 / upper has the radius 1 / radius
                    // and the same angle from the real axis, so the same damping.
                    const R k = -R{2} * upper.re / radius;
                    if (!section_of(band.g0 / radius, k, band.d * radius, out[at])
                        || !section_of(band.g0 * radius, k, band.d / radius, out[at + 1])) {
                        return false;
                    }
                    at += 2;
                }
                return true;
            }

            /// A band's group delay at the warped frequency `w`, in frames.
            template <typename R>
            R delay_at(const band_section<R>* sections, std::size_t count, R w) noexcept {
                R sum = R{0};
                for (std::size_t s = 0; s < count; ++s) {
                    const R g    = sections[s].g;
                    const R k    = sections[s].k;
                    const R x    = w / g;
                    const R away = R{1} - x * x;
                    sum += k * (R{1} + x * x) / (away * away + k * k * x * x) / g;
                }
                return sum * (R{1} + w * w) / R{2};
            }

            /// A count of frames in 32 bits, the largest where it does not fit.
            std::uint32_t held(std::size_t frames) noexcept {
                const std::uint32_t most = std::numeric_limits<std::uint32_t>::max();
                return frames >= most ? most : static_cast<std::uint32_t>(frames);
            }

            /// The sum of two such counts, the largest where it does not fit.
            std::uint32_t sum(std::uint32_t a, std::uint32_t b) noexcept {
                const std::uint32_t most = std::numeric_limits<std::uint32_t>::max();
                return a > most - b ? most : a + b;
            }

            /// What a band's tails and residue are taken as.
            template <typename R>
            struct band_tails {
                std::uint32_t exact;     ///< the sum of its sections' exact tails
                std::uint32_t practical; ///< the sum of their practical tails
                R             units;     ///< float alone: the residue over float's smallest normal
            };

            /// A band's tails from its sections, each as `svf_design` reports a section of its corner
            /// and Q, or false where the library's designer refuses one.
            template <typename R>
            bool tails_of(const band_section<R>* sections, std::size_t count, band_tails<R>& out) noexcept {
                out = {0, 0, R{0}};
                for (std::size_t s = 0; s < count; ++s) {
                    R frequency = std::atan(sections[s].g) / k_pi<R>;
                    frequency   = frequency < catenae::svf_min_frequency<R> ? catenae::svf_min_frequency<R> : frequency;
                    frequency   = frequency > catenae::svf_max_frequency<R> ? catenae::svf_max_frequency<R> : frequency;
                    R q         = R{1} / sections[s].k;
                    q           = q > R{100} ? R{100} : q;
                    q           = q < static_cast<R>(0.0625) ? static_cast<R>(0.0625) : q;
                    catenae::svf_spec<R> spec{};
                    spec.response  = catenae::svf_response::bandpass;
                    spec.frequency = frequency;
                    spec.q         = q;
                    const catenae::expected<catenae::svf_design<R, 1>, catenae::status> one =
                        catenae::svf_design<R, 1>::from_spec(spec);
                    if (!one) {
                        return false;
                    }
                    out.exact     = sum(out.exact, held(one->tail_frames()));
                    out.practical = sum(out.practical, held(one->practical_tail_frames()));
                    if constexpr (std::is_same<R, float>::value) {
                        // In units of float's smallest normal value, so that nothing here is
                        // subnormal on a thread that flushes to zero.
                        const R own  = one->flush_residue() / std::numeric_limits<float>::min();
                        const R gain = R{4} / sections[s].k + R{2};
                        out.units    = std::fabs(sections[s].m1) * (out.units * gain + own);
                    }
                }
                return true;
            }

            /// The most sections a band has.
            constexpr std::size_t k_most_sections = 4;

            /// The frequencies a band's delay is taken at between its two edges, the edges and the
            /// centre apart: 63, a 64th of the edges' ratio apart.
            constexpr std::size_t k_delay_steps = 64;

            /// The designer. `sections` is the caller's rows, or null to judge the spec and state its
            /// numbers and write nothing; a band's rows are written only once the band is accepted.
            template <typename R>
            bank_outcome designed(const bank_request<R>& request, band_section<R>* sections,
                                  filter_bank_numbers& numbers) noexcept {
                R             least     = std::numeric_limits<R>::max();
                R             greatest  = R{0};
                std::uint32_t exact     = 0;
                std::uint32_t practical = 0;
                R             units     = R{0};
                for (std::size_t b = 0; b < request.bands; ++b) {
                    band_numbers<R> band{};
                    catenae::status why = catenae::status::out_of_range;
                    if (!band_numbers_of(request.centre[b], request.q[b], request.fit, band, why)) {
                        return {false, why, b};
                    }
                    band_section<R> rows[k_most_sections] = {};
                    if (!finite(band.g0) || !finite(band.d) || !(band.d > R{0})
                        || !sections_of(band, request.sections, rows)) {
                        return {false, catenae::status::out_of_range, b};
                    }
                    const auto see = [&](R w) {
                        const R delay = delay_at(rows, request.sections, w);
                        least         = delay < least ? delay : least;
                        greatest      = delay > greatest ? delay : greatest;
                    };
                    // The band's delay at its centre and at its two edges,
                    const R half  = band.d / R{2};
                    const R reach = std::sqrt(R{1} + half * half) + half;
                    for (const R w : {band.g0, band.g0 / reach, band.g0 * reach}) {
                        see(w);
                    }
                    // and between the edges, a 64th of their ratio apart: the ratio's 64th root is
                    // five square roots of `reach`, whose square the ratio is.
                    R ratio = reach;
                    for (int i = 0; i < 5; ++i) {
                        ratio = std::sqrt(ratio);
                    }
                    R w = band.g0 / reach;
                    for (std::size_t i = 1; i < k_delay_steps; ++i) {
                        w *= ratio;
                        see(w);
                    }
                    band_tails<R> tails{};
                    if (!tails_of(rows, request.sections, tails)) {
                        return {false, catenae::status::out_of_range, b};
                    }
                    exact     = tails.exact > exact ? tails.exact : exact;
                    practical = tails.practical > practical ? tails.practical : practical;
                    units     = tails.units > units ? tails.units : units;
                    if (sections != nullptr) {
                        for (std::size_t s = 0; s < request.sections; ++s) {
                            sections[b * request.sections + s] = rows[s];
                        }
                    }
                }
                numbers.nominal_latency       = static_cast<float>((least + greatest) / R{2});
                numbers.latency_deviation     = static_cast<float>((greatest - least) / R{2});
                numbers.tail_frames           = exact;
                numbers.practical_tail_frames = practical;
                if constexpr (std::is_same<R, float>::value) {
                    numbers.flush_residue = units * std::numeric_limits<float>::min();
                }
                else {
                    // A double section's residue is below what a float holds, and the sections after
                    // it do not raise it there: float's smallest positive value, as the library
                    // states one, assigned and not computed.
                    numbers.flush_residue = std::numeric_limits<float>::denorm_min();
                }
                if (!bank_numbers_accepted(numbers)) {
                    return {false, catenae::status::out_of_range, 0};
                }
                return {true, catenae::status::out_of_range, request.bands};
            }

        } // namespace


        bank_outcome bank_designed(const bank_request<float>& request, band_section<float>* sections,
                                   filter_bank_numbers& numbers) noexcept {
            return designed(request, sections, numbers);
        }


        bank_outcome bank_designed(const bank_request<double>& request, band_section<double>* sections,
                                   filter_bank_numbers& numbers) noexcept {
            return designed(request, sections, numbers);
        }


        float meter_coefficient(float frames) noexcept {
            return -std::expm1(-1.0f / frames);
        }


        double meter_coefficient(double frames) noexcept {
            return -std::expm1(-1.0 / frames);
        }

    } // namespace detail
} // namespace sketch
