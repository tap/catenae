/// @file cuts.cpp
/// @brief The C ABI's section for notebooks/cuts.ipynb: the channel of examples/cuts.h in each of its two
/// families, and one cut alone in each, of any order up to the type's, in float, double, q31 and q15, and
/// the direct form's stepped; each made from numbers, a state that runs on going to the new design, and
/// each with its design's reading on a grid of frequencies.
//
// Copyright 2026 Timothy Place

#include "cuts.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

#include "catenae/biquad.h"
#include "catenae/biquad_design.h"
#include "catenae/chain.h"
#include "catenae/expected.h"
#include "catenae/made.h"
#include "catenae/ramped_biquad.h"
#include "catenae/response.h"
#include "catenae/sample_format.h"
#include "catenae/svf.h"
#include "catenae/svf_design.h"
#include "catenae_c_definitions.h"

namespace catenae_c_types {

    namespace cuts {

        /// A number of the caller's in S, an infinity where S does not reach it: a cast there is
        /// undefined. What takes the number refuses the infinity.
        template <typename S>
        S number(double v) noexcept {
            constexpr double most = static_cast<double>(std::numeric_limits<S>::max());
            constexpr S      past = std::numeric_limits<S>::infinity();
            return v > most ? past : v < -most ? -past : static_cast<S>(v);
        }

        /// The grid a design is read on: 16 points to the octave down from Nyquist, over 14 octaves.
        constexpr std::size_t points = 14 * 16 + 1;

        /// A design's reading at each: the frequency in cycles per sample, the response's real and
        /// imaginary parts and the group delay in frames, four values a point.
        template <typename Response, typename Delay>
        void read(const Response& response, const Delay& delay, double* out) noexcept {
            for (std::size_t k = 0; k < points; ++k) {
                const double f = 0.5 * std::exp2(-static_cast<double>(k) / 16.0);
                const auto   h = response(f);
                out[4 * k]     = f;
                out[4 * k + 1] = h.re;
                out[4 * k + 2] = h.im;
                out[4 * k + 3] = delay(f);
            }
        }

        /// The reading of the stage a chain of one holds.
        template <typename Chain>
        void read_one(const Chain& chain, double* out) noexcept {
            const auto& design = catenae::stage<0>(chain).design();
            cuts::read([&design](double f) noexcept { return catenae::response_at(design, f); },
                       [&design](double f) noexcept { return catenae::group_delay_at(design, f); }, out);
        }

        /// The design a made stage runs, in a chain of it alone.
        template <typename Stage>
        catenae::expected<catenae::chain<Stage>, catenae::status>
        chained(const catenae::expected<Stage, catenae::status>& made) noexcept {
            if (!made) {
                return catenae::unexpected(made.error());
            }
            return catenae::chain(*made);
        }

        /// A cut by `biquad`'s designer: of order 1 to the type's, 0 being the type's, the low-pass 0 and the
        /// high-pass 1.
        template <typename S, std::size_t Order>
        catenae::expected<catenae::biquad_design<S, (Order + 1) / 2>, catenae::status>
        as_biquad(int response, unsigned order, double cutoff) noexcept {
            if (response != 0 && response != 1) {
                return catenae::unexpected(catenae::status::invalid_argument);
            }
            return catenae::butterworth_design<S, Order>::from_spec(
                {cutoff,
                 response == 1 ? catenae::butterworth_response::highpass : catenae::butterworth_response::lowpass,
                 order});
        }

        /// The direct form in S, ramping: every order to the type's.
        template <typename S, std::size_t Order = 16>
        struct biquad_row {
            using stage_type = catenae::ramped_butterworth<S, 1, Order>;
            using type       = catenae::chain<stage_type>;

            static type shipped() noexcept {
                return *make(1, 4, 0.01, 0);
            }

            /// A cut of an order, its corner in cycles per sample, reached over `ramp_frames`.
            static catenae::expected<type, catenae::status> make(int response, unsigned order, double cutoff,
                                                                 unsigned ramp_frames) noexcept {
                return cuts::chained(
                    catenae::made<stage_type>(cuts::as_biquad<S, Order>(response, order, cutoff), ramp_frames));
            }

            static void reading(const type& chain, const catenae::state_of<type>& /*state*/, double* out) noexcept {
                cuts::read_one(chain, out);
            }
        };

        /// The state-variable filter in S: every order to twice its sections.
        template <typename S, std::size_t Sections = 4>
        struct svf_row {
            using stage_type = catenae::svf<S, 1, Sections>;
            using type       = catenae::chain<stage_type>;

            static type shipped() noexcept {
                return *make(1, 4, 0.01, 0);
            }

            /// A cut of an order, its corner in cycles per sample, reached over `ramp_frames`.
            static catenae::expected<type, catenae::status> make(int response, unsigned order, double frequency,
                                                                 unsigned ramp_frames) noexcept {
                if (response != 0 && response != 1) {
                    return catenae::unexpected(catenae::status::invalid_argument);
                }
                using real = typename catenae::svf_spec<S>::real; // float's in fixed point
                return cuts::chained(stage_type::from_spec(
                    catenae::svf_spec<S>{}
                        .with_response(response == 1 ? catenae::svf_response::highpass : catenae::svf_response::lowpass)
                        .with_frequency(cuts::number<real>(frequency))
                        .with_order(order)
                        .with_ramp_frames(ramp_frames)));
            }

            static void reading(const type& chain, const catenae::state_of<type>& /*state*/, double* out) noexcept {
                cuts::read_one(chain, out);
            }
        };

        /// The example's channel in a family, at 48 kHz.
        template <typename Family>
        struct channel_row {
            using type = example::channel_cuts<Family>;

            static type shipped() noexcept {
                return *make(100.0, 4, 8000.0, 2);
            }

            /// Its two corners in hertz and its two slopes as orders, 1 to 8, reached over the example's
            /// ramp by a state that runs on.
            static catenae::expected<type, catenae::status> make(double low_hz, unsigned low_order, double high_hz,
                                                                 unsigned high_order) noexcept {
                if (low_order < 1 || low_order > 8 || high_order < 1 || high_order > 8) {
                    return catenae::unexpected(catenae::status::out_of_range);
                }
                return example::make_cuts<Family>(
                    {cuts::number<float>(low_hz), static_cast<example::slope>(low_order)},
                    {cuts::number<float>(high_hz), static_cast<example::slope>(high_order)}, 48000.0f);
            }

            /// The two cuts' reading in series, as the example's response_db() multiplies them.
            static void reading(const type& chain, const catenae::state_of<type>& /*state*/, double* out) noexcept {
                const auto& low  = catenae::stage<example::low_cut>(chain).design();
                const auto& high = catenae::stage<example::high_cut>(chain).design();
                cuts::read(
                    [&low, &high](double f) noexcept {
                        return catenae::in_series(catenae::response_at(low, f), catenae::response_at(high, f));
                    },
                    [&low, &high](double f) noexcept {
                        return catenae::group_delay_at(low, f) + catenae::group_delay_at(high, f);
                    },
                    out);
            }
        };

    } // namespace cuts

    /// The example's channel, its cuts as `biquad` runs them.
    struct cuts_in_biquad : cuts::channel_row<example::in_biquad> {};

    /// The same channel, its cuts as `svf` runs them.
    struct cuts_in_svf : cuts::channel_row<example::in_svf> {};

    /// One cut in the direct form, ramping.
    struct cut_biquad : cuts::biquad_row<float> {};

    struct cut_biquad_f64 : cuts::biquad_row<double> {};

    struct cut_biquad_q31 : cuts::biquad_row<catenae::q31> {};

    struct cut_biquad_q15 : cuts::biquad_row<catenae::q15> {};

    /// One cut in the state-variable filter, ramping.
    struct cut_svf : cuts::svf_row<float> {};

    struct cut_svf_f64 : cuts::svf_row<double> {};

    struct cut_svf_q31 : cuts::svf_row<catenae::q31> {};

    struct cut_svf_q15 : cuts::svf_row<catenae::q15> {};

    /// The fixed formats in types of two sections, orders to 4, beside a lower order of the types above.
    struct cut_biquad_two_q31 : cuts::biquad_row<catenae::q31, 4> {};

    struct cut_biquad_two_q15 : cuts::biquad_row<catenae::q15, 4> {};

    struct cut_svf_two_q31 : cuts::svf_row<catenae::q31, 2> {};

    struct cut_svf_two_q15 : cuts::svf_row<catenae::q15, 2> {};

    /// `biquad` itself in float, which a new design steps.
    struct cut_biquad_steps {
        using type = catenae::chain<catenae::butterworth<float, 1, 16>>;

        static type shipped() noexcept {
            return *make(1, 4, 0.01);
        }

        /// A cut of an order, its corner in cycles per sample, which a state that runs on has from its
        /// next frame.
        static catenae::expected<type, catenae::status> make(int response, unsigned order, double cutoff) noexcept {
            return cuts::chained(
                catenae::made<catenae::butterworth<float, 1, 16>>(cuts::as_biquad<float, 16>(response, order, cutoff)));
        }
    };

} // namespace catenae_c_types


CATENAE_C_DEFINE_SECTION(CATENAE_C_CUTS)
