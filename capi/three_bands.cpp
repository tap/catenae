/// @file three_bands.cpp
/// @brief The C ABI's section for notebooks/three_bands.ipynb: the bus of examples/three_bands.h, made
/// from its crossovers, its levels and its dry share; and the crossover alone, one channel in and the
/// three bands side by side out, at orders 4 and 8 and in double in the form that ramps, and at order 4
/// in the form that steps.
//
// Copyright 2026 Timothy Place

#include "three_bands.h"

#include <array>
#include <cmath>
#include <cstdint>

#include "catenae/chain.h"
#include "catenae/crossover.h"
#include "catenae/expected.h"
#include "catenae/redesign.h"
#include "catenae_c_definitions.h"

namespace catenae_c_types {

    namespace bands {

        /// The crossover alone: a mono input in three bands.
        template <typename S, std::size_t Order, catenae::redesign Form = catenae::redesign::ramps>
        using split = catenae::crossover<S, 1, 3, Order, Form>;

        /// What its designer is asked for: two corners in cycles per sample.
        template <typename S>
        catenae::crossover_spec<S, 3> spec(double lower, double upper) noexcept {
            return {{static_cast<S>(lower), static_cast<S>(upper)}};
        }

        /// The example's corners, 250 Hz and 4 kHz at 48 kHz.
        constexpr double lower = 250.0 / 48000.0;
        constexpr double upper = 4000.0 / 48000.0;

        /// A form that ramps, made or moved to over `ramp_frames`.
        template <typename S, std::size_t Order>
        catenae::expected<catenae::chain<split<S, Order>>, catenae::status>
        moving(double lower_corner, double upper_corner, unsigned ramp_frames) noexcept {
            const auto made = split<S, Order>::from_spec(spec<S>(lower_corner, upper_corner), ramp_frames);
            if (!made) {
                return catenae::unexpected(made.error());
            }
            return catenae::chain(*made);
        }

    } // namespace bands

    /// The example's bus: three bands, a level a band and a dry signal inside each.
    struct three_bands {
        using type = example::three_bands_t;

        static type shipped() noexcept {
            return example::three_bands;
        }

        /// Crossovers at `lower` and `upper`, in cycles per sample, reached over `ramp_frames`; each
        /// band's level; and the share of every band that is dry. A state that runs on moves to them,
        /// the levels and the share over the example's 480 frames.
        static catenae::expected<type, catenae::status> make(double lower, double upper, double low, double mid,
                                                             double high, double dry, unsigned ramp_frames) noexcept {
            for (const double v : {low, mid, high, dry}) {
                if (!std::isfinite(v)) {
                    return catenae::unexpected(catenae::status::invalid_argument);
                }
            }
            const auto split = example::split_t::design_type::from_spec(bands::spec<float>(lower, upper), ramp_frames);
            if (!split) {
                return catenae::unexpected(split.error());
            }
            type bus = example::three_bands;
            catenae::apply_design<example::split>(bus, *split);
            example::set_level(example::band<example::low>(bus), static_cast<float>(low));
            example::set_level(example::band<example::mid>(bus), static_cast<float>(mid));
            example::set_level(example::band<example::high>(bus), static_cast<float>(high));
            example::set_dry(example::band<example::low>(bus), static_cast<float>(dry));
            example::set_dry(example::band<example::mid>(bus), static_cast<float>(dry));
            example::set_dry(example::band<example::high>(bus), static_cast<float>(dry));
            return bus;
        }
    };

    /// The crossover alone at order 4, in the form that ramps.
    struct split_lr4 {
        using type = catenae::chain<bands::split<float, 4>>;

        static type shipped() noexcept {
            return *make(bands::lower, bands::upper, 480);
        }

        /// Crossovers in cycles per sample, reached over `ramp_frames` by a state that runs on.
        static catenae::expected<type, catenae::status> make(double lower, double upper,
                                                             unsigned ramp_frames) noexcept {
            return bands::moving<float, 4>(lower, upper, ramp_frames);
        }
    };

    /// The same at order 8.
    struct split_lr8 {
        using type = catenae::chain<bands::split<float, 8>>;

        static type shipped() noexcept {
            return *make(bands::lower, bands::upper, 480);
        }

        /// Crossovers in cycles per sample, reached over `ramp_frames` by a state that runs on.
        static catenae::expected<type, catenae::status> make(double lower, double upper,
                                                             unsigned ramp_frames) noexcept {
            return bands::moving<float, 8>(lower, upper, ramp_frames);
        }
    };

    /// The same at order 4 in double, what the two in float are measured against.
    struct split_lr4_f64 {
        using type = catenae::chain<bands::split<double, 4>>;

        static type shipped() noexcept {
            return *make(bands::lower, bands::upper, 480);
        }

        /// Crossovers in cycles per sample, reached over `ramp_frames` by a state that runs on.
        static catenae::expected<type, catenae::status> make(double lower, double upper,
                                                             unsigned ramp_frames) noexcept {
            return bands::moving<double, 4>(lower, upper, ramp_frames);
        }
    };

    /// The crossover alone at order 4 in the static form.
    struct split_steps {
        using type = catenae::chain<bands::split<float, 4, catenae::redesign::steps>>;

        static type shipped() noexcept {
            return *make(bands::lower, bands::upper);
        }

        /// Crossovers in cycles per sample, which a state that runs on has from its next frame.
        static catenae::expected<type, catenae::status> make(double lower, double upper) noexcept {
            const auto made =
                bands::split<float, 4, catenae::redesign::steps>::from_spec(bands::spec<float>(lower, upper));
            if (!made) {
                return catenae::unexpected(made.error());
            }
            return catenae::chain(*made);
        }
    };

} // namespace catenae_c_types


CATENAE_C_DEFINE_SECTION(CATENAE_C_THREE_BANDS)
