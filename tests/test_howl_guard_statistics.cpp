/// @file test_howl_guard_statistics.cpp
/// @brief A guarded canceller's two statistics, A' and D: the guard's shadow beside the main path,
/// A' exactly 1 at reset, falling on a cold start and not on a held note, D rising on a walk; and the
/// guarded design, its events at a split, the stage's generic checks and its size.
//
// Copyright 2026 Timothy Place
//
// MuTap's tests/test_convergence_stats.cpp at c6ce7a7 (NOTICE.md), through a guarded canceller:
// MuTap's `pem_afc` on its Kalman core at its defaults is `canceller<S, 1, 1, 64, 16, kalman,
// speech_prewhitening<S, 16, 400, 1024>, howl_guard<S, 1, mutap_detector<S>>>`, its shadow the
// guard's, and its loop the phase 0 experiment's (block 64, a forward delay of 480 frames at 48 kHz,
// y = v + F u in double by partitioned convolution, two paths sharing one speaker history, u =
// clip(G e(n - 480) + aux), G the exact-Nyquist bound less 6 dB, every path a room through the
// loudspeaker's band). In the loop the guard's policy ducks by 0 dB, so its gains are exactly 1 and
// the loop is MuTap's: the first test proves it bit for bit against a canceller with neither a guard
// nor a shadow, as MuTap's proves its shadow invisible. The guard reads A' and D as the canceller
// computes them, and each scene reads them from the guard's reading. Each scene's name and levels
// are MuTap's, and its comment gives MuTap's numbers beside this test's. Built with
// CATENAE_TEST_CLAIMS a scene is MuTap's median over its seeds 1 to 3; built without it, its canary
// is seed 1, the claim's levels on one seed. The loop's scenes are the hosted legs' (a near end of
// 4 s in double, and a transform of 2^20 for the bound, whose grid MuTap's takes at 2^22); the
// rest runs on every leg, its 200-block runs where the canceller's long checks do.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <limits>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "cancellers/battery.h"
#include "cancellers/howl_detector.h"
#include "cancellers/loop_battery.h"
#include "cancellers/loudspeaker_band.h"
#include "catenae/canceller.h"
#include "catenae/fft.h"
#include "catenae/howl_guard.h"
#include "catenae_test/check_trap.h"
#include "catenae_test/harness.h"
#include "rooms/rir_cabin.h"
#include "rooms/rir_rehearsal.h"
#include "rooms/rir_studio.h"

namespace {

    namespace cn = catenae_test::cancellers;
    using catenae::status;

    constexpr std::size_t k_block = 64;
    constexpr std::size_t k_parts = 16; ///< 1024 taps
    constexpr double      k_fs    = 48000.0;

    template <typename S, std::size_t Mics = 1>
    using guard_of = catenae::howl_guard<S, Mics, catenae_test::mutap_detector<S>>;

    /// MuTap's `pem_afc` on its Kalman core, guarded.
    template <typename S>
    using guarded_pem =
        catenae::canceller<S, 1, 1, k_block, k_parts, catenae::kalman, cn::speech_whitening<S>, guard_of<S>>;

    /// The same with neither a guard nor a shadow: MuTap's with its shadow off.
    template <typename S>
    using bare_pem =
        catenae::canceller<S, 1, 1, k_block, k_parts, catenae::kalman, cn::speech_whitening<S>, catenae::no_guard, 0>;

    /// The guarded Kalman core without prewhitening.
    template <typename S>
    using guarded_core =
        catenae::canceller<S, 1, 1, k_block, k_parts, catenae::kalman, catenae::no_prewhitening, guard_of<S>>;

    /// A guarded canceller small enough for the harness: blocks of 16, 3 partitions.
    template <typename S>
    using small_guarded = catenae::canceller<S, 1, 1, 16, 3, catenae::kalman, catenae::no_prewhitening, guard_of<S>>;


    /// The guard of `spec` at 48 kHz and blocks of `block`.
    template <typename S>
    guard_of<S> made(const typename guard_of<S>::spec_type& spec  = guard_of<S>::spec_type::defaults(),
                     std::size_t                            block = k_block) {
        const auto g = guard_of<S>::make(spec, static_cast<S>(k_fs), block);
        EXPECT_TRUE(g.has_value()) << "the guard's make() refused a spec the test means to run";
        return g.value();
    }


    const char* format_name(float) {
        return "float";
    }

    const char* format_name(double) {
        return "double";
    }


#if CATENAE_TEST_CANCELLER_LONG && !defined(CATENAE_TEST_EMULATED)

    /// The same without a guard or a shadow.
    template <typename S>
    bare_pem<S> bare() {
        return bare_pem<S>{bare_pem<S>::design_type::from_table(cn::kalman_defaults<S>(), cn::speech_numbers<S>())};
    }


    /// Whether x is a zero of either sign.
    template <typename S>
    bool is_zero(S x) {
        return std::fpclassify(x) == FP_ZERO;
    }


    const char* mode_name(catenae::howl_guard_mode m) {
        switch (m) {
        case catenae::howl_guard_mode::arming:
            return "arming";
        case catenae::howl_guard_mode::open:
            return "open";
        case catenae::howl_guard_mode::open_capped:
            return "open under the cap";
        case catenae::howl_guard_mode::ducked:
            return "ducked";
        case catenae::howl_guard_mode::releasing:
            return "releasing";
        case catenae::howl_guard_mode::latched:
            return "latched";
        }
        return "?";
    }

#endif


#if CATENAE_TEST_CANCELLER_LONG

    /// The guard at its defaults, its policy ducking by 0 dB everywhere: its gains are exactly 1.
    template <typename S>
    guard_of<S> transparent_guard() {
        const auto policy =
            catenae::howl_guard_policy<S>::defaults().with_arming_duck_db(S(0)).with_duck_db(S(0)).with_strike_db(S(0));
        return made<S>(guard_of<S>::spec_type::defaults().with_policy(policy));
    }


    /// MuTap's `pem_afc` on the Kalman core at its defaults, its guard transparent.
    template <typename S>
    guarded_pem<S> transparent_pem() {
        return guarded_pem<S>{guarded_pem<S>::design_type::from_table(cn::kalman_defaults<S>(), cn::speech_numbers<S>(),
                                                                      transparent_guard<S>())};
    }


    /// 10 log10 x.
    double db10(double x) {
        return 10.0 * std::log10(x);
    }

#endif


    // --------------------------------------------------------------------------- the loop

#if CATENAE_TEST_CANCELLER_LONG && !defined(CATENAE_TEST_EMULATED)

    constexpr std::size_t k_delay   = 480;         ///< the forward delay, 10 ms
    constexpr std::size_t k_n       = 2 * k_block; // the convolution's transform
    constexpr std::size_t k_bins    = k_n / 2 + 1; // its spectrum's
    constexpr std::size_t k_no_swap = std::numeric_limits<std::size_t>::max();

    /// A room through the loudspeaker's band and its exact-Nyquist bound at the loop's delay.
    struct room {
        std::vector<double> f;
        double              msg_db;
        const char*         name;
    };

    room make_room(const float* rir, std::size_t taps, const char* name) {
        room r;
        r.f      = cn::loudspeaker_band(rir, taps);
        r.msg_db = cn::exact_msg_db(r.f, k_delay);
        r.name   = name;
        return r;
    }

    const room& studio() {
        static const room r = make_room(catenae_test::rooms::studio, catenae_test::rooms::studio_taps, "studio");
        return r;
    }

    const room& cabin() {
        static const room r = make_room(catenae_test::rooms::cabin, catenae_test::rooms::cabin_taps, "cabin");
        return r;
    }

    const room& rehearsal() {
        static const room r =
            make_room(catenae_test::rooms::rehearsal, catenae_test::rooms::rehearsal_taps, "rehearsal");
        return r;
    }


    /// Uniformly partitioned overlap-save convolution of the speaker's stream with either of two
    /// fixed paths in double, sharing one delay line, so a swap of paths at a block keeps the
    /// speaker's history (MuTap's `path_conv`, over catenae's transform).
    class path_conv {
      public:
        using complex = catenae::complex<double>;

        path_conv(const std::vector<double>& f1, const std::vector<double>& f2)
        : m_parts((std::max(f1.size(), f2.size()) + k_block - 1) / k_block)
        , m_storage(catenae::fft_workspace_size<double>(k_n))
        , m_plan(planned(m_storage))
        , m_scratch(catenae::fft_scratch_size<double>(k_n))
        , m_fdl(m_parts * k_bins, complex{0.0, 0.0})
        , m_acc(k_bins, complex{0.0, 0.0})
        , m_head(m_parts - 1) {
            for (const std::vector<double>* p : {&f1, &f2}) {
                std::vector<complex> h(m_parts * k_bins, complex{0.0, 0.0});
                for (std::size_t q = 0; q < m_parts; ++q) {
                    complex* t = &h[q * k_bins];
                    for (std::size_t i = 0; i < k_block; ++i) {
                        const std::size_t j  = q * k_block + i;
                        double&           at = (i % 2 == 0) ? t[i / 2].re : t[i / 2].im;
                        at                   = j < p->size() ? (*p)[j] : 0.0;
                    }
                    forward(t);
                }
                m_h.push_back(std::move(h));
            }
        }

        /// The speaker's next block.
        template <typename S>
        void push(const S* u) {
            for (std::size_t i = 0; i < k_block; ++i) {
                m_in[i]           = m_in[i + k_block];
                m_in[i + k_block] = static_cast<double>(u[i]);
            }
            m_head     = (m_head + 1) % m_parts;
            complex* f = &m_fdl[m_head * k_bins];
            for (std::size_t i = 0; i < k_n / 2; ++i) {
                f[i] = complex{m_in[2 * i], m_in[2 * i + 1]};
            }
            f[k_n / 2] = complex{0.0, 0.0};
            forward(f);
        }

        /// The block the speaker's history makes through path `path`, 0 or 1.
        void output(std::size_t path, double* y) {
            std::fill(m_acc.begin(), m_acc.end(), complex{0.0, 0.0});
            for (std::size_t q = 0; q < m_parts; ++q) {
                const complex* x = &m_fdl[((m_head + m_parts - q) % m_parts) * k_bins];
                const complex* h = &m_h[path][q * k_bins];
                for (std::size_t k = 0; k < k_bins; ++k) {
                    m_acc[k].re += x[k].re * h[k].re - x[k].im * h[k].im;
                    m_acc[k].im += x[k].re * h[k].im + x[k].im * h[k].re;
                }
            }
            const int    e     = m_plan.inverse(catenae::span<complex>(m_acc.data(), m_acc.size()),
                                                catenae::span<scratch>(m_scratch.data(), m_scratch.size()));
            const double scale = std::ldexp(1.0, e) / static_cast<double>(k_n);
            for (std::size_t i = 0; i < k_block; ++i) {
                const std::size_t n = i + k_block;
                y[i]                = scale * ((n % 2 == 0) ? m_acc[n / 2].re : m_acc[n / 2].im);
            }
        }

      private:
        using scratch = catenae::fft_plan<double>::scratch_type;

        static catenae::fft_plan<double> planned(std::vector<double>& storage) {
            return *catenae::fft_plan<double>::from_spec(catenae::fft_spec{k_n},
                                                         catenae::span<double>(storage.data(), storage.size()));
        }

        void forward(complex* frame) {
            m_plan.forward(catenae::span<complex>(frame, k_bins),
                           catenae::span<scratch>(m_scratch.data(), m_scratch.size()));
        }

        std::size_t                       m_parts;
        std::vector<double>               m_storage;
        catenae::fft_plan<double>         m_plan;
        std::vector<scratch>              m_scratch;
        std::vector<double>               m_in = std::vector<double>(k_n, 0.0);
        std::vector<complex>              m_fdl;
        std::vector<std::vector<complex>> m_h;
        std::vector<complex>              m_acc;
        std::size_t                       m_head;
    };


    /// The phase 0 experiment's closed loop: y = v + F u, F room f1's before `swap_block` and f2's
    /// from it, u = clip(G e(n - 480) + aux) at +-1000, the canceller's residual e fed back.
    /// `probe(blk, dut, e)` runs after every block.
    template <typename S, typename Dut, typename Probe>
    void run_loop(Dut& dut, const room& f1, const room& f2, std::size_t swap_block, double gain_db,
                  const std::vector<S>& v, const std::vector<S>& aux, std::size_t blocks, Probe&& probe) {
        path_conv           conv(f1.f, f2.f);
        const double        gain = std::pow(10.0, gain_db / 20.0);
        std::vector<S>      e_hist(k_delay, S(0));
        std::vector<S>      u(k_block);
        std::vector<S>      y(k_block);
        std::vector<S>      e(k_block);
        std::vector<double> yf(k_block);
        for (std::size_t blk = 0; blk < blocks; ++blk) {
            const std::size_t t0 = blk * k_block;
            for (std::size_t i = 0; i < k_block; ++i) {
                double uu = gain * static_cast<double>(e_hist[i]);
                if (!aux.empty()) {
                    uu += static_cast<double>(aux[t0 + i]);
                }
                u[i] = static_cast<S>(std::clamp(uu, -1000.0, 1000.0));
            }
            conv.push(u.data());
            conv.output(blk < swap_block ? 0 : 1, yf.data());
            for (std::size_t i = 0; i < k_block; ++i) {
                y[i] = static_cast<S>(static_cast<double>(v[t0 + i]) + yf[i]);
            }
            dut.process_block(u.data(), y.data(), e.data());
            for (std::size_t i = 0; i + k_block < k_delay; ++i) {
                e_hist[i] = e_hist[i + k_block];
            }
            for (std::size_t i = 0; i < k_block; ++i) {
                e_hist[k_delay - k_block + i] = e[i];
            }
            probe(blk, static_cast<const Dut&>(dut), e);
        }
    }


    /// The phase 0 backing track: speech's envelope over noise and the music's chord, summed and
    /// scaled to 12 dB under the near end's unit RMS, added to the speaker's feed after the gain.
    template <typename S>
    std::vector<S> backing_track(std::size_t n, unsigned seed) {
        const std::vector<double> a1 = cn::ar_near_end<double>(n, seed + 777);
        const std::vector<double> a2 = cn::music_near_end<double>(n, seed + 778);
        std::vector<double>       t(n);
        double                    energy = 0.0;
        for (std::size_t i = 0; i < n; ++i) {
            t[i] = a1[i] + a2[i];
            energy += t[i] * t[i];
        }
        const double   scale = std::pow(10.0, -12.0 / 20.0) / std::sqrt(energy / static_cast<double>(n));
        std::vector<S> aux(n);
        for (std::size_t i = 0; i < n; ++i) {
            aux[i] = static_cast<S>(t[i] * scale);
        }
        return aux;
    }


    /// The median, the mean of the middle two of an even count.
    double median_of(std::vector<double> x) {
        std::sort(x.begin(), x.end());
        const std::size_t m = x.size() / 2;
        return (x.size() % 2 == 1) ? x[m] : 0.5 * (x[m - 1] + x[m]);
    }


    /// The first block from `from` at which x rises above `level` (or falls below it); x.size()
    /// if it never does.
    std::size_t first_crossing(const std::vector<double>& x, std::size_t from, double level, bool above) {
        for (std::size_t b = from; b < x.size(); ++b) {
            if (above ? x[b] > level : x[b] < level) {
                return b;
            }
        }
        return x.size();
    }


#if CATENAE_TEST_CANCELLER_CLAIMS
    constexpr unsigned k_seeds[] = {1, 2, 3}; ///< MuTap's
#else
    constexpr unsigned k_seeds[] = {1}; ///< the canary's
#endif

#endif // the loop


    template <typename T>
    class howl_guard_statistics_formats : public ::testing::Test {};

    using formats = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(howl_guard_statistics_formats,
                     formats, ); // the empty name generator: Clang asks for the third argument


#if CATENAE_TEST_CANCELLER_LONG && !defined(CATENAE_TEST_EMULATED)

    // The guard's shadow is an observer: it adapts on the pair the core adapts on and writes only its
    // own state, so in the closed loop over 2000 blocks the residual and the estimate are the bits of
    // a canceller with neither a guard nor a shadow, whose powers are not tracked and whose ratio
    // reads 1; the guard, ducking by 0 dB, scales the residual by exactly 1. MuTap's test compares its
    // shadow on and off, for its NLMS core too; a guard is the Kalman core's alone.
    // @relation(CAT-CANCELLER-046, CAT-CANCELLER-047, scope=function)
    TYPED_TEST(howl_guard_statistics_formats, ShadowNeverTouchesTheMainPath) {
        using sample                     = TypeParam;
        constexpr std::size_t     blocks = 2000;
        const std::size_t         n      = blocks * k_block;
        const std::vector<sample> v      = cn::voiced_near_end<sample>(n, 1, 160);
        const std::vector<sample> aux    = backing_track<sample>(n, 1);
        const room&               r      = studio();

        cn::canceller_dut<bare_pem<sample>> off(bare<sample>());
        std::vector<sample>                 e_off(n);
        std::vector<double>                 est_off(n);
        bool                                untracked = true;
        run_loop<sample>(
            off, r, r, k_no_swap, r.msg_db - 6.0, v, aux, blocks,
            [&](std::size_t blk, const cn::canceller_dut<bare_pem<sample>>& c, const std::vector<sample>& e) {
                std::copy(e.begin(), e.end(), e_off.begin() + static_cast<std::ptrdiff_t>(blk * k_block));
                for (std::size_t i = 0; i < k_block; ++i) {
                    est_off[blk * k_block + i] = c.estimate(i);
                }
                const auto m = c.reading().microphones[0];
                untracked =
                    untracked && is_zero(m.main_power) && is_zero(m.shadow_power)
                    && cn::same_bits(catenae::detail::canceller_shadow_ratio(m.main_power, m.shadow_power), sample(1));
            });
        EXPECT_TRUE(untracked) << "without a shadow the powers are not tracked and the ratio reads 1";

        cn::canceller_dut<guarded_pem<sample>> on(transparent_pem<sample>());
        std::size_t                            first_diff = blocks;
        bool                                   unit_gain  = true;
        run_loop<sample>(
            on, r, r, k_no_swap, r.msg_db - 6.0, v, aux, blocks,
            [&](std::size_t blk, const cn::canceller_dut<guarded_pem<sample>>& c, const std::vector<sample>& e) {
                bool same = std::memcmp(&e_off[blk * k_block], e.data(), k_block * sizeof(sample)) == 0;
                for (std::size_t i = 0; i < k_block; ++i) {
                    same = same && cn::same_bits(est_off[blk * k_block + i], c.estimate(i));
                }
                if (first_diff == blocks && !same) {
                    first_diff = blk;
                }
                unit_gain = unit_gain && is_zero(c.reading().microphones[0].guard.gain_db);
            });
        const auto m = on.reading().microphones[0];
        std::printf("[ howl guard ] %s: the shadow beside the main path over %zu blocks: first difference at %zu; "
                    "main %.3e, shadow %.3e, D %+.3f dB, A' %+.3f dB, the guard %s\n",
                    format_name(sample()), blocks, first_diff, static_cast<double>(m.main_power),
                    static_cast<double>(m.shadow_power), db10(static_cast<double>(m.guard.shadow)),
                    db10(static_cast<double>(m.guard.uncertainty)), mode_name(m.guard.mode));
        EXPECT_EQ(first_diff, blocks) << "e or its estimate differs from block " << first_diff;
        EXPECT_TRUE(unit_gain) << "the guard ducking by 0 dB scales by exactly 1";
        EXPECT_GT(m.main_power, sample(0));
        EXPECT_GT(m.shadow_power, sample(0));
        EXPECT_EQ(m.guard.uncertainty, m.uncertainty) << "the guard reads the canceller's A'";
        EXPECT_EQ(m.guard.shadow, catenae::detail::canceller_shadow_ratio(m.main_power, m.shadow_power)) << "and its D";
    }

#endif


#if CATENAE_TEST_CANCELLER_LONG

    /// 200 blocks of white x into a canceller, y = x / 2.
    template <typename C>
    void identify(const C& c, typename C::state& st, typename C::workspace& ws, unsigned seed, std::size_t blocks) {
        using sample                = typename catenae::stage_traits<C>::input_port::value_type;
        const std::vector<sample> x = cn::white_near_end<sample>(blocks * k_block, seed);
        std::vector<sample>       in(2 * k_block);
        std::vector<sample>       out(3 * k_block);
        for (std::size_t blk = 0; blk < blocks; ++blk) {
            for (std::size_t i = 0; i < k_block; ++i) {
                in[2 * i]     = x[blk * k_block + i];
                in[2 * i + 1] = sample(0.5) * x[blk * k_block + i];
            }
            static_cast<void>(c.run(st, ws, in, out));
        }
    }


    // A' is the variance's sum over its sum at reset, the prior included, by the same summation: exactly
    // 1 at reset and after reset(), for a flat prior and a decaying one; identification shrinks it.
    // Behind the prewhitening, at reset both powers are 0 and D is 1; a frozen core runs no shadow, so
    // the powers hold; reset() returns all three. MuTap's test reads its Kalman core alone for the
    // first part; here it is the guarded canceller without prewhitening.
    // @relation(CAT-CANCELLER-047, scope=function)
    TYPED_TEST(howl_guard_statistics_formats, UncertaintyRatioIsExactlyOneAtReset) {
        using sample = TypeParam;
        for (const sample decay : {sample(1), sample(0.5)}) {
            catenae::canceller_numbers<sample> n = cn::kalman_defaults<sample>();
            n.initial_uncertainty                = sample(3);
            n.uncertainty_decay                  = decay;
            const guarded_core<sample>       core{guarded_core<sample>::design_type::from_table(n, made<sample>())};
            cn::memory<guarded_core<sample>> mem(core);
            EXPECT_EQ(guarded_core<sample>::reading(*mem.state).microphones[0].uncertainty, sample(1)) << decay;
            identify(core, *mem.state, *mem.workspace, 4, 200);
            const sample a = guarded_core<sample>::reading(*mem.state).microphones[0].uncertainty;
            std::printf("[ howl guard ] %s, decay %.1f: A' after 200 blocks %+.3f dB\n", format_name(sample()),
                        static_cast<double>(decay), db10(static_cast<double>(a)));
            EXPECT_LT(a, sample(1)) << "identification shrinks the variance";
            core.reset(*mem.state);
            EXPECT_EQ(guarded_core<sample>::reading(*mem.state).microphones[0].uncertainty, sample(1)) << decay;
        }

        guarded_pem<sample>             afc = transparent_pem<sample>();
        cn::memory<guarded_pem<sample>> mem(afc);
        auto                            m = guarded_pem<sample>::reading(*mem.state).microphones[0];
        EXPECT_EQ(m.uncertainty, sample(1));
        EXPECT_EQ(m.main_power, sample(0));
        EXPECT_EQ(m.shadow_power, sample(0));
        EXPECT_EQ(catenae::detail::canceller_shadow_ratio(m.main_power, m.shadow_power), sample(1)) << "both powers 0";
        identify(afc, *mem.state, *mem.workspace, 5, 200);
        m = guarded_pem<sample>::reading(*mem.state).microphones[0];
        EXPECT_LT(m.uncertainty, sample(1));
        EXPECT_GT(m.main_power, sample(0));
        EXPECT_EQ(m.guard.uncertainty, m.uncertainty);

        // Frozen: the core does not adapt, so the shadow does not run and the powers hold.
        const sample                       pm     = m.main_power;
        const sample                       ps     = m.shadow_power;
        catenae::canceller_numbers<sample> frozen = cn::kalman_defaults<sample>();
        frozen.adapt                              = false;
        afc.set_design(guarded_pem<sample>::design_type::from_table(frozen, cn::speech_numbers<sample>(),
                                                                    transparent_guard<sample>()));
        identify(afc, *mem.state, *mem.workspace, 5, 20);
        m = guarded_pem<sample>::reading(*mem.state).microphones[0];
        EXPECT_EQ(m.main_power, pm);
        EXPECT_EQ(m.shadow_power, ps);

        afc.reset(*mem.state);
        m = guarded_pem<sample>::reading(*mem.state).microphones[0];
        EXPECT_EQ(m.uncertainty, sample(1));
        EXPECT_EQ(m.main_power, sample(0));
        EXPECT_EQ(m.shadow_power, sample(0));
        EXPECT_EQ(catenae::detail::canceller_shadow_ratio(m.main_power, m.shadow_power), sample(1));
    }

#endif


#if CATENAE_TEST_CANCELLER_LONG && !defined(CATENAE_TEST_EMULATED)

    // A' on a cold start: the voiced near end with the backing track in the speaker's feed, at the
    // bound less 6 dB in two rooms; per seed the time A' first falls below -20 dB, whose median must
    // beat 1 s in each room. MuTap measured, seeds 1 to 3, float / double: studio 0.572 0.559 0.557 /
    // 0.580 0.560 0.557 s, cabin 0.461 0.444 0.435 / 0.461 0.444 0.433 s; this test gives the same
    // twelve times.
    constexpr double k_a_level_db    = -20.0;
    constexpr double k_a_deadline_s  = 1.0;
    constexpr double k_held_length_s = 3.0;

    // @relation(CAT-CANCELLER-050, scope=function)
    TYPED_TEST(howl_guard_statistics_formats, UncertaintyRatioFallsOnAColdStart) {
        using sample             = TypeParam;
        const std::size_t blocks = static_cast<std::size_t>(k_a_deadline_s * k_fs) / k_block;
        const std::size_t n      = blocks * k_block;
        for (const room* r : {&studio(), &cabin()}) {
            std::vector<double> t_cross;
            for (const unsigned seed : k_seeds) {
                cn::canceller_dut<guarded_pem<sample>> afc(transparent_pem<sample>());
                std::vector<double>                    a(blocks);
                run_loop<sample>(
                    afc, *r, *r, k_no_swap, r->msg_db - 6.0, cn::voiced_near_end<sample>(n, seed, 160),
                    backing_track<sample>(n, seed), blocks,
                    [&](std::size_t blk, const cn::canceller_dut<guarded_pem<sample>>& c, const std::vector<sample>&) {
                        a[blk] = db10(static_cast<double>(c.reading().microphones[0].guard.uncertainty));
                    });
                const std::size_t b = first_crossing(a, 0, k_a_level_db, false);
                t_cross.push_back(b < blocks ? static_cast<double>(b * k_block) / k_fs
                                             : std::numeric_limits<double>::infinity());
                std::printf("[ howl guard ] %s, %s, seed %u: A' below %.0f dB at %.3f s\n", format_name(sample()),
                            r->name, seed, k_a_level_db, t_cross.back());
            }
            EXPECT_LE(median_of(t_cross), k_a_deadline_s) << r->name;
        }
    }


    // And on a held note with no backing track it does not get there, on every seed in both rooms
    // over three times the cold start's deadline: a held note never identifies the path, and A' says
    // so. MuTap measured the minima, float: studio -11.078 -11.591 -11.548, cabin -11.690 -11.441
    // -11.617 dB; double: studio -11.033 -11.493 -11.077, cabin -11.679 -11.580 -11.306 dB. This
    // test gives, float: studio -11.254 -11.385 -11.316, cabin -11.759 -11.882 -11.313 dB; double:
    // studio -11.752 -11.934 -11.318, cabin -11.553 -11.809 -11.735 dB, within 0.72 dB of MuTap's
    // and 8.0 dB above the level at least.
    // @relation(CAT-CANCELLER-050, scope=function)
    TYPED_TEST(howl_guard_statistics_formats, UncertaintyRatioRefusesAHeldNote) {
        using sample             = TypeParam;
        const std::size_t blocks = static_cast<std::size_t>(k_held_length_s * k_fs) / k_block;
        const std::size_t n      = blocks * k_block;
        for (const room* r : {&studio(), &cabin()}) {
            for (const unsigned seed : k_seeds) {
                cn::canceller_dut<guarded_pem<sample>> afc(transparent_pem<sample>());
                double                                 lowest = 0.0;
                run_loop<sample>(
                    afc, *r, *r, k_no_swap, r->msg_db - 6.0, cn::voiced_near_end<sample>(n, seed, 160),
                    std::vector<sample>(), blocks,
                    [&](std::size_t, const cn::canceller_dut<guarded_pem<sample>>& c, const std::vector<sample>&) {
                        lowest =
                            std::min(lowest, db10(static_cast<double>(c.reading().microphones[0].guard.uncertainty)));
                    });
                std::printf("[ howl guard ] %s, %s, seed %u: A' on a held note at least %+.3f dB\n",
                            format_name(sample()), r->name, seed, lowest);
                EXPECT_GT(lowest, k_a_level_db) << r->name << " seed " << seed;
            }
        }
    }


    // D on a walk: converged on room A for 4 s, the path swapped to room B at a block, the gain
    // fixed at A's bound less 6 dB. The per-block median over the seeds of D stays below -0.5 dB
    // from 2 s to the swap and rises above it within 32 blocks after it. MuTap measured, the median
    // over seeds 1 to 3, float / double: converged maxima studio -> rehearsal -1.021 / -1.105 dB,
    // cabin -> studio -1.693 / -1.742 dB; crossings +14 / +12 and +10 / +9 blocks after the swap.
    // This test's median gives -0.927 / -1.105 dB and -1.555 / -1.742 dB, crossing +17 / +12 and
    // +8 / +9 blocks after it, the double's MuTap's own; its canary, seed 1, -0.781 / -0.997 dB and
    // -1.531 / -1.617 dB, crossing +10 / +3 and +8 / +9.
    constexpr double      k_d_level_db       = -0.5;
    constexpr std::size_t k_d_deadline       = 32; ///< blocks, 43 ms
    constexpr double      k_d_swap_s         = 4.0;
    constexpr double      k_d_converged_from = 2.0;

    // @relation(CAT-CANCELLER-050, scope=function)
    TYPED_TEST(howl_guard_statistics_formats, ShadowRatioRisesOnAWalk) {
        using sample                                   = TypeParam;
        const std::size_t                         swap = static_cast<std::size_t>(k_d_swap_s * k_fs) / k_block;
        const std::size_t                         from = static_cast<std::size_t>(k_d_converged_from * k_fs) / k_block;
        const std::size_t                         blocks  = swap + k_d_deadline + 1;
        const std::size_t                         n       = blocks * k_block;
        const std::pair<const room*, const room*> walks[] = {{&studio(), &rehearsal()}, {&cabin(), &studio()}};
        for (const auto& walk : walks) {
            const room&                      a = *walk.first;
            const room&                      b = *walk.second;
            std::vector<std::vector<double>> d;
            for (const unsigned seed : k_seeds) {
                cn::canceller_dut<guarded_pem<sample>> afc(transparent_pem<sample>());
                std::vector<double>                    ratio(blocks);
                run_loop<sample>(
                    afc, a, b, swap, a.msg_db - 6.0, cn::voiced_near_end<sample>(n, seed, 160),
                    backing_track<sample>(n, seed), blocks,
                    [&](std::size_t blk, const cn::canceller_dut<guarded_pem<sample>>& c, const std::vector<sample>&) {
                        ratio[blk] = db10(static_cast<double>(c.reading().microphones[0].guard.shadow));
                    });
                d.push_back(std::move(ratio));
            }
            std::vector<double> med(blocks);
            for (std::size_t blk = 0; blk < blocks; ++blk) {
                std::vector<double> at;
                for (const std::vector<double>& one : d) {
                    at.push_back(one[blk]);
                }
                med[blk] = median_of(at);
            }
            const double      pre_max = *std::max_element(med.begin() + static_cast<std::ptrdiff_t>(from),
                                                          med.begin() + static_cast<std::ptrdiff_t>(swap));
            const std::size_t detect  = first_crossing(med, swap, k_d_level_db, true);
            std::printf("[ howl guard ] %s, %s -> %s, %zu seed(s): D's largest from %.0f s to the swap %+.3f dB, "
                        "above %.1f dB %+lld blocks after it\n",
                        format_name(sample()), a.name, b.name, d.size(), k_d_converged_from, pre_max, k_d_level_db,
                        static_cast<long long>(detect) - static_cast<long long>(swap));
            EXPECT_LT(pre_max, k_d_level_db) << a.name << " -> " << b.name << ": a false alarm while converged";
            EXPECT_LE(detect - swap, k_d_deadline) << a.name << " -> " << b.name << ": the walk not seen in time";
        }
    }

#endif


    // -------------------------------------------------------------------------- the design

    // make() with a guard makes the guard at the spec's rate and the block by the guard's make(),
    // refusing what that refuses, and refuses a rescue with a guard as unsupported: MuTap's echo
    // preset, whose rescues the same spec without a guard makes. A shadow as long as the filter is
    // allowed; a longer one does not compile (tests/compile_fail/canceller_shadow_longer.cpp). The
    // shadow's transition outside (0, 1] is refused, as MuTap's constructor throws; its smoothing is
    // the guard's shadow time, refused at 0, below and not a number, and where it would make the
    // smoothing 1, as MuTap's refuses a smoothing of 1; a table's smoothing outside [0, 1) is the
    // guard's check (test_howl_guard.cpp).
    // @relation(CAT-CANCELLER-DESIGN-015, CAT-CANCELLER-047, scope=function)
    TYPED_TEST(howl_guard_statistics_formats, MakesAGuardedDesignAndRefusesARescue) {
        using sample        = TypeParam;
        using design_t      = typename guarded_pem<sample>::design_type;
        using spec          = typename design_t::spec_type;
        const spec feedback = spec::feedback(static_cast<sample>(k_fs), k_block);
        const auto d        = design_t::make(feedback);
        ASSERT_TRUE(d.has_value());
        const guard_of<sample> own  = made<sample>(feedback.guard);
        const auto&            got  = d->guard().numbers();
        const auto&            want = own.numbers();
        EXPECT_EQ(got.d_threshold, want.d_threshold);
        EXPECT_EQ(got.a_threshold, want.a_threshold);
        EXPECT_EQ(got.shadow_smoothing, want.shadow_smoothing);
        EXPECT_EQ(got.trip_ticks, 225u);
        EXPECT_EQ(got.release_ticks, 1125u);
        EXPECT_EQ(d->guard().detector().growth_tick(), own.detector().growth_tick());
        std::printf("[ howl guard ] %s: the guarded design's shadow smoothing %.6f (MuTap's preset 0.9742)\n",
                    format_name(sample()), static_cast<double>(got.shadow_smoothing));

        // What the guard's make() refuses, make() refuses with its status.
        const auto policy = catenae::howl_guard_policy<sample>::defaults().with_max_strikes(17u);
        const auto refused =
            guard_of<sample>::make(feedback.guard.with_policy(policy), static_cast<sample>(k_fs), k_block);
        ASSERT_FALSE(refused.has_value());
        const auto through = design_t::make(feedback.with_guard(feedback.guard.with_policy(policy)));
        ASSERT_FALSE(through.has_value());
        EXPECT_EQ(through.error(), refused.error());
        for (const sample t : {sample(0), sample(-0.1), std::numeric_limits<sample>::quiet_NaN(),
                               std::numeric_limits<sample>::infinity()}) {
            const auto bad = design_t::make(feedback.with_guard(feedback.guard.with_shadow_time(t)));
            ASSERT_FALSE(bad.has_value()) << "shadow time " << t;
            std::printf("[ howl guard ] %s: a shadow time of %g refused, status %d\n", format_name(sample()),
                        static_cast<double>(t), static_cast<int>(bad.error()));
        }
        for (const sample a : {sample(0), sample(1.5)}) {
            const auto bad = design_t::make(feedback.with_shadow_transition(a));
            ASSERT_FALSE(bad.has_value()) << "shadow transition " << a;
            std::printf("[ howl guard ] %s: a shadow transition of %g refused, status %d\n", format_name(sample()),
                        static_cast<double>(a), static_cast<int>(bad.error()));
        }
        using as_long = catenae::canceller<sample, 1, 1, k_block, k_parts, catenae::kalman,
                                           cn::speech_whitening<sample>, guard_of<sample>, k_parts>;
        EXPECT_TRUE(as_long::design_type::make(feedback).has_value()) << "a shadow as long as the filter";

        // A rescue with a guard is unsupported; the same spec without one makes.
        using core_d       = typename guarded_core<sample>::design_type;
        using unguarded_d  = catenae::canceller_design<sample, 1, 1, k_block>;
        const auto echo    = core_d::spec_type::echo(static_cast<sample>(k_fs));
        const auto rescued = core_d::make(echo);
        ASSERT_FALSE(rescued.has_value());
        EXPECT_EQ(rescued.error(), status::unsupported);
        EXPECT_TRUE(unguarded_d::make(unguarded_d::spec_type::echo(static_cast<sample>(k_fs))).has_value())
            << "the echo preset's rescues make without a guard";
    }


    // from_table() with a guard is checked as an unguarded table is, a rescue in it failing too;
    // with_guard() gives the design another guard, its numbers kept; with_loop_period() gives its
    // guard's detector the loop it reads, in frames, which a detector made at that period has.
    // @relation(CAT-CANCELLER-DESIGN-016, CAT-CANCELLER-049, scope=function)
    TYPED_TEST(howl_guard_statistics_formats, GuardedTablesAndTheLoopPeriod) {
        using sample   = TypeParam;
        using design_t = typename guarded_core<sample>::design_type;
        CATENAE_EXPECT_NO_CHECK(static_cast<void>(design_t::from_table(cn::kalman_defaults<sample>(), made<sample>())));
        catenae::canceller_numbers<sample> rescue = cn::kalman_defaults<sample>();
        rescue.rescue_drop_ratio                  = sample(0.5);
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected,
                             static_cast<void>(design_t::from_table(rescue, made<sample>())));
        catenae::canceller_numbers<sample> broken = cn::kalman_defaults<sample>();
        broken.shadow_transition                  = sample(0);
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected,
                             static_cast<void>(design_t::from_table(broken, made<sample>())));
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected,
                             static_cast<void>(guarded_pem<sample>::design_type::from_table(
                                 broken, cn::speech_numbers<sample>(), made<sample>())));

        const design_t d  = design_t::from_table(cn::kalman_defaults<sample>(), made<sample>());
        const auto policy = catenae::howl_guard_policy<sample>::defaults().with_d_db(sample(-3)).with_a_db(sample(-30));
        const auto other  = made<sample>(guard_of<sample>::spec_type::defaults().with_policy(policy));
        const design_t swapped = d.with_guard(other);
        EXPECT_EQ(swapped.guard().numbers().d_threshold, other.numbers().d_threshold);
        EXPECT_EQ(swapped.guard().numbers().a_threshold, other.numbers().a_threshold);
        EXPECT_NE(swapped.guard().numbers().d_threshold, d.guard().numbers().d_threshold);
        EXPECT_EQ(swapped.numbers().transition, d.numbers().transition);
        EXPECT_EQ(swapped.numbers().initial_uncertainty, d.numbers().initial_uncertainty);

        // The detector's default loop is 10 ms, 480 frames; at 960 its growth per tick halves.
        auto spec_960                 = guard_of<sample>::spec_type::defaults();
        spec_960.detector.loop_period = sample(0.02);
        const design_t looped         = d.with_loop_period(960);
        const sample   tick_480       = d.guard().detector().growth_tick();
        const sample   tick_960       = looped.guard().detector().growth_tick();
        std::printf("[ howl guard ] %s: the detector's growth per tick %.6g dB at 480 frames, %.6g at 960\n",
                    format_name(sample()), static_cast<double>(tick_480), static_cast<double>(tick_960));
        EXPECT_EQ(tick_960, made<sample>(spec_960).detector().growth_tick());
        EXPECT_EQ(d.with_loop_period(480).guard().detector().growth_tick(), tick_480);
        EXPECT_NE(tick_960, tick_480);
        EXPECT_EQ(looped.guard().numbers().trip_ticks, d.guard().numbers().trip_ticks);

        // The guard's thresholds from a soundcheck are written back by set_design().
        guarded_core<sample>             c{d};
        cn::memory<guarded_core<sample>> mem(c);
        c.set_design(c.design().with_guard(c.design().guard().with_thresholds(0, sample(-2), sample(-25))));
        EXPECT_NE(c.design().guard().d_threshold(0), d.guard().d_threshold(0));
        EXPECT_NE(c.design().guard().a_threshold(0), d.guard().a_threshold(0));
        EXPECT_EQ(guarded_core<sample>::reading(*mem.state).microphones[0].guard.mode, catenae::howl_guard_mode::arming)
            << "a design set between calls keeps the state";
    }


#if CATENAE_TEST_CANCELLER_LONG // a long check: the hosts and the M55

    // The three events, applied after a frame and the call split there, give the same bits however
    // the frames either side are divided: the guard's clear, and its soundcheck's start and end.
    // @relation(CAT-CANCELLER-048, scope=function)
    TYPED_TEST(howl_guard_statistics_formats, EventsAreExactAtASplit) {
        using sample      = TypeParam;
        using canceller_t = small_guarded<sample>;
        const canceller_t c{canceller_t::design_type::from_table(
            cn::kalman_defaults<sample>(), made<sample>(guard_of<sample>::spec_type::defaults(), 16))};
        const auto        events =
            std::make_tuple([](const canceller_t& s, typename canceller_t::state& st) { s.clear(st); },
                            [](const canceller_t& s, typename canceller_t::state& st) { s.begin_soundcheck(st); },
                            [](const canceller_t& s, typename canceller_t::state& st) { s.end_soundcheck(st); });
        EXPECT_TRUE(catenae_test::events_are_exact_at_a_split(c, events));
        EXPECT_TRUE(catenae_test::events_are_exact_at_a_split(c, events, catenae_test::no_controls{}, 1600));
    }

#endif


    // A guarded canceller is a stage: its reset ignores storage, its counts are exact, its arrival
    // numbers hold exactly and any division into calls gives the same bits.
    // @relation(CAT-CANCELLER-046, scope=function)
    TYPED_TEST(howl_guard_statistics_formats, AGuardedCancellerIsAStage) {
        using sample      = TypeParam;
        using canceller_t = small_guarded<sample>;
        const canceller_t c{canceller_t::design_type::from_table(
            cn::kalman_defaults<sample>(), made<sample>(guard_of<sample>::spec_type::defaults(), 16))};
        static_assert(catenae::is_stage<canceller_t>::value, "a stage");
        // A guarded double canceller's state is 32 kB, which a driver holds on the stack: two of
        // them pass the M4's and the M33's 64 kB, so there in float alone.
        if (std::is_same<sample, float>::value || CATENAE_TEST_CANCELLER_LONG) {
            EXPECT_TRUE(catenae_test::reset_ignores_storage(c));
            EXPECT_TRUE(catenae_test::counts_are_exact(c));
            EXPECT_TRUE(catenae_test::arrival_numbers_hold(c, true));
            EXPECT_TRUE(catenae_test::splitting_is_bit_exact(c));
        }
    }


    // ------------------------------------------------------------------------------ the size

    template <typename S, std::size_t Mics>
    using sized = catenae::canceller<S, 1, Mics, 64, 16, catenae::kalman,
                                     catenae::speech_prewhitening<S, 16, 400, 1024>, guard_of<S, Mics>>;

    template <typename S, std::size_t Mics>
    using sized_bare =
        catenae::canceller<S, 1, Mics, 64, 16, catenae::kalman, catenae::speech_prewhitening<S, 16, 400, 1024>>;

    template <typename S, std::size_t Mics>
    void print_size() {
        static_assert(catenae::is_chain<sized<S, Mics>>::value, "a guarded canceller is exempt, as a holder is");
        static_assert(!catenae::is_chain<sized_bare<S, Mics>>::value, "without a guard it is held to a stage's size");
        static_assert(sizeof(sized_bare<S, Mics>) <= 512, "without a guard, within 512 bytes");
        const std::size_t mics    = Mics; // lvalues: a cast of a constant to its own type is refused on 32-bit targets
        const std::size_t guarded = sizeof(sized<S, Mics>);
        const std::size_t bare    = sizeof(sized_bare<S, Mics>);
        std::printf("[ howl guard ] %s, %u microphone(s): %u bytes guarded, %u without the guard\n",
                    std::is_same<S, float>::value ? "float" : "double", static_cast<unsigned>(mics),
                    static_cast<unsigned>(guarded), static_cast<unsigned>(bare));
    }

    // A guarded design holds its guard's policy, thresholds and detector: in double past 512 bytes,
    // and the canceller holding it is exempt from the limit as a holder is; without a guard it is held
    // to it. The sizes MuTap's detector gives at one to eight microphones are printed, and pinned on
    // x86-64: in float 328 bytes at one and 408 at eight, in double 544 and 680.
    // @relation(CAT-CANCELLER-049, scope=function)
    TYPED_TEST(howl_guard_statistics_formats, AGuardedDesignIsExemptFromTheLimit) {
        using sample = TypeParam;
        print_size<sample, 1>();
        print_size<sample, 2>();
        print_size<sample, 4>();
        print_size<sample, 8>();
#if defined(__x86_64__) || defined(_M_X64)
        const std::size_t want[] = {
            std::is_same<sample, float>::value ? 328u : 544u, std::is_same<sample, float>::value ? 336u : 560u,
            std::is_same<sample, float>::value ? 360u : 600u, std::is_same<sample, float>::value ? 408u : 680u};
        EXPECT_EQ(sizeof(sized<sample, 1>), want[0]);
        EXPECT_EQ(sizeof(sized<sample, 2>), want[1]);
        EXPECT_EQ(sizeof(sized<sample, 4>), want[2]);
        EXPECT_EQ(sizeof(sized<sample, 8>), want[3]);
#endif
        EXPECT_EQ(sizeof(sized<sample, 1>), sizeof(typename sized<sample, 1>::design_type))
            << "the canceller is its design";
    }


    // What a guarded canceller asks of its caller is noexcept: the reading, the bus gain and the three
    // events, as MuTap's new getters are.
    // @relation(CAT-CANCELLER-048, scope=function)
    TEST(howl_guard_statistics, NewGettersAreNoexcept) {
        using canceller_t = guarded_pem<float>;
        static_assert(noexcept(canceller_t::reading(std::declval<const canceller_t::state&>())), "the reading");
        static_assert(noexcept(canceller_t::bus_gain(std::declval<const canceller_t::state&>())), "the bus gain");
        static_assert(noexcept(std::declval<const canceller_t&>().clear(std::declval<canceller_t::state&>())), "clear");
        static_assert(
            noexcept(std::declval<const canceller_t&>().begin_soundcheck(std::declval<canceller_t::state&>())),
            "begin");
        static_assert(noexcept(std::declval<const canceller_t&>().end_soundcheck(std::declval<canceller_t::state&>())),
                      "end");
        static_assert(noexcept(catenae::detail::canceller_shadow_ratio(0.0f, 0.0f)), "the ratio");
        static_assert(noexcept(std::declval<const canceller_t::design_type&>().with_loop_period(480u)),
                      "the loop period");
        static_assert(noexcept(std::declval<const canceller_t::design_type&>().guard()), "the guard");
        SUCCEED();
    }

} // namespace
