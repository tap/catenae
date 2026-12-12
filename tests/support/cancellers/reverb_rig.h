/// @file reverb_rig.h
/// @brief What the plate's rows measure: its impulse response, T30 and level, the stable gain a
/// loop with it allows, and the loops the rows close around it.
//
// Copyright 2026 Timothy Place
//
// Carried from MuTap's tests/support/reverb_rig.h at c6ce7a7 (NOTICE.md) over the battery's plate
// (dattorro_plate.h), where MuTap's ran its two FAUST plates, which are not carried: the impulse
// response and its truncation 90 dB down, the T30 by Schroeder's integration, the mix's level, and
// the bare loop's two limits, now taken from catenae's own transform of 2^20 points, its largest,
// where MuTap's grid was 2^21 to 2^22, so their last digits are catenae's. MuTap's rig is a
// `reverb_mix` behind the canceller; here it is the composition the cancellers' design gives
// (its 8.3), a fan-out, the dry path and the plate side by side, and a crossfade:
//
//   reverb_mix  = mix<S, 1, 2>{1, 1} | parallel<gain<S, 1> at 1, plate, by_caller> | mix<S, 2, 1>{dry, wet}
//   plate loop  = feedback_loop<canceller, mix<S, 3, 1>{0, K, 0} | reverb_mix, 512, Aux>
//
// The loops are MuTap's karaoke loop and its guard's, around a room of 1024 taps (the fixture's
// first 1024 at unit energy, through the loudspeaker's band) a round trip of D frames from the
// canceller's output, its microphone hearing the clipped feeds: the loop's FIFO holds them B - 1
// frames, so the room is driven D - (B - 1) frames behind them. The karaoke rows give the canceller
// the feed of D frames ago, as MuTap's loop gives it the loudspeaker's signal (a loop delay of
// D - B, 416 at S1); the guard's rows the feed of D - 32 frames ago, the direct path at tap 32 (a
// loop delay of D - B - 32, 384). MuTap's loop clips the reference with the loudspeaker; here the
// loop's references are its feeds unclipped, which differ only once a probe has howled. The bus
// gain's row runs the loop's hop by hand too (`hand_loop`), CAT-FEEDBACK-LOOP-002's order, with
// the bus gain or without it. Double precision, as MuTap's rows are.

#ifndef CATENAE_TESTS_SUPPORT_CANCELLERS_REVERB_RIG_H
#define CATENAE_TESTS_SUPPORT_CANCELLERS_REVERB_RIG_H

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "cancellers/closed_loop.h"
#include "cancellers/dattorro_plate.h"
#include "cancellers/howl_runs.h"
#include "cancellers/loop_battery.h"
#include "cancellers/rooms.h"
#include "catenae/canceller.h"
#include "catenae/feedback_loop.h"
#include "catenae/frequency_shifter.h"
#include "catenae/gain.h"
#include "catenae/howl_guard.h"
#include "catenae/mix.h"
#include "catenae/parallel.h"
#include "rooms/rir_cabin.h"
#include "rooms/rir_hall.h"
#include "rooms/rir_rehearsal.h"
#include "rooms/rir_studio.h"

namespace catenae_test {

    namespace cancellers {

        /// The rows' rate.
        inline constexpr std::uint32_t reverb_rate = 48000;

        /// The loops' hop.
        inline constexpr std::size_t reverb_hop = 64;

        /// The room's taps and the canceller's.
        inline constexpr std::size_t reverb_taps = 1024;

        /// The electrical round trip at S1: 10 ms.
        inline constexpr std::size_t reverb_s1 = 480;

        /// The loops' largest delay.
        inline constexpr std::size_t reverb_max_delay = 512;

        /// The plate at 48 kHz.
        template <typename S>
        using plate48 = dattorro_plate<S, reverb_rate>;


        /// The paper's plate at 48 kHz at `decay` and `damping`, its return `output`.
        template <typename S>
        plate_design<S> paper_plate(double decay, plate_return output = plate_return::left, double damping = 0.0005) {
            return plate_design<S>::paper(reverb_rate)
                .with_decay(static_cast<S>(decay))
                .with_damping(static_cast<S>(damping))
                .with_output(output);
        }


        /// The plate behind a crossfade: a fan-out, the dry path at unity beside the plate, and
        /// `dry` times the one and `wet` times the other.
        template <typename S, typename Plate>
        auto reverb_mix(const Plate& plate, S dry, S wet) {
            return catenae::mix<S, 1, 2>{{S(1), S(1)}, 0}
                   | catenae::parallel<catenae::gain<S, 1>, Plate, catenae::align::by_caller>{catenae::gain<S, 1>(S(1),
                                                                                                                  0),
                                                                                              plate}
                   | catenae::mix<S, 2, 1>{{dry, wet}, 0};
        }


        /// A loop's forward chain: the residual at the gain K, then the plate's mix.
        template <typename S>
        auto plate_forward(double gain_db, const plate_design<S>& design, double dry, double wet) {
            const S k = static_cast<S>(std::pow(10.0, gain_db / 20.0));
            return catenae::mix<S, 3, 1>{{S(0), k, S(0)}, 0} | catenae::mix<S, 1, 2>{{S(1), S(1)}, 0}
                   | catenae::parallel<catenae::gain<S, 1>, plate48<S>, catenae::align::by_caller>{catenae::gain<S, 1>(
                                                                                                       S(1), 0),
                                                                                                   plate48<S>(design)}
                   | catenae::mix<S, 2, 1>{{static_cast<S>(dry), static_cast<S>(wet)}, 0};
        }

        /// Its type.
        template <typename S>
        using plate_forward_type = decltype(plate_forward<S>(0.0, plate_design<S>::paper(reverb_rate), 1.0, 0.0));


        /// The library's frequency shifter of `shift_hz` at `rate`.
        template <typename S>
        catenae::frequency_shifter<S, 1> shifter_at(double rate, double shift_hz) {
            const auto made = catenae::frequency_shifter<S, 1>::from_spec(catenae::frequency_shifter_spec<S>{}
                                                                              .with_sample_rate(static_cast<S>(rate))
                                                                              .with_shift_hz(static_cast<S>(shift_hz)));
            if (!made) {
                ADD_FAILURE() << "no shifter of " << shift_hz << " Hz at " << rate;
                return catenae::frequency_shifter<S, 1>::from_spec(catenae::frequency_shifter_spec<S>{}).value();
            }
            return made.value();
        }


        /// MuTap's dry-only shift, its `shifted_dry_mix`: the crossfade with the dry path shifted, the
        /// plate fed the input unshifted, (1 - wet) s(x) + wet r(x) as `dry` s(x) + `wet` r(x).
        template <typename S, typename Plate>
        auto shifted_dry_mix(const Plate& plate, const catenae::frequency_shifter<S, 1>& shifter, S dry, S wet) {
            return catenae::mix<S, 1, 2>{{S(1), S(1)}, 0}
                   | catenae::parallel<catenae::frequency_shifter<S, 1>, Plate, catenae::align::by_caller>{shifter,
                                                                                                           plate}
                   | catenae::mix<S, 2, 1>{{dry, wet}, 0};
        }


        /// The plate's forward chains with a shift of `shift_hz`, MuTap's two topologies: the dry-only
        /// shift, the gain K and then the shifted dry mix; and the whole-bus shift, the gain K, the
        /// shifter in the decorrelator's slot, and then the plate's mix behind it.
        template <typename S>
        auto dry_shift_forward(double gain_db, const plate_design<S>& design, double dry, double wet, double shift_hz) {
            const S k = static_cast<S>(std::pow(10.0, gain_db / 20.0));
            return catenae::mix<S, 3, 1>{{S(0), k, S(0)}, 0}
                   | shifted_dry_mix(plate48<S>(design), shifter_at<S>(reverb_rate, shift_hz), static_cast<S>(dry),
                                     static_cast<S>(wet));
        }

        template <typename S>
        auto bus_shift_forward(double gain_db, const plate_design<S>& design, double dry, double wet, double shift_hz) {
            const S k = static_cast<S>(std::pow(10.0, gain_db / 20.0));
            return catenae::mix<S, 3, 1>{{S(0), k, S(0)}, 0} | shifter_at<S>(reverb_rate, shift_hz)
                   | catenae::mix<S, 1, 2>{{S(1), S(1)}, 0}
                   | catenae::parallel<catenae::gain<S, 1>, plate48<S>, catenae::align::by_caller>{catenae::gain<S, 1>(
                                                                                                       S(1), 0),
                                                                                                   plate48<S>(design)}
                   | catenae::mix<S, 2, 1>{{static_cast<S>(dry), static_cast<S>(wet)}, 0};
        }


        /// The gain K of a forward chain, from the next hop.
        template <typename S, typename Forward>
        void set_forward_gain(Forward& forward, double gain_db) {
            const S k = static_cast<S>(std::pow(10.0, gain_db / 20.0));
            catenae::apply_design<0>(forward, catenae::mix_design<S, 3, 1>{{S(0), k, S(0)}, 0u});
        }


        // ------------------------------------------------------------------ the plate's own

        /// The plate's impulse response at 48 kHz, its left and right returns.
        struct plate_response {
            std::vector<double> left;
            std::vector<double> right;
            bool                capped = false; ///< the tail had not fallen 90 dB by the cap
        };


        /// x through a plate from rest, in calls of `frames` frames.
        template <typename S, typename Plate>
        std::vector<S> plate_run(const Plate& plate, const std::vector<S>& x, std::size_t frames) {
            auto st = std::make_unique<typename Plate::state>();
            catenae::stage_traits<Plate>::reset(plate, *st);
            catenae::no_workspace ws{};
            std::vector<S>        y(x.size(), S(0));
            for (std::size_t i = 0; i < x.size(); i += frames) {
                const std::size_t b = std::min(frames, x.size() - i);
                static_cast<void>(
                    plate.run(*st, ws, catenae::span<const S>(x.data() + i, b), catenae::span<S>(y.data() + i, b)));
            }
            return y;
        }


        /// The plate of `design`'s impulse response, run for `cap_s` seconds in calls of 64 and
        /// cut one past the last frame where the larger return reaches its peak less 90 dB.
        inline plate_response plate_ir(const plate_design<double>& design, double cap_s = 20.0) {
            const auto          n = static_cast<std::size_t>(cap_s * static_cast<double>(design.sample_rate));
            std::vector<double> x(n, 0.0);
            plate_response      h;
            if (x.empty()) { // GCC's null-dereference analysis wants the size in sight
                return h;
            }
            x[0]        = 1.0;
            h.left      = plate_run(plate48<double>(design.with_output(plate_return::left)), x, reverb_hop);
            h.right     = plate_run(plate48<double>(design.with_output(plate_return::right)), x, reverb_hop);
            double peak = 0.0;
            for (std::size_t i = 0; i < n; ++i) {
                peak = std::max(peak, std::max(std::fabs(h.left[i]), std::fabs(h.right[i])));
            }
            const double thr = peak * std::pow(10.0, -90.0 / 20.0);
            std::size_t  len = 0;
            for (std::size_t i = n; i-- > 0;) {
                if (std::fabs(h.left[i]) >= thr || std::fabs(h.right[i]) >= thr) {
                    len = i + 1;
                    break;
                }
            }
            h.capped = len == n;
            h.left.resize(len);
            h.right.resize(len);
            return h;
        }


        /// A mono return of an impulse response: the left, the right or half their sum.
        inline std::vector<double> mono_return(const plate_response& h, plate_return which) {
            if (which == plate_return::left) {
                return h.left;
            }
            if (which == plate_return::right) {
                return h.right;
            }
            std::vector<double> m(h.left.size());
            for (std::size_t i = 0; i < m.size(); ++i) {
                m[i] = 0.5 * (h.left[i] + h.right[i]);
            }
            return m;
        }


        /// T30 by Schroeder's backward integration: a least-squares line through the energy decay
        /// curve from its first frame 5 dB down to its first 35 dB down, at 48 kHz.
        inline double t30_seconds(const std::vector<double>& h) {
            std::vector<double> edc(h.size());
            double              acc = 0.0;
            for (std::size_t i = h.size(); i-- > 0;) {
                acc += h[i] * h[i];
                edc[i] = acc;
            }
            const auto  db = [&](std::size_t i) { return 10.0 * std::log10(edc[i] / edc[0]); };
            std::size_t lo = 0;
            while (lo < h.size() && db(lo) > -5.0) {
                ++lo;
            }
            std::size_t hi = lo;
            while (hi < h.size() && db(hi) > -35.0) {
                ++hi;
            }
            double sx  = 0.0;
            double sy  = 0.0;
            double sxx = 0.0;
            double sxy = 0.0;
            for (std::size_t i = lo; i <= hi && i < h.size(); ++i) {
                const double t = static_cast<double>(i) / static_cast<double>(reverb_rate);
                const double y = db(i);
                sx += t;
                sy += y;
                sxx += t * t;
                sxy += t * y;
            }
            const auto   m     = static_cast<double>(hi - lo + 1);
            const double slope = (m * sxy - sx * sy) / (m * sxx - sx * sx); // dB a second
            return -60.0 / slope;
        }


        /// The mix's broadband level for a white input, dB: the energy of (1 - wet) delta + wet r.
        inline double mix_energy_db(const std::vector<double>& r, double wet) {
            double e = 0.0;
            for (std::size_t i = 0; i < r.size(); ++i) {
                double h = wet * r[i];
                if (i == 0) {
                    h += 1.0 - wet;
                }
                e += h * h;
            }
            return 10.0 * std::log10(e);
        }


        // -------------------------------------------------------------------- the bare loop
        //
        // The loop L(w) = K e^-jwd H(w) F(w) with no canceller, H = (1 - wet) + wet R the mix and F
        // a room: the bound -20 log10 max |H F|, any delay, and the exact limit, -20 log10 of the
        // largest positive real value of e^-jwd H F where its phase crosses 0, DC and Nyquist
        // where positive (closed_loop.h's exact_msg_db with a mix); a mix's cost is the dry limit
        // less the mix's. The crossings are interpolated linearly between the grid's bins.

        /// x's spectrum on an n-point grid, its n/2 + 1 bins of the exp(-i) sum.
        inline std::vector<std::complex<double>> reverb_spectrum(const std::vector<double>& x, std::size_t n) {
            const std::vector<catenae::complex<double>> bins = path_spectrum(x, n);
            std::vector<std::complex<double>>           out(bins.size());
            for (std::size_t k = 0; k < bins.size(); ++k) {
                const bool real = k == 0 || k + 1 == bins.size();
                out[k]          = {bins[k].re, real ? 0.0 : bins[k].im};
            }
            return out;
        }


        /// A loop's two limits, dB.
        struct loop_limits {
            double bound_db = 0.0;
            double exact_db = 0.0;
        };


        /// The two limits of e^-jwd H F, H = (1 - wet) + wet R, or 1 where R is null, every
        /// spectrum on one grid.
        inline loop_limits analytic_limits(const std::vector<std::complex<double>>& F,
                                           const std::vector<std::complex<double>>* R, double wet, std::size_t d) {
            const std::size_t half = F.size() - 1;
            const std::size_t n    = 2 * half;
            const auto        at   = [&](std::size_t k, double& magnitude) {
                std::complex<double> h = F[k];
                if (R != nullptr) {
                    h *= (1.0 - wet) + wet * (*R)[k];
                }
                const std::uint64_t m  = (std::uint64_t{k} * d) % n;
                const double        ph = -2.0 * loop_pi * static_cast<double>(m) / static_cast<double>(n);
                magnitude              = std::abs(h);
                return h * std::complex<double>(std::cos(ph), std::sin(ph));
            };
            double               a0   = 0.0;
            std::complex<double> l0   = at(0, a0);
            double               peak = a0;
            double               best = std::max(l0.real(), 0.0);
            for (std::size_t k = 0; k < half; ++k) {
                double                     a1 = 0.0;
                const std::complex<double> l1 = at(k + 1, a1);
                peak                          = std::max(peak, a1);
                if (std::signbit(l0.imag()) != std::signbit(l1.imag())) {
                    const double t = l0.imag() / (l0.imag() - l1.imag());
                    best           = std::max(best, l0.real() + t * (l1.real() - l0.real()));
                }
                l0 = l1;
            }
            best = std::max(best, l0.real()); // Nyquist
            return {-20.0 * std::log10(peak), -20.0 * std::log10(best)};
        }


        /// A room fixture as the bare-loop analysis reads it: its 4096 taps as stored, not through
        /// the loudspeaker's band. "studio", "rehearsal", "hall", or else the cabin.
        inline std::vector<double> fixture_4096(const std::string& name) {
            const float* f = rooms::cabin;
            if (name == "studio") {
                f = rooms::studio;
            }
            else if (name == "rehearsal") {
                f = rooms::rehearsal;
            }
            else if (name == "hall") {
                f = rooms::hall;
            }
            return {f, f + 4096};
        }


        /// The median of four, numpy's: the mean of the middle two.
        inline double median_of_four(std::vector<double> v) {
            if (v.size() != 4) { // GCC's null-dereference analysis wants the size in sight
                return std::numeric_limits<double>::quiet_NaN();
            }
            std::sort(v.begin(), v.end());
            return 0.5 * (v[1] + v[2]);
        }


        /// The smallest power of two at least x.
        inline std::size_t next_pow2(std::size_t x) {
            std::size_t n = 1;
            while (n < x) {
                n <<= 1U;
            }
            return n;
        }


        // ------------------------------------------------------------------------- the loops

        /// MuTap's karaoke room: a fixture's first 1024 taps at unit energy, through the
        /// loudspeaker's band.
        inline std::vector<double> reverb_room(const std::string& name) {
            const std::vector<double> whole = fixture_4096(name);
            std::vector<double>       f(whole.begin(), whole.begin() + reverb_taps);
            double                    energy = 0.0;
            for (const double v : f) {
                energy += v * v;
            }
            for (double& v : f) {
                v /= std::sqrt(energy);
            }
            return band_limited(f);
        }


        /// The room: a microphone hearing the loudspeaker through F, `delay` frames behind the
        /// feeds it is given, each clipped at the loudspeaker's limit of 1000.
        class plate_room {
          public:
            plate_room(std::vector<double> path, std::size_t delay, std::size_t frames)
            : m_path(std::move(path))
            , m_delay(delay)
            , m_pad(delay + m_path.size())
            , m_played(m_pad + frames, 0.0) {}

            /// The microphone over frames [t0, t0 + n): the near end x and the room.
            template <typename S>
            void hear(std::size_t t0, const double* x, std::size_t n, S* mic) const {
                const std::size_t taps = m_path.size();
                for (std::size_t i = 0; i < n; ++i) {
                    const double* at  = m_played.data() + m_pad + t0 + i - m_delay;
                    double        acc = 0.0;
                    for (std::size_t k = 0; k < taps; ++k) {
                        acc += m_path[k] * *(at - k);
                    }
                    mic[i] = static_cast<S>(x[i] + acc);
                }
            }

            /// The feeds of frames [t0, t0 + n) into the loudspeaker.
            template <typename S>
            void play(std::size_t t0, const S* feeds, std::size_t n) {
                for (std::size_t i = 0; i < n; ++i) {
                    double s = static_cast<double>(feeds[i]);
                    if (!(s >= -1000.0)) { // NaN too
                        s = -1000.0;
                    }
                    if (s > 1000.0) {
                        s = 1000.0;
                    }
                    m_played[m_pad + t0 + i] = s;
                }
            }

          private:
            std::vector<double> m_path;
            std::size_t         m_delay;
            std::size_t         m_pad;
            std::vector<double> m_played;
        };


        /// The karaoke rows' canceller: MuTap's `pem_afc` with the Kalman core behind the speech
        /// prewhitening at its defaults, 1024 taps at hop 64.
        template <typename S>
        using karaoke_canceller =
            catenae::canceller<S, 1, 1, reverb_hop, reverb_taps / reverb_hop, catenae::kalman, speech_whitening<S>>;

        /// The karaoke rows' naive canceller: MuTap's `partitioned_fdaf` at its defaults, 1024 taps at hop
        /// 64, no prewhitening.
        template <typename S>
        using naive_karaoke_canceller =
            catenae::canceller<S, 1, 1, reverb_hop, reverb_taps / reverb_hop, catenae::nlms>;


        /// The two cancellers at their defaults.
        template <typename S>
        karaoke_canceller<S> kalman_karaoke() {
            return karaoke_canceller<S>{
                karaoke_canceller<S>::design_type::from_table(kalman_defaults<S>(), speech_numbers<S>())};
        }

        template <typename S>
        naive_karaoke_canceller<S> naive_karaoke() {
            return naive_karaoke_canceller<S>{naive_karaoke_canceller<S>::design_type::from_table(nlms_defaults<S>())};
        }


        /// The karaoke loop: its canceller and a forward chain, the plate's and the Kalman core by
        /// default, no aux channel.
        template <typename S, typename Forward = plate_forward_type<S>, typename Canceller = karaoke_canceller<S>>
        using karaoke_loop = catenae::feedback_loop<Canceller, Forward, reverb_max_delay, 0>;


        /// The karaoke loop of `canceller` around `forward` at round trip `round_trip`, the canceller
        /// given the feed of that many frames ago, closed or open.
        template <typename S, typename Forward, typename Canceller = karaoke_canceller<S>>
        karaoke_loop<S, Forward, Canceller> make_karaoke_loop_around(std::size_t round_trip, bool closed,
                                                                     const Forward&   forward,
                                                                     const Canceller& canceller = kalman_karaoke<S>()) {
            using loop      = karaoke_loop<S, Forward, Canceller>;
            const S delay_s = static_cast<S>(static_cast<double>(round_trip - reverb_hop) / reverb_rate);
            const typename loop::spec_type spec{static_cast<S>(reverb_rate), delay_s, closed};
            return loop::from_spec(spec, canceller, forward).value();
        }


        /// The karaoke loop at round trip `round_trip`, closed or open, at the gain K, the plate of
        /// `design` behind `dry` and `wet`.
        template <typename S>
        karaoke_loop<S> make_karaoke_loop(std::size_t round_trip, bool closed, double gain_db,
                                          const plate_design<S>& design, double dry, double wet) {
            return make_karaoke_loop_around<S>(round_trip, closed, plate_forward<S>(gain_db, design, dry, wet));
        }


        /// A loop driven around a room from reset, hop by hop.
        template <typename Loop>
        class loop_driver {
          public:
            using loop_type  = Loop;
            using value_type = typename catenae::stage_traits<Loop>::input_port::value_type;
            using canceller_state =
                std::remove_reference_t<decltype(Loop::canceller_state(std::declval<typename Loop::state&>()))>;
            static constexpr std::size_t in_channels =
                catenae::stage_traits<Loop>::input_port::values_per_frame; // the microphone, then any aux

            /// The loop over the room `path` at round trip `round_trip`, for `hops` hops.
            loop_driver(const Loop& loop, std::vector<double> path, std::size_t round_trip, std::size_t hops)
            : m_loop(loop)
            , m_st(std::make_unique<typename Loop::state>())
            , m_ws(std::make_unique<typename Loop::workspace>())
            , m_room(std::move(path), round_trip - (reverb_hop - 1), hops * reverb_hop)
            , m_in(reverb_hop * in_channels, value_type(0))
            , m_out(reverb_hop, value_type(0))
            , m_mic(reverb_hop, value_type(0)) {
                m_loop.reset(*m_st);
            }

            /// The loop, to set a part's design between hops.
            Loop& loop() {
                return m_loop;
            }

            /// Its canceller's state.
            canceller_state& canceller() {
                return Loop::canceller_state(*m_st);
            }

            /// One hop of the near end x, and of the aux channel where there is one. @return the
            /// residual's RMS, the microphone less the estimate, infinite once not finite.
            double step(const double* x, const double* aux = nullptr) {
                const std::size_t t0 = m_hop * reverb_hop;
                m_room.hear(t0, x, reverb_hop, m_mic.data());
                for (std::size_t i = 0; i < reverb_hop; ++i) {
                    m_in[i * in_channels] = m_mic[i];
                    for (std::size_t a = 1; a < in_channels; ++a) {
                        m_in[i * in_channels + a] = aux != nullptr ? static_cast<value_type>(aux[i]) : value_type(0);
                    }
                }
                static_cast<void>(m_loop.run(*m_st, *m_ws, catenae::span<const value_type>(m_in.data(), m_in.size()),
                                             catenae::span<value_type>(m_out.data(), m_out.size())));
                m_room.play(t0, m_out.data(), reverb_hop);
                ++m_hop;
                double acc = 0.0;
                for (std::size_t i = 0; i < reverb_hop; ++i) {
                    const double e = static_cast<double>(m_mic[i]) - static_cast<double>(m_ws->between[i * 3 + 2]);
                    acc += e * e;
                }
                const double rms = std::sqrt(acc / static_cast<double>(reverb_hop));
                return std::isfinite(rms) ? rms : std::numeric_limits<double>::infinity();
            }

            /// The last hop's output, the feeds B - 1 frames before it.
            const std::vector<value_type>& output() const {
                return m_out;
            }

          private:
            Loop                                      m_loop;
            std::unique_ptr<typename Loop::state>     m_st;
            std::unique_ptr<typename Loop::workspace> m_ws;
            plate_room                                m_room;
            std::vector<value_type>                   m_in;
            std::vector<value_type>                   m_out;
            std::vector<value_type>                   m_mic;
            std::size_t                               m_hop = 0;
        };


        /// Whether the loop howls over the near end v from reset, its canceller's state `start`
        /// where one is given: a hop's residual at RMS 100, 40 dB over the unit near end.
        template <typename Loop>
        bool plate_loop_howls(const Loop& loop, const std::vector<double>& path, std::size_t round_trip,
                              const std::vector<double>& v, const typename loop_driver<Loop>::canceller_state* start) {
            const std::size_t hops = v.size() / reverb_hop;
            loop_driver<Loop> run(loop, path, round_trip, hops);
            if (start != nullptr) {
                run.canceller() = *start;
            }
            for (std::size_t b = 0; b < hops; ++b) {
                if (run.step(v.data() + b * reverb_hop) >= 100.0) {
                    return true;
                }
            }
            return false;
        }


        // ------------------------------------------------------------------ the karaoke protocol
        //
        // MuTap's (its karaoke_asg.h): the canceller converges in the loop for 1500 hops at the exact
        // limit less 6 dB, then the gain is bisected to 0.5 dB, each probe from the converged state
        // over a second seed of the material, a hop at 40 dB over the unit near end a howl; the dry
        // open loop is bisected on the same probe.

        /// A stable gain bisected to 0.5 dB between lo and hi, dB: lo where it howls at lo, else the
        /// largest gain probed that did not howl.
        template <typename Probe>
        double bisected_db(Probe howls_at, double lo, double hi) {
            if (howls_at(lo)) {
                return lo;
            }
            while (hi - lo > 0.5) {
                const double mid = 0.5 * (lo + hi);
                if (howls_at(mid)) {
                    hi = mid;
                }
                else {
                    lo = mid;
                }
            }
            return lo;
        }


        /// The stable gain, dB, of the loops `make(closed, k)` makes around `path` at round trip
        /// `round_trip`: converged for 1500 hops at the exact limit less 6 dB over v_conv, then
        /// bisected between lo and hi dB over the exact limit, each probe over v_probe from the
        /// converged state.
        template <typename Make>
        double converged_gain_db(Make make, const std::vector<double>& path, std::size_t round_trip, double exact,
                                 const std::vector<double>& v_conv, const std::vector<double>& v_probe, double lo,
                                 double hi) {
            using driver = loop_driver<decltype(make(true, 0.0))>;
            driver conv(make(true, exact - 6.0), path, round_trip, 1500);
            for (std::size_t blk = 0; blk < 1500; ++blk) {
                static_cast<void>(conv.step(v_conv.data() + blk * reverb_hop));
            }
            const auto start = std::make_unique<typename driver::canceller_state>(conv.canceller());
            return bisected_db(
                [&](double k) { return plate_loop_howls(make(true, k), path, round_trip, v_probe, start.get()); },
                exact + lo, exact + hi);
        }


        // ------------------------------------------------------------------- the bus gain's

        /// The guard's rows' canceller: the feedback preset with the guard over the library's detector.
        template <typename S>
        using bus_canceller = catenae::canceller<S, 1, 1, reverb_hop, reverb_taps / reverb_hop, catenae::kalman,
                                                 speech_whitening<S>, catenae::howl_guard<S, 1>>;

        /// Its loop: the plate's forward chain and an aux channel, the backing track.
        template <typename S>
        using bus_loop = catenae::feedback_loop<bus_canceller<S>, plate_forward_type<S>, reverb_max_delay, 1>;


        /// The guarded loop at round trip `round_trip`, the direct path at tap 32, at the gain K,
        /// the guard's cap `cap_db` under it, the plate of `design` behind `dry` and `wet`.
        template <typename S>
        bus_loop<S> make_bus_loop(std::size_t round_trip, double gain_db, double cap_db, const plate_design<S>& design,
                                  double dry, double wet) {
            using guard_spec = typename catenae::howl_guard<S, 1>::spec_type;
            const auto policy =
                catenae::howl_guard_policy<S>::defaults().with_capped(true).with_cap_db(static_cast<S>(cap_db));
            const auto spec =
                bus_canceller<S>::spec_type::feedback(static_cast<S>(reverb_rate), reverb_hop)
                    .with_guard(guard_spec::defaults().with_policy(policy).with_detector(harness_detector<S>()));
            const bus_canceller<S>       canceller = bus_canceller<S>::from_spec(spec).value();
            catenae::mix_design<S, 1, 1> aux{};
            aux.matrix[0]   = S(1);
            aux.ramp_frames = 0;
            const S delay_s = static_cast<S>(static_cast<double>(round_trip - reverb_hop - 32) / reverb_rate);
            const typename bus_loop<S>::spec_type loop_spec{static_cast<S>(reverb_rate), delay_s, aux, true};
            return bus_loop<S>::from_spec(loop_spec, canceller, plate_forward<S>(gain_db, design, dry, wet)).value();
        }


        /// A loop's hop by hand, CAT-FEEDBACK-LOOP-002's order: the feeds of B + d frames ago as
        /// the references, the canceller, Forward, the bus gain where `bus` is set, and the aux
        /// channel added at unity; the room hears the feeds a round trip after the canceller's
        /// output, the loop's FIFO and the room's delay together.
        template <typename Canceller, typename Forward>
        class hand_loop {
          public:
            using value_type = typename catenae::stage_traits<Canceller>::input_port::value_type;
            using c_state    = typename catenae::stage_traits<Canceller>::state;
            using c_work     = typename catenae::stage_traits<Canceller>::workspace;
            using f_state    = typename catenae::stage_traits<Forward>::state;
            using f_work     = typename catenae::stage_traits<Forward>::workspace;

            hand_loop(const Canceller& canceller, const Forward& forward, std::size_t loop_delay, bool bus,
                      std::vector<double> path, std::size_t round_trip, std::size_t hops)
            : m_canceller(canceller)
            , m_forward(forward)
            , m_back(reverb_hop + loop_delay)
            , m_bus(bus)
            , m_cs(std::make_unique<c_state>())
            , m_cw(std::make_unique<c_work>())
            , m_fs(std::make_unique<f_state>())
            , m_fw(std::make_unique<f_work>())
            , m_room(std::move(path), round_trip, hops * reverb_hop)
            , m_feeds(hops * reverb_hop, value_type(0))
            , m_into(2 * reverb_hop, value_type(0))
            , m_between(3 * reverb_hop, value_type(0))
            , m_forwarded(reverb_hop, value_type(0))
            , m_mic(reverb_hop, value_type(0)) {
                catenae::stage_traits<Canceller>::reset(m_canceller, *m_cs);
                catenae::stage_traits<Forward>::reset(m_forward, *m_fs);
            }

            /// Its forward chain, to set a stage's design between hops.
            Forward& forward() {
                return m_forward;
            }

            /// Its canceller's state.
            const c_state& canceller() const {
                return *m_cs;
            }

            /// One hop of the near end x and the aux channel; the feeds before the aux into
            /// `voice` and after it into `speaker`. @return the residual's RMS, the microphone less
            /// the estimate.
            double step(const double* x, const double* aux, value_type* voice, value_type* speaker) {
                const std::size_t t0 = m_hop * reverb_hop;
                m_room.hear(t0, x, reverb_hop, m_mic.data());
                for (std::size_t k = 0; k < reverb_hop; ++k) {
                    const std::size_t t = t0 + k;
                    m_into[2 * k]       = t >= m_back ? m_feeds[t - m_back] : value_type(0);
                    m_into[2 * k + 1]   = m_mic[k];
                }
                static_cast<void>(m_canceller.run(*m_cs, *m_cw,
                                                  catenae::span<const value_type>(m_into.data(), m_into.size()),
                                                  catenae::span<value_type>(m_between.data(), m_between.size())));
                static_cast<void>(m_forward.run(*m_fs, *m_fw,
                                                catenae::span<const value_type>(m_between.data(), m_between.size()),
                                                catenae::span<value_type>(m_forwarded.data(), m_forwarded.size())));
                const value_type* const gain = Canceller::bus_gain(*m_cs);
                double                  acc  = 0.0;
                for (std::size_t k = 0; k < reverb_hop; ++k) {
                    value_type f = m_forwarded[k];
                    if (m_bus) {
                        f = gain[k] * f;
                    }
                    voice[k]        = f;
                    speaker[k]      = f + static_cast<value_type>(aux[k]);
                    m_feeds[t0 + k] = speaker[k];
                    const double e  = static_cast<double>(m_mic[k]) - static_cast<double>(m_between[3 * k + 2]);
                    acc += e * e;
                }
                m_room.play(t0, speaker, reverb_hop);
                ++m_hop;
                const double rms = std::sqrt(acc / static_cast<double>(reverb_hop));
                return std::isfinite(rms) ? rms : std::numeric_limits<double>::infinity();
            }

          private:
            Canceller                m_canceller;
            Forward                  m_forward;
            std::size_t              m_back;
            bool                     m_bus;
            std::unique_ptr<c_state> m_cs;
            std::unique_ptr<c_work>  m_cw;
            std::unique_ptr<f_state> m_fs;
            std::unique_ptr<f_work>  m_fw;
            plate_room               m_room;
            std::vector<value_type>  m_feeds; ///< every feed so far, the aux in it
            std::vector<value_type>  m_into;
            std::vector<value_type>  m_between;
            std::vector<value_type>  m_forwarded;
            std::vector<value_type>  m_mic;
            std::size_t              m_hop = 0;
        };

    } // namespace cancellers

} // namespace catenae_test

#endif // CATENAE_TESTS_SUPPORT_CANCELLERS_REVERB_RIG_H
