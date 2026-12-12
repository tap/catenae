/// @file test_iir_measure.h
/// @brief What the recursive stages' and the guard band filter's own measurements share
/// (tests/test_iir_quality.cpp and its siblings): a chain run from rest, tones, noise and
/// full-scale drives in each format, and the response and group delay of an impulse response.
//
// Copyright 2026 Timothy Place
//
// The signals are SampleRateTap's (rational/tests/support/iir_signals.h and test_iir_stage.cpp at
// 4496888), so a number measured here stands beside the one SampleRateTap's battery printed. A
// fixed format is driven and read by its storage: int16_t as Q0.15 and int32_t as Q0.31, which is
// how the recursive stages run Q4.27 too (Q31's arithmetic on the same words).

#ifndef CATENAE_TESTS_TEST_IIR_MEASURE_H
#define CATENAE_TESTS_TEST_IIR_MEASURE_H

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <memory>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/chain.h"
#include "catenae/guard_band.h"
#include "catenae/narrow.h"
#include "catenae/profile.h"
#include "catenae/span.h"
#include "catenae/stage_traits.h"
#include "catenae_test/analysis.h"

namespace catenae_test {

    namespace iir_measure {

        namespace an = catenae_test::analysis;

        /// Full scale of a storage type: 2^15, 2^31, or 1 floating.
        template <typename V>
        constexpr double full_scale =
            std::is_floating_point<V>::value ? 1.0 : (sizeof(V) == 2 ? 32768.0 : 2147483648.0);

        /// A stored value in units of full scale.
        template <typename V>
        double to_unit(V v) {
            return an::to_fraction(v);
        }

        /// A count as printf's %u takes it: newlib's printf on the bare-metal legs parses no %zu,
        /// MSVC refuses a size_t narrowed without a cast, and where size_t is unsigned a cast written
        /// at the call is one GCC calls useless.
        inline unsigned printable(std::size_t n) noexcept {
            return static_cast<unsigned>(n);
        }

        /// v of full scale as V: rounded and saturated in a fixed format.
        template <typename V>
        V from_unit(double v) {
            if constexpr (std::is_floating_point<V>::value) {
                return static_cast<V>(v);
            }
            else {
                return catenae::round_sat<V>(v * full_scale<V>);
            }
        }

        /// 20 log10 of an amplitude ratio, floored far below any measurement.
        inline double db(double v) {
            return 20.0 * std::log10(std::max(v, 1e-300));
        }

        /// amp sin(2 pi f i), f in cycles per frame.
        template <typename V>
        std::vector<V> sine(std::size_t frames, double f, double amp) {
            std::vector<V> x(frames);
            for (std::size_t i = 0; i < frames; ++i) {
                x[i] = from_unit<V>(amp * std::sin(2.0 * an::pi * f * static_cast<double>(i)));
            }
            return x;
        }

        /// Deterministic xorshift noise at `peak` of full scale: SampleRateTap's.
        template <typename V>
        std::vector<V> noise(std::size_t values, std::uint32_t seed, double peak = 0.9) {
            std::vector<V> x(values);
            std::uint32_t  s = seed;
            for (V& v : x) {
                s ^= s << 13;
                s ^= s >> 17;
                s ^= s << 5;
                v = from_unit<V>(peak * (static_cast<double>(s % 65536u) - 32768.0) / 32768.0);
            }
            return x;
        }

        /// The headroom drives of one channel: full-scale square waves of seven periods, then a
        /// sine at +12 dB clipped to full scale at each of `sines`.
        template <typename V>
        std::vector<std::vector<V>> full_scale_drives(std::size_t frames, const std::vector<double>& sines) {
            std::vector<std::vector<V>> out;
            for (const std::size_t period : {std::size_t{2}, std::size_t{3}, std::size_t{4}, std::size_t{6},
                                             std::size_t{10}, std::size_t{40}, std::size_t{400}}) {
                std::vector<V> x(frames);
                for (std::size_t i = 0; i < frames; ++i) {
                    x[i] = (i % period) < (period + 1) / 2 ? from_unit<V>(1.0) : from_unit<V>(-1.0);
                }
                out.push_back(x);
            }
            for (const double f : sines) {
                std::vector<V> x(frames);
                for (std::size_t i = 0; i < frames; ++i) {
                    const double v = 4.0 * std::sin(2.0 * an::pi * f * static_cast<double>(i));
                    x[i]           = from_unit<V>(std::min(1.0, std::max(-1.0, v)));
                }
                out.push_back(x);
            }
            return out;
        }

        /// One instance of a chain from rest: its configuration and its memory.
        template <typename Chain>
        class instance {
          public:
            using in_value                            = typename Chain::input_port::value_type;
            using out_value                           = typename Chain::output_port::value_type;
            static constexpr std::size_t in_channels  = Chain::input_port::values_per_frame;
            static constexpr std::size_t out_channels = Chain::output_port::values_per_frame;

            instance() {
                reset();
            }

            void reset() {
                m_chain.reset(m_memory->state);
            }

            const Chain& chain() const {
                return m_chain;
            }

            catenae::state_of<Chain>& state() {
                return m_memory->state;
            }

            /// What the next `frames` write.
            std::size_t outputs_for(std::size_t frames) const {
                return m_chain.outputs_for(m_memory->state, frames);
            }

            /// `frames` of in through the chain's checked entry; the frames written.
            std::size_t process(const in_value* in, std::size_t frames, out_value* out) {
                const std::size_t room = outputs_for(frames);
                return m_chain.process(*m_memory, catenae::span<const in_value>(in, frames * in_channels),
                                       catenae::span<out_value>(out, room * out_channels));
            }

            /// A whole stream in one call.
            std::vector<out_value> run(const std::vector<in_value>& x) {
                const std::size_t      frames = x.size() / in_channels;
                std::vector<out_value> y(outputs_for(frames) * out_channels);
                const std::size_t      made = process(x.data(), frames, y.data());
                EXPECT_EQ(made * out_channels, y.size());
                return y;
            }

            /// `frames` of zeros; what they write.
            std::vector<out_value> run_zeros(std::size_t frames) {
                return run(std::vector<in_value>(frames * in_channels, in_value{}));
            }

            /// `frames` of zeros, a buffer of 256 at a time, their output dropped: a double
            /// recursion's tail runs to tens of thousands of frames, more than a target's heap.
            void skip_zeros(std::size_t frames) {
                constexpr std::size_t       block = 256;
                const std::vector<in_value> zeros(block * in_channels, in_value{});
                std::vector<out_value>      sink;
                for (std::size_t at = 0; at < frames; at += block) {
                    const std::size_t take = std::min(block, frames - at);
                    sink.resize(outputs_for(take) * out_channels);
                    static_cast<void>(process(zeros.data(), take, sink.data()));
                }
            }

          private:
            const Chain                                m_chain{};
            std::unique_ptr<catenae::memory_of<Chain>> m_memory = std::make_unique<catenae::memory_of<Chain>>();
        };

        /// A chain's response to a unit impulse over `frames` input frames, in double.
        template <typename Chain>
        std::vector<double> impulse_response(std::size_t frames) {
            instance<Chain>     c;
            std::vector<double> x(frames * instance<Chain>::in_channels, 0.0);
            if (!x.empty()) {
                x.front() = 1.0;
            }
            return c.run(x);
        }

        /// The most a drive within full scale leaves after a mono double stage's practical tail: at
        /// each output past it, the sum of the magnitudes of what each frame of the drive adds,
        /// which a drive of their signs attains. The drive is two tails long, so what an older
        /// frame would add is a millionth of what the tail leaves, and its frames' contributions
        /// are the stage's responses to an impulse at each frame of a cycle (`Cycle` inputs, which
        /// write `Outputs` frames), a later cycle's delayed by whole cycles.
        template <typename Stage, std::size_t Cycle, std::size_t Outputs>
        double worst_after_the_practical_tail() {
            using chain                            = catenae::chain<Stage>;
            const std::size_t                tail  = Stage::practical_tail_frames();
            const std::size_t                drive = (2 * tail + Cycle - 1) / Cycle * Cycle;
            const std::size_t                from  = Stage::outputs_from_rest(drive + tail);
            std::vector<std::vector<double>> response;
            for (std::size_t p = 0; p < Cycle; ++p) {
                instance<chain>     c;
                std::vector<double> x(drive + tail + 64 * Cycle, 0.0);
                x[p] = 1.0;
                response.push_back(c.run(x));
            }
            double worst = 0.0;
            for (std::size_t j = from; j < response.front().size(); ++j) {
                double sum = 0.0;
                for (std::size_t i = 0; i < drive; ++i) {
                    sum += std::fabs(response[i % Cycle][j - i / Cycle * Outputs]);
                }
                worst = std::max(worst, sum);
            }
            return worst;
        }

        /// The DTFT of a sequence at f, cycles per frame.
        inline std::complex<double> dtft(const std::vector<double>& h, double f) {
            std::complex<double>       acc{0.0, 0.0};
            const std::complex<double> w = std::polar(1.0, -2.0 * an::pi * f);
            std::complex<double>       e{1.0, 0.0};
            for (const double v : h) {
                acc += v * e;
                e *= w;
            }
            return acc;
        }

        /// The group delay of a sequence at f (cycles per frame), in frames.
        inline double group_delay(const std::vector<double>& h, double f) {
            std::complex<double> num{0.0, 0.0};
            std::complex<double> den{0.0, 0.0};
            for (std::size_t n = 0; n < h.size(); ++n) {
                const std::complex<double> e = std::polar(1.0, -2.0 * an::pi * f * static_cast<double>(n));
                den += h[n] * e;
                num += static_cast<double>(n) * h[n] * e;
            }
            return std::real(num / den);
        }

        /// The level of the tone at f in x from frame `from`, in dB re `reference`.
        inline double tone_db(const std::vector<double>& x, std::size_t from, double f, double reference) {
            const an::view<double> tail{x.data() + from, x.size() - from};
            return db(an::fit_sine(tail, f).amplitude / reference);
        }

        /// The largest magnitude among a state's joints, as a double.
        template <typename Joints>
        double peak_of(const Joints& joints) {
            double peak = 0.0;
            for (const auto j : joints) {
                peak = std::max(peak, std::fabs(static_cast<double>(j)));
            }
            return peak;
        }

        /// One unit of a fixed stage's joints, Q2.29 behind int16_t and Q2.60 behind int32_t.
        template <typename V>
        constexpr double joint_unit = sizeof(V) == 2 ? 536870912.0 : 1152921504606846976.0;

        /// The rail a fixed output saturates at on the side of v.
        template <typename V>
        constexpr V rail(double v) {
            return v > 0.0 ? std::numeric_limits<V>::max() : std::numeric_limits<V>::min();
        }

        /// A profile's name, as the pages write it.
        template <typename Profile>
        constexpr const char* profile_name =
            std::is_same<Profile, catenae::super_economy>::value
                ? "super_economy"
                : (std::is_same<Profile, catenae::economy>::value
                       ? "economy"
                       : (std::is_same<Profile, catenae::balanced>::value ? "balanced" : "transparent"));

        /// A profile's passband edge p, a fraction of the low rate.
        template <typename Profile>
        constexpr double passband_of =
            static_cast<double>(Profile::passband.up) / static_cast<double>(Profile::passband.down);

        /// One of the guard band filter's settings: the half-band it serves and the profile.
        template <catenae::half_band_kind Kind, typename Profile>
        struct guard_setting {
            using profile = Profile;

            /// The filter of one channel in S, in a form.
            template <typename S, catenae::guard_phase Form>
            using filter = catenae::guard_band<S, 1, Kind, Profile, Form>;

            static constexpr catenae::half_band_kind kind           = Kind;
            static constexpr double                  attenuation_db = static_cast<double>(Profile::attenuation_db);
            static constexpr double                  passband       = passband_of<Profile>;
            static constexpr const char*             name           = profile_name<Profile>;
            static constexpr unsigned                order = filter<double, catenae::guard_phase::nonlinear>::order;
        };

        /// fn(setting) at the six settings with an order of their own, in SampleRateTap's order:
        /// super_economy at orders 5 and 7, economy and balanced at 7, transparent at 7 and 11.
        template <typename Fn>
        void for_each_guard_setting(Fn&& fn) {
            using k = catenae::half_band_kind;
            fn(guard_setting<k::nonlinear, catenae::super_economy>{});
            fn(guard_setting<k::fir, catenae::super_economy>{});
            fn(guard_setting<k::fir, catenae::economy>{});
            fn(guard_setting<k::fir, catenae::balanced>{});
            fn(guard_setting<k::nonlinear, catenae::transparent>{});
            fn(guard_setting<k::fir, catenae::transparent>{});
        }

        // ---- What a tail leaves ------------------------------------------------------------------

        /// The largest drive, in full scales, after which a recursive stage's tail leaves its
        /// card's residue where nothing flushes to zero: 10^30 in float and 10^290 in double. The
        /// tail is counted from the format's largest value, and a drive within about 2^20 of it
        /// (2^50 in double) leaves the subnormals none of the decay they take.
        template <typename V>
        constexpr V largest_held_drive() noexcept {
            if constexpr (sizeof(V) == sizeof(float)) {
                return 1e30F;
            }
            else {
                return 1e290;
            }
        }

        /// A drive past it, near the format's largest value: 10^34 in float and 10^296 in double.
        template <typename V>
        constexpr V drive_past_the_limit() noexcept {
            if constexpr (sizeof(V) == sizeof(float)) {
                return 1e34F;
            }
            else {
                return 1e296;
            }
        }

        /// |x| in units of V's smallest subnormal, read from its bits: under flush-to-zero the
        /// processor reads a subnormal operand as zero, and a measurement of what is left must not.
        template <typename V>
        double in_subnormals(V x) {
            using bits           = std::conditional_t<sizeof(V) == sizeof(std::uint32_t), std::uint32_t, std::uint64_t>;
            constexpr int digits = std::numeric_limits<V>::digits; // 24 or 53: the fraction is one fewer
            constexpr int exponent = static_cast<int>(8 * sizeof(V)) - digits;
            bits          b        = 0;
            std::memcpy(&b, &x, sizeof(V));
            const bits fraction = b & ((bits{1} << (digits - 1)) - 1);
            const int  biased   = static_cast<int>((b >> (digits - 1)) & ((bits{1} << exponent) - 1));
            if (biased == 0) {
                return static_cast<double>(fraction);
            }
            return std::ldexp(static_cast<double>(fraction | (bits{1} << (digits - 1))), biased - 1);
        }

        /// `x` through one channel of a stage from the state as it stands; what it writes.
        template <typename Stage>
        std::vector<typename Stage::input_port::value_type>
        feed(const Stage& stage, typename Stage::state& st,
             const std::vector<typename Stage::input_port::value_type>& x) {
            using v = typename Stage::input_port::value_type;
            typename Stage::workspace ws{};
            std::vector<v>            y(Stage::outputs_for(st, x.size()));
            const std::size_t made = stage.run(st, ws, catenae::span<const v>(x.data(), x.size()), catenae::span<v>(y));
            EXPECT_EQ(made, y.size());
            return y;
        }

        /// What a tail leaves, in units of the format's smallest subnormal.
        struct residue {
            double joints = 0.0; ///< the largest joint
            double output = 0.0; ///< the largest of the next 96 frames' outputs
        };

        /// A step of `level` for 401 frames, the stage's tail of zeros a buffer at a time (a double
        /// recursion's runs to tens of thousands of frames, more than a target's heap), then 96
        /// frames more: the largest joint at either end of them and the largest value they write.
        template <typename Stage>
        residue after_the_tail(typename Stage::input_port::value_type level) {
            using v                     = typename Stage::input_port::value_type;
            constexpr std::size_t block = 768;
            const Stage           stage{};
            const auto            st = std::make_unique<typename Stage::state>();
            catenae::stage_traits<Stage>::reset(stage, *st);
            static_cast<void>(feed(stage, *st, std::vector<v>(401, level)));
            for (std::size_t at = 0; at < Stage::tail_frames(); at += block) {
                static_cast<void>(feed(stage, *st, std::vector<v>(std::min(block, Stage::tail_frames() - at), v{0})));
            }
            residue r;
            for (const v j : st->joints) {
                r.joints = std::max(r.joints, in_subnormals(j));
            }
            for (const v e : feed(stage, *st, std::vector<v>(96, v{0}))) {
                r.output = std::max(r.output, in_subnormals(e));
            }
            for (const v j : st->joints) {
                r.joints = std::max(r.joints, in_subnormals(j));
            }
            return r;
        }

    } // namespace iir_measure

} // namespace catenae_test

#endif // CATENAE_TESTS_TEST_IIR_MEASURE_H
