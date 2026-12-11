/// @file lfo_sweep.cpp
/// @brief The C ABI's section for notebooks/lfo_sweep.ipynb: the filter of examples/lfo_sweep.h,
/// whose cutoff is a control, in float and in q31, each made from numbers over any range, and the
/// LFO that makes its control in float.
//
// Copyright 2026 Timothy Place

#include "lfo_sweep.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <utility>

#include "catenae/chain.h"
#include "catenae/expected.h"
#include "catenae/sample_format.h"
#include "catenae/svf.h"
#include "catenae/svf_controlled_design.h"
#include "catenae_c_definitions.h"

namespace catenae_c_types {

    namespace swept {

        template <typename Stage>
        constexpr auto chained(const Stage& s) noexcept {
            return catenae::chain(s);
        }

        template <typename Stage>
        using chained_t = decltype(chained(std::declval<Stage>()));

        /// The filter in S, two channels, one section, its cutoff a control.
        template <typename S>
        using filter_t = catenae::svf<S, 2, 1, catenae::svf_control::frequency>;

        /// A response by its number, as svf_response lists them: lowpass 0 to morph 9.
        inline bool response_of(int number, catenae::svf_response& out) noexcept {
            if (number < 0 || number > static_cast<int>(catenae::svf_response::morph)) {
                return false;
            }
            out = static_cast<catenae::svf_response>(number);
            return true;
        }

        /// The filter in S from its response's numbers, resting at `frequency`, over `lowest` to
        /// `highest` in cycles per sample, reached over `ramp_frames`.
        template <typename S>
        catenae::expected<chained_t<filter_t<S>>, catenae::status>
        made(int response, double frequency, double q, double lowest, double highest, unsigned ramp_frames) noexcept {
            using real = typename catenae::svf_spec<S>::real;
            catenae::svf_response which{};
            if (!response_of(response, which)) {
                return catenae::unexpected(catenae::status::invalid_argument);
            }
            const auto stage = filter_t<S>::from_spec(catenae::svf_spec<S>{}
                                                          .with_response(which)
                                                          .with_frequency(static_cast<real>(frequency))
                                                          .with_q(static_cast<real>(q))
                                                          .with_ramp_frames(ramp_frames),
                                                      catenae::svf_control_range<S>{}
                                                          .with_lowest_frequency(static_cast<real>(lowest))
                                                          .with_highest_frequency(static_cast<real>(highest)));
            if (!stage) {
                return catenae::unexpected(stage.error());
            }
            return chained(*stage);
        }

        /// A call of the filter's chain, its cutoff the values given, a frame each.
        template <typename Chain, typename S, typename In, typename Out, typename V>
        std::size_t run(const Chain& c, catenae::state_of<Chain>& st, catenae::workspace_of<Chain>& ws, In in, Out out,
                        const V* cutoff, std::size_t cutoff_values) noexcept {
            return c.process(
                st, ws, in, out,
                catenae::control<filter_t<S>, catenae::unit::frequency>(catenae::span<const V>(cutoff, cutoff_values)));
        }

    } // namespace swept

    /// The example's LFO: a tone of half a hertz, two octaves each way about 1 kHz, as a fraction
    /// of Nyquist a frame.
    struct lfo {
        using type = decltype(example::lfo);

        static type shipped() noexcept {
            return example::lfo;
        }

        /// A tone of `rate` cycles per sample, `depth` octaves each way about `centre` octaves from
        /// Nyquist.
        static catenae::expected<type, catenae::status> from_spec(double rate, double depth, double centre) noexcept {
            if (!(rate > 0.0 && rate < 0.5) || !std::isfinite(depth) || !std::isfinite(centre)) {
                return catenae::unexpected(catenae::status::out_of_range);
            }
            return catenae::emit{catenae::tone<float, 1>{rate, 1.0f}}
                   | catenae::gain<float, 1>{static_cast<float>(depth), 0}
                   | catenae::offset<float, 1>{static_cast<float>(centre)} | catenae::octaves_to_frequency<float>{};
        }
    };

    /// The example's filter: a low-pass at Q 4 on a stereo bus over 100 Hz to 8 kHz, its cutoff
    /// a fraction of Nyquist a frame.
    struct lfo_sweep {
        using type = swept::chained_t<example::lfo_filter_t>;

        static type shipped() noexcept {
            return swept::chained(example::lfo_filter);
        }

        static catenae::expected<type, catenae::status> from_spec(int response, double frequency, double q,
                                                                  double lowest, double highest,
                                                                  unsigned ramp_frames) noexcept {
            return swept::made<float>(response, frequency, q, lowest, highest, ramp_frames);
        }

        static std::size_t call(const type& c, catenae::state_of<type>& st, catenae::workspace_of<type>& ws,
                                catenae::span<const float> in, catenae::span<float> out, const float* cutoff,
                                std::size_t cutoff_values) noexcept {
            return swept::run<type, float>(c, st, ws, in, out, cutoff, cutoff_values);
        }
    };

    /// The same filter in q31, its cutoff a q31 word of Nyquist a frame; made from the example's
    /// spec and range until one is made.
    struct lfo_sweep_q31 {
        using type = swept::chained_t<swept::filter_t<catenae::q31>>;

        static type shipped() noexcept {
            return *from_spec(0, 1000.0 / 48000.0, 4.0, 100.0 / 48000.0, 8000.0 / 48000.0, 64);
        }

        static catenae::expected<type, catenae::status> from_spec(int response, double frequency, double q,
                                                                  double lowest, double highest,
                                                                  unsigned ramp_frames) noexcept {
            return swept::made<catenae::q31>(response, frequency, q, lowest, highest, ramp_frames);
        }

        static std::size_t call(const type& c, catenae::state_of<type>& st, catenae::workspace_of<type>& ws,
                                catenae::span<const std::int32_t> in, catenae::span<std::int32_t> out,
                                const std::int32_t* cutoff, std::size_t cutoff_values) noexcept {
            return swept::run<type, catenae::q31>(c, st, ws, in, out, cutoff, cutoff_values);
        }
    };

} // namespace catenae_c_types


CATENAE_C_DEFINE_SECTION(CATENAE_C_LFO_SWEEP)
