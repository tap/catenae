/// @file svf_design.cpp
/// @brief The state-variable filter's designer, in float and in double: the rows of a spec, and
/// the latency, the tails and the residue of the words a stage holds.
//
// Copyright 2026 Timothy Place
//
// The filter and its mixes are Simper's ("Solving the continuous SVF equations using trapezoidal
// integration and equivalent currents", Cytomic, 2013). The tangent and the Butterworth Qs are
// src/svf_design_parts.h's, which every designer of these sections shares. How a resonance is spread
// over two to four sections and the morph's walk are TapTools' choices, carried as ideas
// (NOTICE.md).
//
// Everything is in the type R the stage's words are in, each constant written in R: the float
// designer calls `tan`, `atan`, `exp`, `sqrt`, `log` and `log1p` in single precision and nothing
// else of the maths library, so an image that links it links no software double. The latency is
// of the words a stage holds, read in R by the scan every designer shares (latency_scan.h): for
// a cascade at one corner under a hundred and fifty points, each read as it is met and none kept;
// a fixed-point design's is read in float from its integers. The tails are a recurrence of at most
// 64 passes. A controlled design repeats a design's work at each of its range's points, fewer than
// three hundred, each made as it is met and only the largest of each number kept.

#include "catenae/svf_design.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <type_traits>

#include "catenae/compiler.h"
#include "catenae/detail/stated_bound.h"
#include "catenae/detail/svf_kernel.h"
#include "catenae/expected.h"
#include "catenae/latency_band.h"
#include "catenae/span.h"
#include "catenae/stage_traits.h"
#include "catenae/svf_controlled_design.h"
#include "latency_scan.h"
#include "rows_scan.h"
#include "svf_design_parts.h"

CATENAE_BEGIN_NAMESPACE


namespace detail {

    namespace {

        template <typename R>
        constexpr R k_root_two = static_cast<R>(1.4142135623730951);
        template <typename R>
        constexpr R k_ln10_over_40 = static_cast<R>(0.057564627324851146);

        /// The sharpest order a cascade here has: two poles a section, of four.
        constexpr std::size_t k_orders = 8;

        /// The Butterworth Qs of the orders 2 to 8, each order's sharpest last, those of order N from
        /// (N - 1)^2 / 4 on. A copy of this file's own: the shared table goes on to order 16.
        template <typename R>
        constexpr std::array<R, k_orders * k_orders / 4> q_of_orders() noexcept {
            std::array<R, k_orders * k_orders / 4> q{};
            for (std::size_t i = 0; i < q.size(); ++i) {
                q[i] = k_butterworth_q<R>[i];
            }
            return q;
        }

        template <typename R>
        constexpr std::array<R, k_orders * k_orders / 4> k_q_of_order = q_of_orders<R>();

        /// Whether the response reads its gain, which only one section can have.
        constexpr bool has_gain(svf_response r) noexcept {
            return r == svf_response::bell || r == svf_response::low_shelf || r == svf_response::high_shelf;
        }

        /// Whether the deviation is read at every point: a response with no stopband.
        constexpr bool passes_everywhere(svf_response r) noexcept {
            return r == svf_response::allpass || has_gain(r);
        }

        /// A section's row from the corner's `g`, its `k` and the gain's A and its root.
        template <typename R>
        svf_row<R> row_of(const svf_request<R>& request, R g, R k, R a, R root_a) noexcept {
            constexpr R zero{0};
            constexpr R one{1};
            constexpr R two{2};
            switch (request.response) {
            case svf_response::lowpass:
                return {g, k, zero, zero, one};
            case svf_response::highpass:
                return {g, k, one, -k, -one};
            case svf_response::bandpass:
                return {g, k, zero, one, zero};
            case svf_response::notch:
                return {g, k, one, -k, zero};
            case svf_response::allpass:
                return {g, k, one, -two * k, zero};
            case svf_response::peak:
                return {g, k, one, -k, -two};
            case svf_response::bell: {
                const R kb = k / a;
                return {g, kb, one, kb * (a * a - one), zero};
            }
            case svf_response::low_shelf:
                return {g / root_a, k, one, k * (a - one), a * a - one};
            case svf_response::high_shelf: {
                const R m0 = a * a;
                return {g * root_a, k, m0, k * (one - a) * a, one - m0};
            }
            case svf_response::morph:
                break;
            }
            // The morph: five stops a quarter apart, and between two neighbours their blend.
            const std::array<std::array<R, 3>, 5> stop = {
                {{zero, zero, one}, {zero, one, zero}, {one, -k, -one}, {one, -k, zero}, {zero, zero, one}}};
            const R           p = request.position * static_cast<R>(4);
            const std::size_t i =
                p < R{1} ? std::size_t{0} : (p < R{2} ? std::size_t{1} : (p < R{3} ? std::size_t{2} : std::size_t{3}));
            const R t = p - static_cast<R>(i);
            return {g, k, stop[i][0] + t * (stop[i + 1][0] - stop[i][0]),
                    stop[i][1] + t * (stop[i + 1][1] - stop[i][1]), stop[i][2] + t * (stop[i + 1][2] - stop[i][2])};
        }

        // --- Latency: of the words a stage holds, by the designers' one scan ---------------------
        //
        // The functions marked CATENAE_NOINLINE here and below are kept out of line for their
        // callers' frames: where double is computed in software (the Cortex-M33) or instrumented
        // (TSan on arm64), their copies inlined took a caller past the 512 bytes a frame may take.

        /// Where a response's nominal latency is read.
        enum class reference : std::uint8_t { dc, corner, nyquist };

        template <typename R>
        reference reference_of(const svf_request<R>& request) noexcept {
            if (request.response == svf_response::highpass) {
                return reference::nyquist;
            }
            if (request.response == svf_response::bandpass
                || (request.response == svf_response::morph && request.position <= static_cast<R>(0.5))) {
                return reference::corner;
            }
            return reference::dc;
        }

        /// `{nominal, deviation}` in frames, of the words a stage holds, a row and its derived pair
        /// a section, read in R: the group delay at the response's reference, and its largest
        /// departure over the band, or everywhere for a response with no stopband.
        template <typename R, typename W>
        CATENAE_NOINLINE stage_latency latency_of(const svf_request<R>& request, span<const svf_row<W>> rows,
                                                  span<const svf_pair<W>> derived) noexcept {
            std::array<s_section<R>, 4> held;
            for (std::size_t s = 0; s < rows.size(); ++s) {
                held[s] = detail::section_of_svf<R, W>(rows[s], derived[s]);
            }
            const reference at = reference_of(request);
            const R         f =
                at == reference::nyquist ? static_cast<R>(0.5) : (at == reference::corner ? request.frequency : R{0});
            return detail::scanned_latency<4, R>(span<const s_section<R>>(held.data(), rows.size()),
                                                 detail::response_point_of(f), passes_everywhere(request.response));
        }

        // --- Tails: from the words a stage holds ------------------------------------------------

        /// What the tails and the residue take from a section's words.
        template <typename R>
        struct section_numbers {
            R decay; ///< nepers a frame, of the slower pole
            R rho;   ///< exp(-decay)
            R away;  ///< 1 - rho, with no subtraction
            R kappa; ///< the condition of the transition's eigenvectors
            R b;     ///< what a frame of input adds to the states, its norm
            R c;     ///< what the states give the output, its norm
            R d;     ///< what the input gives the output
        };

        /// Those numbers for words that are damped, whose `1 - a1 - g a2` is `h`, exactly as the
        /// words hold it. With q = g a2 the transition's trace is 2 (a1 - q) and its determinant
        /// 1 - 2 h, so its poles are a1 - q +- sqrt(h^2 - 4 a1 q): complex where that is negative,
        /// of radius sqrt(1 - 2 h); else real, 1 less the upper being 2 q (1 + 2 a1 / (h + r)) and
        /// 1 plus the lower 2 a1 (1 + 2 q / (h + r)), each a sum of positive terms. Nothing here
        /// subtracts nearly equal numbers, and nothing passes through a pole radius.
        template <typename R>
        CATENAE_NOINLINE section_numbers<R> numbers_of(const svf_row<R>& row, const svf_pair<R>& derived,
                                                       R h) noexcept {
            const R g    = row[0];
            const R k    = row[1];
            const R a1   = derived[0];
            const R a2   = derived[1];
            const R q    = g * a2;
            const R disc = h * h - static_cast<R>(4) * a1 * q;
            R       away = R{0};
            R       decay{};
            if (disc < R{0}) {
                const R taken = smaller(R{2} * h, k_margin_cap<R>);
                decay         = -std::log1p(-taken) / R{2};
                away          = taken / (R{1} + std::sqrt(R{1} - taken));
            }
            else {
                const R r      = std::sqrt(disc);
                const R margin = R{2} * smaller(q * (R{1} + R{2} * a1 / (h + r)), a1 * (R{1} + R{2} * q / (h + r)));
                away           = smaller(margin, k_margin_cap<R>);
                decay          = -std::log1p(-away);
            }
            const R gap   = magnitude(R{2} - k);
            const R kappa = gap > static_cast<R>(1e-6) ? std::sqrt((R{2} + k) / gap) : k_kappa_cap<R>;
            const R ga2   = g * a2;
            const R c1    = row[3] * a1 + row[4] * g * a1;
            const R c2    = -row[3] * a2 + row[4] * (R{1} - ga2);
            return {decay,
                    std::exp(-decay),
                    away,
                    kappa,
                    R{2} * a2 * std::sqrt(R{1} + g * g),
                    std::sqrt(c1 * c1 + c2 * c2),
                    magnitude(row[2] + row[3] * a2 + row[4] * ga2)};
        }

        /// The logarithm of the most the cascade's states can be, in units of the slowest
        /// section's decay over n frames, from a start of norm 1: each section's own, and what
        /// the sections before it feed it.
        template <typename R>
        R growth(span<const section_numbers<R>> sections, R n) noexcept {
            R drive  = R{0};
            R radius = R{0};
            R worst  = R{0};
            for (const section_numbers<R>& s : sections) {
                const R kap  = smaller(s.kappa, (R{1} + k_root_two<R> * n) / s.rho);
                const R top  = larger(s.rho, radius);
                const R gap  = magnitude(s.rho - radius);
                const R conv = (gap * n <= top ? n : top / gap) / top;
                const R mine = kap * (R{1} + s.b * drive * conv);
                drive        = s.c * mine + s.d * drive;
                radius       = top;
                worst        = larger(worst, mine);
            }
            return std::log(worst);
        }

        /// The frames in which every state falls by exp(-nepers), a bound: a recurrence from the
        /// slowest decay alone, a part in 1,024 more and two frames a section, which are the
        /// deadbeat design's; `size_t`'s largest where it does not fit.
        template <typename R>
        std::size_t tail_for(span<const section_numbers<R>> sections, R nepers) noexcept {
            R slowest = sections[0].decay;
            for (const section_numbers<R>& s : sections) {
                slowest = smaller(slowest, s.decay);
            }
            const R need = nepers + k_half_ln_two<R>;
            R       n    = need / slowest;
            for (int pass = 0; pass < k_tail_passes; ++pass) {
                const R    after   = (need + growth(sections, n)) / slowest;
                const bool settled = after - n < static_cast<R>(0.5);
                n                  = after;
                if (settled) {
                    break;
                }
            }
            const R           scaled = n * static_cast<R>(1.0009765625);
            const std::size_t most   = std::numeric_limits<std::size_t>::max();
            if (!(scaled < static_cast<R>(most - 16))) {
                return most;
            }
            auto whole = static_cast<std::size_t>(scaled);
            if (static_cast<R>(whole) < scaled) {
                ++whole;
            }
            return whole + 2 * sections.size();
        }

        /// One section's numbers, into `n`, and what its output can be held at under flush-to-zero,
        /// in units of the smallest normal value, from what its input can be, `feed`; `least` takes
        /// the least of the sections' levels. Out of line, so that the caller's frame holds the
        /// sections' numbers and not this arithmetic as well.
        template <typename R>
        CATENAE_NOINLINE R section_held(const svf_row<R>& row, const svf_pair<R>& derived, section_numbers<R>& n,
                                        R feed, R& least) noexcept {
            n             = numbers_of(row, derived, svf_half_damping(row[0], derived[0], derived[1]));
            const R g     = row[0];
            const R total = smaller(n.kappa / n.away, R{1} / (n.rho * n.away) + k_root_two<R> / (n.away * n.away));
            const R ic2   = static_cast<R>(6) * g + static_cast<R>(5);
            const R level = total * std::sqrt(static_cast<R>(49) + ic2 * ic2);
            const R state = R{2} * level + total * n.b * feed;
            const R v1    = (derived[0] + derived[1]) * state + derived[1] * feed + static_cast<R>(3);
            const R v2    = state + g * v1 + R{2};
            least         = smaller(least, level);
            return magnitude(row[2]) * feed + magnitude(row[3]) * v1 + magnitude(row[4]) * v2 + static_cast<R>(5);
        }


        /// The tails and the residue of the words. Under flush-to-zero a result below the
        /// smallest normal value, t, becomes 0: a frame is then the exact frame with something
        /// added to each state, at most 7 t to ic1 and (6 g + 5) t to ic2, and the kernel being
        /// linear, what the states can be held at is what those sum to through the filter, the
        /// sum of the norms of the transition's powers being at most kappa / (1 - rho), or
        /// 1 / (rho (1 - rho)) + sqrt(2) / (1 - rho)^2 where kappa is large. The exact tail is
        /// the frames for anything R holds to fall to the least of the sections' levels; the
        /// residue what the last section's output can then be, a float, and float's smallest
        /// positive value where it is below what a float holds.
        template <typename R>
        CATENAE_NOINLINE void tails_of(span<const svf_row<R>> rows, span<const svf_pair<R>> derived,
                                       svf_numbers& numbers) noexcept {
            std::array<section_numbers<R>, 4> all{};
            R                                 least = std::numeric_limits<R>::max();
            R                                 feed  = R{0};
            for (std::size_t s = 0; s < rows.size(); ++s) {
                feed = section_held(rows[s], derived[s], all[s], feed, least);
            }
            const span<const section_numbers<R>> sections(all.data(), rows.size());
            numbers.tail_frames           = tail_for(sections, k_range_nepers<R> - std::log(least));
            numbers.practical_tail_frames = tail_for(sections, k_practical_nepers<R>);
            const R held                  = feed * std::numeric_limits<R>::min();
            numbers.flush_residue         = held < static_cast<R>(std::numeric_limits<float>::min())
                                                ? std::numeric_limits<float>::denorm_min()
                                                : static_cast<float>(held);
        }

        /// The sections `request`'s filter is made of, of `count`: every one where its order is the
        /// type's own, else as many as the order needs, the rest passing their input.
        template <typename R>
        constexpr std::size_t active_of(const svf_request<R>& request, std::size_t count) noexcept {
            return request.order == 0 ? count : (static_cast<std::size_t>(request.order) + 1) / 2;
        }

        /// Whether the spec's `q` is the section's: one section, and no order asked for.
        template <typename R>
        constexpr bool reads_q(const svf_request<R>& request, std::size_t count) noexcept {
            return count == 1 && request.order == 0;
        }

        /// Whether a number the response reads is not finite, or a single section's Q is not
        /// positive.
        template <typename R>
        bool any_not_finite(const svf_request<R>& request, bool one, bool morph, bool gained) noexcept {
            return !svf_finite(request.frequency) || (one && (!svf_finite(request.q) || !(request.q > R{0})))
                   || (!one && !svf_finite(request.resonance)) || (morph && !svf_finite(request.position))
                   || (gained && !svf_finite(request.gain_db));
        }

        /// Whether a number the response reads is outside the range the spec supports, or the order is
        /// above that of `count` sections.
        template <typename R>
        bool any_out_of_range(const svf_request<R>& request, std::size_t count, bool one, bool morph,
                              bool gained) noexcept {
            return request.frequency < request.min_frequency || request.frequency > request.max_frequency
                   || request.order > 2 * count
                   || (one && (request.q < static_cast<R>(0.0625) || request.q > static_cast<R>(100)))
                   || (!one && (request.resonance < R{0} || request.resonance > R{1}))
                   || (morph && (request.position < R{0} || request.position > R{1}))
                   || (gained && (request.gain_db < static_cast<R>(-24) || request.gain_db > static_cast<R>(24)))
                   || request.ramp_frames > k_svf_max_ramp_frames;
        }

        /// Section `s`'s row, of `count`. Two poles at the corner, one under a zero, are an odd
        /// order's first section, and its pairs follow, the sharpest last; a section an order does not
        /// need passes its input, its two states following it.
        template <typename R>
        svf_row<R> row_at(const svf_request<R>& request, std::size_t s, std::size_t count, R g, R a,
                          R root_a) noexcept {
            constexpr R zero{0};
            constexpr R one{1};
            constexpr R two{2};
            if (reads_q(request, count)) {
                return row_of(request, g, one / request.q, a, root_a);
            }
            const std::size_t order = request.order == 0 ? 2 * count : static_cast<std::size_t>(request.order);
            const std::size_t first = order % 2;
            const std::size_t pairs = order / 2;
            if (s < first) {
                return request.response == svf_response::highpass ? svf_row<R>{g, two, one, -one, -one}
                                                                  : svf_row<R>{g, two, zero, one, one};
            }
            const std::size_t pair = s - first;
            if (pair >= pairs) {
                return {g, two, one, zero, zero};
            }
            R k = one / k_q_of_order<R>[((order - 1) * (order - 1)) / 4 + pair];
            if (pair + 1 == pairs) {
                k = larger(k * (one - request.resonance), k_svf_k_low<R>);
            }
            return row_of(request, g, k, a, root_a);
        }

        /// Section `s` of `count`: its row and its derived pair made, false where a word is not
        /// finite or outside the range the kernel is proven over, or the section is not damped.
        template <typename R>
        bool section_of(const svf_request<R>& request, std::size_t s, std::size_t count, R g, R a, R root_a,
                        svf_row<R>& row, svf_pair<R>& pair) noexcept {
            const svf_row<R> made = row_at(request, s, count, g, a, root_a);
            bool             ok   = made[0] >= request.g_low && made[0] <= request.g_high
                      && made[1] >= k_svf_k_low<R> && made[1] <= k_svf_k_high<R>;
            for (const R word : made) {
                ok = ok && svf_finite(word);
            }
            if (!ok) {
                return false;
            }
            row  = made;
            pair = svf_derived(made[0], made[1]);
            return svf_damped(made[0], made[1], pair[0], pair[1]);
        }

        /// The design: the spec refused or its rows made, their words checked, and the numbers
        /// of those words; without `latent`, its latency left at 0 for a caller that reads the
        /// latency of other words, a fixed-point design's.
        template <typename R>
        expected<svf_numbers, status> designed(const svf_request<R>& request, span<svf_row<R>> rows,
                                               span<svf_pair<R>> derived, bool latent) noexcept {
            const std::size_t count = rows.size();
            const bool        one   = reads_q(request, count);
            const bool cuts   = request.response == svf_response::lowpass || request.response == svf_response::highpass;
            const bool gained = has_gain(request.response);
            const bool morph  = request.response == svf_response::morph;
            if (static_cast<unsigned>(request.response) > static_cast<unsigned>(svf_response::morph)) {
                return unexpected(status::invalid_argument); // a value that names no response
            }
            if ((gained && !one) || (request.order != 0 && !cuts)) {
                return unexpected(status::unsupported);
            }
            if (any_not_finite(request, one, morph, gained)) {
                return unexpected(status::invalid_argument);
            }
            if (any_out_of_range(request, count, one, morph, gained)) {
                return unexpected(status::out_of_range);
            }
            const R g      = g_of(request.frequency);
            const R a      = gained ? std::exp(request.gain_db * k_ln10_over_40<R>) : R{1};
            const R root_a = gained ? std::sqrt(a) : R{1};
            for (std::size_t s = 0; s < count; ++s) {
                if (!section_of(request, s, count, g, a, root_a, rows[s], derived[s])) {
                    return unexpected(status::out_of_range);
                }
            }
            // The numbers are of the sections the filter is made of: those that pass their input add to none.
            const std::size_t             active = active_of(request, count);
            const span<const svf_row<R>>  made(rows.data(), active);
            const span<const svf_pair<R>> pairs(derived.data(), active);
            const stage_latency latency = latent ? latency_of<R, R>(request, made, pairs) : stage_latency{0.0f, 0.0f};
            svf_numbers         numbers = {latency.nominal, latency.deviation, 0, 0, 0.0f};
            tails_of(made, pairs, numbers);
            if (!svf_finite(numbers.nominal_latency) || !svf_finite(numbers.latency_deviation)
                || !svf_finite(numbers.flush_residue)) {
                return unexpected(status::out_of_range);
            }
            return numbers;
        }

        // --- Fixed point: the words, their tails and their count --------------------------------
        //
        // A fixed-point design is the float one rounded to the words, in float: the words'
        // damping is taken from the integers exactly, and the forms of the tails then run in
        // float from it, with the two roundings of a frame where a float frame has its flushes.
        // Its latency is the words' own, read in float from the integers.

        /// The float design, with its latency or without. Out of line, so that `designed<float>`
        /// has this one caller and is taken into it, as a float image has it.
        CATENAE_NOINLINE expected<svf_numbers, status> float_designed(const svf_request<float>& request,
                                                                      span<svf_row<float>>      rows,
                                                                      span<svf_pair<float>>     derived,
                                                                      bool                      latent) noexcept {
            return designed<float>(request, rows, derived, latent);
        }

        /// The frames the count adds before it carries a partial sum into its total, so that no
        /// sum of millions of terms is made one term at a time.
        constexpr std::size_t k_count_block = 4096;

        /// 2^-100: below it the count takes a state as 0.
        constexpr float k_count_floor = 7.88860905e-31f;

        /// A float row's words, each rounded to Q5.26, where `whole` m2 then 1 less m0, so that a
        /// high shelf's gain at DC is 1 in the words; false where a word's magnitude is 32 or more,
        /// or `g` or `k` rounds to 0. A mix the formulas make 0, 1, -1 or -2 is exact, and one
        /// they make `-k` is the negation of `k`'s word, a tie being rounded to the even integer
        /// either way.
        bool words_of(bool whole, const svf_row<float>& row, svf_row<std::int32_t>& words) noexcept {
            constexpr std::int64_t      most = std::numeric_limits<std::int32_t>::max();
            std::array<std::int64_t, 5> w{};
            for (std::size_t j = 0; j < 5; ++j) {
                if (!(magnitude(row[j]) < 32.0f)) {
                    return false;
                }
                w[j] = nearest<std::int64_t>(row[j] * 67108864.0f);
            }
            if (whole) {
                w[4] = std::int64_t{k_svf_row_one} - w[2];
            }
            for (std::size_t j = 0; j < 5; ++j) {
                if (w[j] > most || w[j] < -most) {
                    return false;
                }
                words[j] = static_cast<std::int32_t>(w[j]);
            }
            return words[0] > 0 && words[1] > 0;
        }

        /// The words as numbers, a1 and a2 among them, and their `1 - a1 - g a2` from the
        /// integers, exactly in 56 fraction bits and then rounded once to a float.
        struct fixed_section {
            svf_row<float>  row;
            svf_pair<float> pair;
            float           h;
        };

        fixed_section as_numbers(const svf_row<std::int32_t>& words, const svf_pair<std::int32_t>& pair) noexcept {
            fixed_section out{};
            for (std::size_t j = 0; j < 5; ++j) {
                out.row[j] = static_cast<float>(words[j]) * k_row_lsb;
            }
            out.pair[0] = static_cast<float>(pair[0]) * k_pair_lsb;
            out.pair[1] = static_cast<float>(pair[1]) * k_pair_lsb;
            out.h       = half_damping_of(words[0], pair[0], pair[1]);
            return out;
        }

        /// The sum of the magnitudes of the output's response over `frames` frames to 1 added at
        /// frame 0 to one node of section `from`, through it and the sections after it, run in
        /// float from the words: `node` 0 its input, which is a joint's, 1 its `v1` and 2 its `v2`.
        float response_sum(span<const fixed_section> words, std::size_t from, int node, std::size_t frames) noexcept {
            std::array<svf_pair<float>, 4> ic{};
            float                          total = 0.0f;
            float                          block = 0.0f;
            for (std::size_t n = 0; n < frames; ++n) {
                const float hit = n == 0 ? 1.0f : 0.0f;
                float       v0  = node == 0 ? hit : 0.0f;
                for (std::size_t s = from; s < words.size(); ++s) {
                    const fixed_section& w  = words[s];
                    svf_pair<float>&     st = ic[s];
                    const bool           at = s == from;
                    const float          v3 = v0 - st[1];
                    const float          v1 = w.pair[0] * st[0] + w.pair[1] * v3 + (at && node == 1 ? hit : 0.0f);
                    const float          v2 = st[1] + w.row[0] * v1 + (at && node == 2 ? hit : 0.0f);
                    st[0]                   = 2.0f * v1 - st[0];
                    st[1]                   = 2.0f * v2 - st[1];
                    v0                      = w.row[2] * v0 + w.row[3] * v1 + w.row[4] * v2;
                    // As in the count: a state below 2^-100 is 0, so that no subnormal is computed.
                    st[0] = magnitude(st[0]) < k_count_floor ? 0.0f : st[0];
                    st[1] = magnitude(st[1]) < k_count_floor ? 0.0f : st[1];
                }
                block += magnitude(v0);
                if ((n + 1) % k_count_block == 0) {
                    total += block;
                    block = 0.0f;
                }
            }
            return total + block;
        }

        /// The tails of fixed words: the exact tail the frames in which every state falls from its
        /// limit, 180/256 of its word, to a 1,024th of the sample's last bit; the practical tail
        /// the frames to 120 dB.
        CATENAE_NOINLINE void fixed_tails_of(span<const fixed_section> words, const svf_fixed_format& format,
                                             svf_numbers& numbers) noexcept {
            std::array<section_numbers<float>, 4> all{};
            for (std::size_t s = 0; s < words.size(); ++s) {
                all[s] = numbers_of(words[s].row, words[s].pair, words[s].h);
            }
            const span<const section_numbers<float>> sections(all.data(), words.size());
            // From 180 2^(word - 8) of a state's last bit to 2^(below - 10) of it, the word's bits
            // being below + headroom + storage - 1: ln 180 + (headroom + storage + 1) ln 2.
            const auto doublings          = static_cast<float>(format.headroom + format.storage + 1);
            numbers.tail_frames           = tail_for(sections, k_ln_180 + doublings * (2.0f * k_half_ln_two<float>));
            numbers.practical_tail_frames = tail_for(sections, k_practical_nepers<float>);
        }

        /// The residue of fixed words after the exact tail, in the format's units: the most the
        /// output's integer can then be, 0 where that is 0. The output is bounded by the kernel's
        /// roundings, each section's `v1` and `g v1` and each joint off by at most half a state's
        /// last bit, each run to the output through the sections after it over `frames` frames, a
        /// part in 1,024 more; and by what the states can still hold, a 1,024th of the sample's
        /// last bit each, through each section's `c` and `d`.
        CATENAE_NOINLINE float fixed_residue_of(span<const fixed_section> words, const svf_fixed_format& format,
                                                std::size_t frames) noexcept {
            float rounding = 0.0f;
            for (std::size_t from = 0; from < words.size(); ++from) {
                for (int node = from == 0 ? 1 : 0; node < 3; ++node) {
                    rounding += 0.5f * response_sum(words, from, node, frames);
                }
            }
            // Powers of two, each exact in a float: a 1,024th of the sample's last bit in a state's,
            // a state's last bit in the sample's, and the sample's in the format's units.
            const float level = static_cast<float>(std::uint64_t{1} << static_cast<unsigned>(format.below - 10));
            const float below = 1.0f / static_cast<float>(std::uint64_t{1} << static_cast<unsigned>(format.below));
            const float unit  = 1.0f / static_cast<float>(std::uint64_t{1} << static_cast<unsigned>(format.fraction));
            float       left  = 0.0f;
            for (const fixed_section& w : words) {
                const section_numbers<float> n = numbers_of(w.row, w.pair, w.h);
                left                           = n.c * k_root_two<float> * level + n.d * left;
            }
            return std::floor((rounding * 1.0009765625f + left) * below + 0.5f) * unit;
        }

        /// The count's running state: each section's two states, and the sums of the magnitudes
        /// of its two states and of what it hands on, the partial sums and the totals.
        struct count_sums {
            std::array<svf_pair<float>, 4>      ic;
            std::array<std::array<float, 3>, 4> block;
            std::array<std::array<float, 3>, 4> total;
        };

        /// One frame of the impulse response through each section, from `v0`, its magnitudes added
        /// to the partial sums.
        inline void count_frame(span<const fixed_section> words, float v0, count_sums& sums) noexcept {
            for (std::size_t s = 0; s < words.size(); ++s) {
                const fixed_section& w  = words[s];
                svf_pair<float>&     ic = sums.ic[s];
                const float          v3 = v0 - ic[1];
                const float          v1 = w.pair[0] * ic[0] + w.pair[1] * v3;
                const float          v2 = ic[1] + w.row[0] * v1;
                ic[0]                   = 2.0f * v1 - ic[0];
                ic[1]                   = 2.0f * v2 - ic[1];
                v0                      = w.row[2] * v0 + w.row[3] * v1 + w.row[4] * v2;
                // A state that has fallen below 2^-100 adds nothing a sum can hold: it is zero
                // here, so that a thread that does not flush to zero computes no subnormal, at a
                // hundred times the cost on some cores.
                ic[0] = magnitude(ic[0]) < k_count_floor ? 0.0f : ic[0];
                ic[1] = magnitude(ic[1]) < k_count_floor ? 0.0f : ic[1];
                sums.block[s][0] += magnitude(ic[0]);
                sums.block[s][1] += magnitude(ic[1]);
                sums.block[s][2] += magnitude(v0);
            }
        }

        /// The partial sums moved into the totals, and whether a state's total or a joint's, times
        /// `scale`, passes its limit, in full scales.
        inline bool passes_limits(std::size_t count, count_sums& sums, float state, float joint_limit,
                                  float scale) noexcept {
            for (std::size_t s = 0; s < count; ++s) {
                for (std::size_t j = 0; j < 3; ++j) {
                    sums.total[s][j] += sums.block[s][j];
                    sums.block[s][j] = 0.0f;
                }
                const bool joint = s + 1 < count && sums.total[s][2] * scale > joint_limit;
                if (sums.total[s][0] * scale > state || sums.total[s][1] * scale > state || joint) {
                    return true;
                }
            }
            return false;
        }

        /// Whether a fixed design's states and joints stay within their limits for every input
        /// within full scale: the sums of the magnitudes of the impulse responses from the input
        /// to each section's two states and to each joint, run in float from the words over
        /// `frames` frames, a part in 1,024 more (`raised`), against 180/256 and 64/256 of the
        /// state's word, 180 and 64 full scales at 8 bits of headroom and 45 and 16 at 6.
        CATENAE_NOINLINE bool within_limits(span<const fixed_section> words, std::size_t frames,
                                            const svf_fixed_format& format, float raised = 1.0009765625f) noexcept {
            const float scale = static_cast<float>(std::uint64_t{1} << static_cast<unsigned>(format.headroom)) / 256.0f;
            const float state = 180.0f * scale;
            const float joint = 64.0f * scale;
            count_sums  sums{};
            for (std::size_t n = 0; n < frames; ++n) {
                count_frame(words, n == 0 ? 1.0f : 0.0f, sums);
                if (((n + 1) % k_count_block == 0 || n + 1 == frames)
                    && passes_limits(words.size(), sums, state, joint, raised)) {
                    return false;
                }
            }
            return true;
        }

        /// The float design's rows rounded to the words, `a1` and `a2` by the reciprocal, the
        /// words checked and each section's numbers for the count; the float design's numbers
        /// less its latency, or the status. Out of line, so that its float rows are not in the
        /// frame of the designer that counts.
        CATENAE_NOINLINE expected<svf_numbers, status> words_of_float(const svf_request<float>&    request,
                                                                      span<svf_row<std::int32_t>>  rows,
                                                                      span<svf_pair<std::int32_t>> derived,
                                                                      span<fixed_section>          sections) noexcept {
            const std::size_t                   count = rows.size();
            std::array<svf_row<float>, 4>       made{};
            std::array<svf_pair<float>, 4>      pairs{};
            const expected<svf_numbers, status> designed_float = float_designed(
                request, span<svf_row<float>>(made.data(), count), span<svf_pair<float>>(pairs.data(), count), false);
            if (!designed_float) {
                return unexpected(designed_float.error());
            }
            for (std::size_t s = 0; s < count; ++s) {
                if (!words_of(request.response == svf_response::high_shelf, made[s], rows[s])
                    || !svf_sum_fits(rows[s])) {
                    return unexpected(status::out_of_range);
                }
                derived[s] = svf_derived(rows[s][0], rows[s][1]);
                if (!svf_damped(rows[s][0], rows[s][1], derived[s][0], derived[s][1])) {
                    return unexpected(status::out_of_range);
                }
                sections[s] = as_numbers(rows[s], derived[s]);
            }
            return *designed_float;
        }

        /// The fixed-point design: the float one's rows rounded to the words, the count made, and
        /// the numbers of those words, their latency among them.
        expected<svf_numbers, status> designed_fixed(const svf_request<float>& request, const svf_fixed_format& format,
                                                     span<svf_row<std::int32_t>>  rows,
                                                     span<svf_pair<std::int32_t>> derived) noexcept {
            const std::size_t                   count = rows.size();
            std::array<fixed_section, 4>        sections{};
            const expected<svf_numbers, status> made =
                words_of_float(request, rows, derived, span<fixed_section>(sections.data(), count));
            if (!made) {
                return unexpected(made.error());
            }
            const std::size_t   active = active_of(request, count);
            const stage_latency latency =
                latency_of<float, std::int32_t>(request, span<const svf_row<std::int32_t>>(rows.data(), active),
                                                span<const svf_pair<std::int32_t>>(derived.data(), active));
            if (!svf_finite(latency.nominal) || !svf_finite(latency.deviation)) {
                return unexpected(status::out_of_range);
            }
            const span<const fixed_section> words(sections.data(), active);
            svf_numbers                     numbers = {latency.nominal, latency.deviation, 0, 0, 0.0f};
            fixed_tails_of(words, format, numbers);
            if (!within_limits(span<const fixed_section>(sections.data(), count), numbers.practical_tail_frames,
                               format)) {
                return unexpected(status::out_of_range);
            }
            numbers.flush_residue = fixed_residue_of(words, format, numbers.practical_tail_frames);
            return numbers;
        }


        // --- A caller's own rows: the same numbers, with nothing known of the response --------

        /// The largest mix read and counted as it is: a designer's largest, a high shelf's of +24 dB
        /// at a Q of 1/16, is 192.
        template <typename R>
        constexpr R k_plain_mix = static_cast<R>(256);

        /// Whether a row passes its input: a `k` of 2 and the mixes 1, 0 and 0, whatever its `g`.
        template <typename R>
        bool row_is_idle(const svf_row<R>& row) noexcept {
            const auto at = [](R x, R v) noexcept { return !(x < v) && !(x > v); };
            return at(row[1], R{2}) && at(row[2], R{1}) && at(row[3], R{0}) && at(row[4], R{0});
        }

        /// The refusals of svf_rows.h's card that are of the rows as given, every one that is of a
        /// number not finite first; or how many of them, from the first, are the filter.
        template <typename R>
        CATENAE_NOINLINE expected<std::size_t, status> rows_checked(const svf_rows_request<R>& request,
                                                                    span<const svf_row<R>>     rows) noexcept {
            bool numbers = request.stated ? svf_finite(request.latency.nominal) && svf_finite(request.latency.deviation)
                                          : svf_finite(request.reference) && detail::names_a_band(request.band);
            bool inside  = request.ramp_frames <= k_svf_max_ramp_frames
                          && (request.stated ? detail::stated_bound_ok(request.latency.deviation)
                                             : request.reference >= R{0} && request.reference <= static_cast<R>(0.5));
            for (const svf_row<R>& row : rows) {
                for (const R word : row) {
                    numbers = numbers && svf_finite(word);
                }
                inside = inside && row[0] >= request.g_low && row[0] <= request.g_high
                         && row[1] >= k_svf_k_low<R> && row[1] <= k_svf_k_high<R>;
            }
            if (!numbers || !inside) {
                return unexpected(numbers ? status::out_of_range : status::invalid_argument);
            }
            std::size_t active = rows.size();
            while (active > 1 && row_is_idle(rows[active - 1])) {
                --active;
            }
            return active;
        }

        /// A caller's section as the scan reads it, its numerator a power of two nearer 1 where it
        /// is far from it: the band and the delay are of its shape.
        template <typename R, typename W>
        CATENAE_NOINLINE void read_row(const svf_row<W>& row, const svf_pair<W>& held, s_section<R>& out) noexcept {
            if constexpr (std::is_integral<W>::value) {
                // By the mixes' level, as below: g is in the numerator, and at a low corner that is small
                // where the mixes are not.
                constexpr R lsb = static_cast<R>(1.490116119384765625e-8); // 2^-26
                out             = detail::section_of_svf<R, W>(row, held);
                const R by =
                    std::ldexp(R{1}, detail::rows_level(static_cast<R>(row[2]) * lsb, static_cast<R>(row[3]) * lsb,
                                                        static_cast<R>(row[4]) * lsb, k_plain_mix<R>));
                out.n = {out.n[0] * by, out.n[1] * by, out.n[2] * by};
            }
            else {
                const R by = std::ldexp(R{1}, detail::rows_level(row[2], row[3], row[4], k_plain_mix<R>));
                out = detail::section_of_svf<R, W>({row[0], row[1], row[2] * by, row[3] * by, row[4] * by}, held);
            }
        }

        /// The latency of a caller's words: stated, or what the rows' scan reads of them.
        template <typename R, typename W>
        CATENAE_NOINLINE stage_latency rows_latency(const svf_rows_request<R>& request, span<const svf_row<W>> rows,
                                                    span<const svf_pair<W>> derived) noexcept {
            if (request.stated) {
                return {request.latency.nominal, detail::stated_bound(request.latency.deviation)};
            }
            std::array<s_section<R>, 4> held;
            for (std::size_t s = 0; s < rows.size(); ++s) {
                read_row<R, W>(rows[s], derived[s], held[s]);
            }
            return detail::rows_scanned<4, R>(span<const s_section<R>>(held.data(), rows.size()),
                                              detail::response_point_of(request.reference),
                                              detail::rows_fraction<R>(request.band));
        }

        /// The tails and the residue of a caller's rows, tails_of()'s where no mix is past
        /// k_plain_mix. Where one is, its power of two is taken out of its section, so that what the
        /// bounds form fits R, and put back as a bound: a section's states are then the true ones
        /// less the powers of the sections before it, so the exact tail waits for theirs as well, and
        /// what the output can be held at is more by all of them. False where that is full scale.
        template <typename R>
        CATENAE_NOINLINE bool rows_tails_of(span<const svf_row<R>> rows, span<const svf_pair<R>> derived,
                                            svf_numbers& numbers) noexcept {
            std::array<section_numbers<R>, 4> all{};
            R                                 least  = std::numeric_limits<R>::max();
            R                                 feed   = R{0};
            int                               before = 0;
            int                               taken  = 0;
            for (std::size_t s = 0; s < rows.size(); ++s) {
                svf_row<R> row = rows[s];
                const int  up  = detail::rows_level(row[2], row[3], row[4], k_plain_mix<R>);
                before         = taken;
                if (up < 0) {
                    const R by = std::ldexp(R{1}, up);
                    row        = {row[0], row[1], row[2] * by, row[3] * by, row[4] * by};
                    taken -= up;
                }
                feed = section_held(row, derived[s], all[s], feed, least);
            }
            const span<const section_numbers<R>> sections(all.data(), rows.size());
            const R                              more = static_cast<R>(before) * (R{2} * k_half_ln_two<R>);
            numbers.tail_frames                       = tail_for(sections, k_range_nepers<R> - std::log(least) + more);
            numbers.practical_tail_frames             = tail_for(sections, k_practical_nepers<R> + more);
            const R held                              = std::ldexp(feed * std::numeric_limits<R>::min(), taken);
            numbers.flush_residue                     = held < static_cast<R>(std::numeric_limits<float>::min())
                                                            ? std::numeric_limits<float>::denorm_min()
                                                            : (held < R{1} ? static_cast<float>(held) : 1.0f);
            return held < R{1};
        }

        /// The numbers of a caller's rows in R, and each section's derived pair.
        template <typename R>
        expected<svf_numbers, status> numbers_of_rows(const svf_rows_request<R>& request, span<const svf_row<R>> rows,
                                                      span<svf_pair<R>> derived) noexcept {
            const expected<std::size_t, status> active = rows_checked(request, rows);
            if (!active) {
                return unexpected(active.error());
            }
            for (std::size_t s = 0; s < rows.size(); ++s) {
                derived[s] = svf_derived(rows[s][0], rows[s][1]);
                if (!svf_damped(rows[s][0], rows[s][1], derived[s][0], derived[s][1])) {
                    return unexpected(status::out_of_range);
                }
            }
            const span<const svf_row<R>>  run(rows.data(), *active);
            const span<const svf_pair<R>> pairs(derived.data(), *active);
            const stage_latency           latency = rows_latency<R, R>(request, run, pairs);
            svf_numbers                   numbers = {latency.nominal, latency.deviation, 0, 0, 0.0f};
            if (!rows_tails_of(run, pairs, numbers)
                || !detail::rows_numbers_ok(numbers.nominal_latency, numbers.latency_deviation, numbers.tail_frames,
                                            numbers.practical_tail_frames, numbers.flush_residue)) {
                return unexpected(status::out_of_range);
            }
            return numbers;
        }

        /// Whether a row's mixes are zeros, so that it passes nothing.
        template <typename W>
        bool mixes_nothing(const svf_row<W>& row) noexcept {
            const auto zero = [](W m) noexcept { return !(m < W{0}) && !(m > W{0}); };
            return zero(row[2]) && zero(row[3]) && zero(row[4]);
        }

        /// A caller's float rows rounded to the words and checked as a designer's are; false as well
        /// where a row that passes something is held as one that passes nothing.
        CATENAE_NOINLINE bool words_of_rows(span<const svf_row<float>> given, span<svf_row<std::int32_t>> rows,
                                            span<svf_pair<std::int32_t>> derived,
                                            span<fixed_section>          sections) noexcept {
            for (std::size_t s = 0; s < given.size(); ++s) {
                const float rest  = 1.0f - given[s][2];
                const bool  whole = !(given[s][4] < rest) && !(given[s][4] > rest);
                if (!words_of(whole, given[s], rows[s]) || !svf_sum_fits(rows[s])
                    || (mixes_nothing(rows[s]) && !mixes_nothing(given[s]))) {
                    return false;
                }
                derived[s] = svf_derived(rows[s][0], rows[s][1]);
                if (!svf_damped(rows[s][0], rows[s][1], derived[s][0], derived[s][1])) {
                    return false;
                }
                sections[s] = as_numbers(rows[s], derived[s]);
            }
            return true;
        }

        /// The fixed-point design of a caller's rows: the words, their count, and their numbers.
        /// The rows that pass their input are in the count and in the residue, a joint's rounding
        /// each, and not in the latency or the tails.
        expected<svf_numbers, status> fixed_numbers_of_rows(const svf_rows_request<float>& request,
                                                            const svf_fixed_format&        format,
                                                            span<const svf_row<float>>     given,
                                                            span<svf_row<std::int32_t>>    rows,
                                                            span<svf_pair<std::int32_t>>   derived) noexcept {
            const expected<std::size_t, status> active = rows_checked(request, given);
            if (!active) {
                return unexpected(active.error());
            }
            std::array<fixed_section, 4> sections{};
            if (!words_of_rows(given, rows, derived, span<fixed_section>(sections.data(), given.size()))) {
                return unexpected(status::out_of_range);
            }
            const stage_latency latency =
                rows_latency<float, std::int32_t>(request, span<const svf_row<std::int32_t>>(rows.data(), *active),
                                                  span<const svf_pair<std::int32_t>>(derived.data(), *active));
            svf_numbers numbers = {latency.nominal, latency.deviation, 0, 0, 0.0f};
            fixed_tails_of(span<const fixed_section>(sections.data(), *active), format, numbers);
            if (!detail::rows_numbers_ok(latency.nominal, latency.deviation, numbers.tail_frames,
                                         numbers.practical_tail_frames, 0.0f)) {
                return unexpected(status::out_of_range);
            }
            const span<const fixed_section> words(sections.data(), given.size());
            if (!within_limits(words, numbers.practical_tail_frames, format)) {
                return unexpected(status::out_of_range);
            }
            numbers.flush_residue = fixed_residue_of(words, format, numbers.practical_tail_frames);
            if (!(numbers.flush_residue < 1.0f)) {
                return unexpected(status::out_of_range);
            }
            return numbers;
        }


        // --- A controlled design: the numbers over a range, and fixed point's count -----------

        /// 2^-1/2, and 2^1/64 and 2^-1/64: the steps of a range's points.
        template <typename R>
        constexpr R     k_root_half = static_cast<R>(0.70710678118654752);
        constexpr float k_up_64th   = 1.0108892860517005f;
        constexpr float k_down_64th = 0.9892280131939755f;

        /// A shelf's factor: the row's `g` over its corner's, as `row_of` makes it.
        template <typename R>
        R shelf_factor(const svf_request<R>& request) noexcept {
            if (request.response != svf_response::low_shelf && request.response != svf_response::high_shelf) {
                return R{1};
            }
            const R root_a = std::sqrt(std::exp(request.gain_db * k_ln10_over_40<R>));
            return request.response == svf_response::high_shelf ? root_a : R{1} / root_a;
        }

        /// Whether x is exactly v, compared as no float compares unsafely.
        template <typename R>
        constexpr bool exactly(R x, R v) noexcept {
            return !(x < v) && !(x > v);
        }

        /// The corner at which the row's `g`, the fit's times `factor`, is 1: a quarter of the rate
        /// where the factor is 1.
        template <typename R>
        R unit_g_corner(R factor) noexcept {
            return exactly(factor, R{1}) ? static_cast<R>(0.25) : std::atan(R{1} / factor) / k_svf_pi<R>;
        }

        /// The points two to the octave down from `highest` and above `lowest`, each given to
        /// `visit` in turn: `highest` times 2^-j/2, whole octaves exactly and a half one by the root
        /// of a half; false at the first that `visit` refuses.
        template <typename R, typename Visit>
        bool for_each_octave_point(R lowest, R highest, Visit&& visit) noexcept {
            R octave = highest;
            for (int j = 1;; ++j) {
                if (j % 2 == 0) {
                    octave = octave * static_cast<R>(0.5);
                }
                const R at = j % 2 == 0 ? octave : octave * k_root_half<R>;
                if (!(at > lowest)) {
                    return true;
                }
                if (!visit(at)) {
                    return false;
                }
            }
        }

        /// A range's report points: its two ends, two to the octave down from the upper end, and
        /// the corner at which the row's `g` is 1 where the range holds it, each given to `visit`
        /// in turn; false at the first that `visit` refuses.
        template <typename R, typename Visit>
        bool for_each_report_point(R lowest, R highest, R factor, Visit&& visit) noexcept {
            if (!visit(lowest) || !visit(highest) || !for_each_octave_point(lowest, highest, visit)) {
                return false;
            }
            const R at = unit_g_corner(factor);
            return !(lowest < at && at < highest) || visit(at);
        }

        /// A design's numbers widened by another's: the latency's deviation to cover `other`'s
        /// band about the nominal `rest`, the tails and the residue the larger.
        void widen(svf_numbers& over, const svf_numbers& other, float rest) noexcept {
            const float apart =
                other.nominal_latency > rest ? other.nominal_latency - rest : rest - other.nominal_latency;
            const float need           = apart + other.latency_deviation;
            over.latency_deviation     = need > over.latency_deviation ? need : over.latency_deviation;
            over.tail_frames           = other.tail_frames > over.tail_frames ? other.tail_frames : over.tail_frames;
            over.practical_tail_frames = other.practical_tail_frames > over.practical_tail_frames
                                             ? other.practical_tail_frames
                                             : over.practical_tail_frames;
            over.flush_residue = other.flush_residue > over.flush_residue ? other.flush_residue : over.flush_residue;
        }

        /// The numbers of the design `request` asks for, of `sections` sections, its rows in a
        /// frame of their own; without `latent`, its latency left at 0.
        template <typename R>
        CATENAE_NOINLINE expected<svf_numbers, status> numbers_at(const svf_request<R>& request, std::size_t sections,
                                                                  bool latent) noexcept;

        /// A floating controlled design's numbers at one of its range's points, of `sections`
        /// sections: the tails and the residue of the design `at` asks for, and the latency of the
        /// words the stage runs with its control held there, that design's rows with the fit's `g`
        /// times the factor. Its rows are in a frame of its own.
        template <typename R>
        CATENAE_NOINLINE expected<svf_numbers, status> numbers_held_at(const svf_request<R>& at, R factor,
                                                                       std::size_t sections) noexcept;

        /// The numbers of a float or double controlled design over its range: at one point the
        /// design's own; else its nominal, a deviation that covers the running words' latency at
        /// rest and at each of the report's points, and the largest tails and residue there.
        template <typename R>
        expected<svf_numbers, status> controlled_numbers(const svf_request<R>&       request,
                                                         const svf_range_request<R>& range,
                                                         std::size_t                 sections) noexcept {
            for (const R end : {range.lowest, range.highest}) {
                const R g = svf_fit_g(end + end) * range.factor;
                if (!(g >= request.g_low && g <= request.g_high)) {
                    return unexpected(status::out_of_range);
                }
            }
            const expected<svf_numbers, status> rest = numbers_at(request, sections, true);
            if (!rest) {
                return unexpected(rest.error());
            }
            if (exactly(range.lowest, range.highest)) {
                return *rest;
            }
            svf_numbers    over  = rest.value_or(svf_numbers{});
            const float    about = over.nominal_latency;
            status         error = status::out_of_range;
            svf_request<R> at    = request;
            const auto     one   = [&](R corner) noexcept {
                at.frequency                              = corner;
                const expected<svf_numbers, status> there = numbers_held_at(at, range.factor, sections);
                if (!there) {
                    error = there.error();
                    return false;
                }
                widen(over, there.value_or(svf_numbers{}), about);
                return true;
            };
            if (!one(request.frequency) || !for_each_report_point(range.lowest, range.highest, range.factor, one)) {
                return unexpected(error);
            }
            return over;
        }

        /// A q31 word of a corner in cycles per sample, twice it: the nearest, or rounded up or
        /// down, as a float's exact multiple of 2^-32.
        enum class rounding { nearest, up, down };

        std::int32_t word_of_corner(float corner, rounding how) noexcept {
            const float  x     = corner * 4294967296.0f; // exact: a power of two
            const auto   whole = static_cast<std::int64_t>(x);
            const float  rest  = x - static_cast<float>(whole);
            std::int64_t w     = whole;
            if (how == rounding::nearest) {
                w = nearest<std::int64_t>(x);
            }
            else if (how == rounding::up && rest > 0.0f) {
                w = whole + 1;
            }
            constexpr std::int64_t most = std::numeric_limits<std::int32_t>::max();
            return static_cast<std::int32_t>(w > most ? most : (w < 0 ? 0 : w));
        }

        /// A corner in cycles per sample of a q31 word, the nearest float.
        float corner_of_word(std::int32_t w) noexcept {
            return static_cast<float>(w) * 2.3283064365386963e-10f; // 2^-32
        }

        /// A fixed section's words at a control's word: the design's row with the fit's `g` times
        /// the factor, `a1` and `a2` its quotient's; false where the words are not damped as the row
        /// asks or `g` leaves the makers' bounds. The words themselves go into `moved` and `pairs`
        /// where a caller reads them, which are then as long as `rows`.
        bool words_at(span<const svf_row<std::int32_t>> rows, std::int32_t control, std::int32_t factor,
                      const svf_request<float>& request, span<fixed_section> sections,
                      span<svf_row<std::int32_t>> moved = {}, span<svf_pair<std::int32_t>> pairs = {}) noexcept {
            const std::int32_t g = svf_times_factor(svf_fit_g_q26(control), factor);
            if (g < svf_word_of(request.g_low) || g > svf_word_of(request.g_high)) {
                return false;
            }
            for (std::size_t s = 0; s < rows.size(); ++s) {
                svf_row<std::int32_t> row         = rows[s];
                row[0]                            = g;
                const svf_pair<std::int32_t> pair = svf_derived(row[0], row[1]);
                if (!svf_damped(row[0], row[1], pair[0], pair[1])) {
                    return false;
                }
                sections[s] = as_numbers(row, pair);
                if (!moved.empty()) {
                    moved[s] = row;
                    pairs[s] = pair;
                }
            }
            return true;
        }

        /// Whether the sums at a control's word, raised by `raised`, are within the format's limits.
        CATENAE_NOINLINE bool counted_at(span<const svf_row<std::int32_t>> rows, std::int32_t control,
                                         std::int32_t factor, const svf_request<float>& request,
                                         const svf_fixed_format& format, float raised) noexcept {
            std::array<fixed_section, 4> sections{};
            const span<fixed_section>    section_span(sections.data(), rows.size());
            if (!words_at(rows, control, factor, request, section_span)) {
                return false;
            }
            const span<const fixed_section> words(sections.data(), rows.size());
            svf_numbers                     numbers{};
            fixed_tails_of(words.first(active_of(request, rows.size())), format, numbers);
            return within_limits(words, numbers.practical_tail_frames, format, raised);
        }

        /// The count's points of a range of words, each given to `visit` as a word: the two ends,
        /// two to the octave down from the upper end, and each corner at which the row's `g` is the
        /// tangent of pi p/q, q up to 24, with a point a 64th of an octave either side of it, each
        /// that is inside the range; false at the first that `visit` refuses.
        template <typename Visit>
        bool for_each_count_point(const svf_control_words& words, float factor, Visit&& visit) noexcept {
            const float low    = corner_of_word(words.lowest);
            const float high   = corner_of_word(words.highest);
            const auto  inside = [&](float corner) noexcept {
                const std::int32_t w = word_of_corner(corner, rounding::nearest);
                return w < words.lowest || w > words.highest || visit(w);
            };
            if (!visit(words.lowest) || !visit(words.highest)) {
                return false;
            }
            if (!for_each_octave_point(low, high, inside)) {
                return false;
            }
            for (int q = 2; q <= 24; ++q) {
                for (int p = 1; 2 * p < q; ++p) {
                    int a = p;
                    int b = q;
                    while (b != 0) {
                        const int t = a % b;
                        a           = b;
                        b           = t;
                    }
                    if (a != 1) {
                        continue;
                    }
                    const float fraction = static_cast<float>(p) / static_cast<float>(q);
                    const float corner =
                        exactly(factor, 1.0f)
                            ? fraction
                            : std::atan(std::tan(k_svf_pi<float> * fraction) / factor) / k_svf_pi<float>;
                    if (!inside(corner) || !inside(corner * k_down_64th) || !inside(corner * k_up_64th)) {
                        return false;
                    }
                }
            }
            return true;
        }

        expected<svf_numbers, status> designed_in(const svf_request<float>& request, span<svf_row<float>> rows,
                                                  span<svf_pair<float>> derived, bool latent) noexcept {
            return float_designed(request, rows, derived, latent);
        }

        expected<svf_numbers, status> designed_in(const svf_request<double>& request, span<svf_row<double>> rows,
                                                  span<svf_pair<double>> derived, bool latent) noexcept {
            return designed<double>(request, rows, derived, latent);
        }

        template <typename R>
        expected<svf_numbers, status> numbers_at(const svf_request<R>& request, std::size_t sections,
                                                 bool latent) noexcept {
            std::array<svf_row<R>, 4>  rows{};
            std::array<svf_pair<R>, 4> derived{};
            return designed_in(request, span<svf_row<R>>(rows.data(), sections),
                               span<svf_pair<R>>(derived.data(), sections), latent);
        }

        template <typename R>
        expected<svf_numbers, status> numbers_held_at(const svf_request<R>& at, R factor,
                                                      std::size_t sections) noexcept {
            std::array<svf_row<R>, 4>     rows{};
            std::array<svf_pair<R>, 4>    derived{};
            expected<svf_numbers, status> made = designed_in(at, span<svf_row<R>>(rows.data(), sections),
                                                             span<svf_pair<R>>(derived.data(), sections), false);
            if (!made) {
                return unexpected(made.error());
            }
            const R g = svf_fit_g(at.frequency + at.frequency) * factor;
            for (std::size_t s = 0; s < sections; ++s) {
                rows[s][0] = g;
                derived[s] = svf_derived(g, rows[s][1]);
            }
            const std::size_t   active  = active_of(at, sections);
            const stage_latency latency = latency_of<R, R>(at, span<const svf_row<R>>(rows.data(), active),
                                                           span<const svf_pair<R>>(derived.data(), active));
            if (!svf_finite(latency.nominal) || !svf_finite(latency.deviation)) {
                return unexpected(status::out_of_range);
            }
            svf_numbers numbers       = made.value_or(svf_numbers{});
            numbers.nominal_latency   = latency.nominal;
            numbers.latency_deviation = latency.deviation;
            return numbers;
        }

        /// A fixed-point design's numbers at a control's word, all of the words at the fit's `g`:
        /// their latency, its reference the word's corner, and their tails and residue. False
        /// where the float designer refuses that corner or the words are refused.
        CATENAE_NOINLINE bool fixed_numbers_at(span<const svf_row<std::int32_t>> rows, std::int32_t control,
                                               std::int32_t factor, const svf_request<float>& request,
                                               const svf_fixed_format& format, svf_numbers& numbers) noexcept {
            const std::size_t  count  = rows.size();
            const std::size_t  active = active_of(request, count);
            svf_request<float> at     = request;
            at.frequency              = corner_of_word(control);
            std::array<fixed_section, 4>          sections{};
            std::array<svf_row<std::int32_t>, 4>  moved{};
            std::array<svf_pair<std::int32_t>, 4> pairs{};
            if (!numbers_at(at, count, false)
                || !words_at(rows, control, factor, request, span<fixed_section>(sections.data(), count),
                             span<svf_row<std::int32_t>>(moved.data(), count),
                             span<svf_pair<std::int32_t>>(pairs.data(), count))) {
                return false;
            }
            const stage_latency latency =
                latency_of<float, std::int32_t>(at, span<const svf_row<std::int32_t>>(moved.data(), active),
                                                span<const svf_pair<std::int32_t>>(pairs.data(), active));
            if (!svf_finite(latency.nominal) || !svf_finite(latency.deviation)) {
                return false;
            }
            const span<const fixed_section> words(sections.data(), active);
            numbers = {latency.nominal, latency.deviation, 0, 0, 0.0f};
            fixed_tails_of(words, format, numbers);
            numbers.flush_residue = fixed_residue_of(words, format, numbers.practical_tail_frames);
            return true;
        }

        /// The latency of a fixed-point design's words at rest, as the design itself states it:
        /// its rows with the pairs their `g` and `k` derive.
        CATENAE_NOINLINE stage_latency fixed_rest_latency(const svf_request<float>&         request,
                                                          span<const svf_row<std::int32_t>> rows) noexcept {
            std::array<svf_pair<std::int32_t>, 4> pairs{};
            for (std::size_t s = 0; s < rows.size(); ++s) {
                pairs[s] = svf_derived(rows[s][0], rows[s][1]);
            }
            return latency_of<float, std::int32_t>(request, rows,
                                                   span<const svf_pair<std::int32_t>>(pairs.data(), rows.size()));
        }

        /// A fixed-point controlled design's numbers: the count over the range, then the numbers
        /// over the report's points, each the words' there: the latency at rest the design's own,
        /// widened over the points, and the largest tails and residue.
        expected<svf_numbers, status> controlled_fixed(const svf_request<float>&         request,
                                                       const svf_fixed_format&           format,
                                                       span<const svf_row<std::int32_t>> rows,
                                                       const svf_control_words& words, std::int32_t factor) noexcept {
            const float raised      = words.lowest == words.highest ? 1.0009765625f : 1.0009765625f * 1.0625f;
            const float real_factor = static_cast<float>(factor) * k_pair_lsb;
            const bool  counted     = for_each_count_point(words, real_factor, [&](std::int32_t w) noexcept {
                return counted_at(rows, w, factor, request, format, raised);
            });
            const expected<svf_numbers, status> rest = numbers_at(request, rows.size(), false);
            if (!rest) {
                return unexpected(rest.error());
            }
            if (!counted) {
                return unexpected(status::out_of_range);
            }
            const stage_latency at_rest = fixed_rest_latency(
                request, span<const svf_row<std::int32_t>>(rows.data(), active_of(request, rows.size())));
            if (!svf_finite(at_rest.nominal) || !svf_finite(at_rest.deviation)) {
                return unexpected(status::out_of_range);
            }
            svf_numbers over{at_rest.nominal, at_rest.deviation, 0, 0, 0.0f};
            const auto  one = [&](std::int32_t w) noexcept {
                svf_numbers numbers{};
                if (!fixed_numbers_at(rows, w, factor, request, format, numbers)) {
                    return false;
                }
                widen(over, numbers, at_rest.nominal);
                return true;
            };
            const bool all =
                one(words.rest)
                && for_each_report_point(
                    corner_of_word(words.lowest), corner_of_word(words.highest), real_factor,
                    [&](float corner) noexcept {
                        const std::int32_t w = word_of_corner(corner, rounding::nearest);
                        return one(w < words.lowest ? words.lowest : w > words.highest ? words.highest : w);
                    });
            if (!all) {
                return unexpected(status::out_of_range);
            }
            return over;
        }

    } // namespace

    expected<svf_numbers, status> svf_designed(const svf_request<float>& request, span<svf_row<float>> rows,
                                               span<svf_pair<float>> derived) noexcept {
        return float_designed(request, rows, derived, true);
    }

    expected<svf_numbers, status> svf_designed(const svf_request<double>& request, span<svf_row<double>> rows,
                                               span<svf_pair<double>> derived) noexcept {
        return designed<double>(request, rows, derived, true);
    }

    expected<svf_numbers, status> svf_designed_fixed(const svf_request<float>& request, const svf_fixed_format& format,
                                                     span<svf_row<std::int32_t>>  rows,
                                                     span<svf_pair<std::int32_t>> derived) noexcept {
        return designed_fixed(request, format, rows, derived);
    }

    expected<svf_numbers, status> svf_rows_numbers(const svf_rows_request<float>& request,
                                                   span<const svf_row<float>>     rows,
                                                   span<svf_pair<float>>          derived) noexcept {
        return numbers_of_rows(request, rows, derived);
    }

    expected<svf_numbers, status> svf_rows_numbers(const svf_rows_request<double>& request,
                                                   span<const svf_row<double>>     rows,
                                                   span<svf_pair<double>>          derived) noexcept {
        return numbers_of_rows(request, rows, derived);
    }

    expected<svf_numbers, status> svf_rows_numbers_fixed(const svf_rows_request<float>& request,
                                                         const svf_fixed_format&        format,
                                                         span<const svf_row<float>>     given,
                                                         span<svf_row<std::int32_t>>    rows,
                                                         span<svf_pair<std::int32_t>>   derived) noexcept {
        return fixed_numbers_of_rows(request, format, given, rows, derived);
    }


    float svf_shelf_factor(const svf_request<float>& request) noexcept {
        return shelf_factor(request);
    }

    double svf_shelf_factor(const svf_request<double>& request) noexcept {
        return shelf_factor(request);
    }

    expected<svf_numbers, status> svf_controlled_numbers(const svf_request<float>&       request,
                                                         const svf_range_request<float>& range,
                                                         std::size_t                     sections) noexcept {
        return controlled_numbers(request, range, sections);
    }

    expected<svf_numbers, status> svf_controlled_numbers(const svf_request<double>&       request,
                                                         const svf_range_request<double>& range,
                                                         std::size_t                      sections) noexcept {
        return controlled_numbers(request, range, sections);
    }

    svf_control_words svf_control_words_of(float lowest, float highest, float rest) noexcept {
        if (exactly(lowest, highest)) {
            const std::int32_t w = word_of_corner(lowest, rounding::nearest);
            return {w, w, w};
        }
        const std::int32_t low  = word_of_corner(lowest, rounding::up);
        const std::int32_t high = word_of_corner(highest, rounding::down);
        const std::int32_t at   = word_of_corner(rest, rounding::nearest);
        return {low, high, at < low ? low : (at > high ? high : at)};
    }

    expected<svf_numbers, status> svf_controlled_fixed(const svf_request<float>&         request,
                                                       const svf_fixed_format&           format,
                                                       span<const svf_row<std::int32_t>> rows,
                                                       const svf_control_words& words, std::int32_t factor) noexcept {
        return controlled_fixed(request, format, rows, words, factor);
    }

} // namespace detail


CATENAE_END_NAMESPACE
