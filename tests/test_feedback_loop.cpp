/// @file test_feedback_loop.cpp
/// @brief `feedback_loop` (include/catenae/feedback_loop.h): the stage, a hop against its parts
/// run by hand, its design and the loop period, the loop open, reaching inside, and MuTap's
/// `afc_chain` tests, its plumbing and its closed loop.
//
// Copyright 2026 Timothy Place
//
// Where a test is MuTap's (tests/test_afc_chain.cpp at c6ce7a7, NOTICE.md) its name and its scene
// are, carried to the loop's terms. MuTap's chain sums its microphones' residuals into a bus, runs
// its stages on it, delays it and adds the aux feed; the loop's `Forward` is that bus, those stages
// and that delay (a `mix` of the canceller's output, the stages, a `delay`), and its aux mix adds the
// aux channels. MuTap's chain writes a hop's feeds with the hop and the loop B - 1 frames after
// its last frame, so a room outside the loop plays the loop's feeds D - (B - 1) frames after the
// loop writes them where MuTap's plays its chain's D after: the round trip is MuTap's. Each test's
// comment gives MuTap's measured number beside catenae's. Built with CATENAE_TEST_CLAIMS, in
// `catenae_tests_feedback_claims`, the file is its two closed-loop claims alone, over the five seed
// sets; built without it, in `catenae_tests_feedback`, it is the contract, MuTap's plumbing, and each
// claim's canary, one seed, a long check (tests/support/cancellers/loop_battery.h).

#include <algorithm>
#include <array>
#include <cinttypes>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <memory>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "cancellers/battery.h"
#include "cancellers/closed_loop.h"
#include "cancellers/loop_battery.h"
#include "cancellers/rooms.h"
#include "catenae/canceller.h"
#include "catenae/delay.h"
#include "catenae/feedback_loop.h"
#include "catenae/gain.h"
#include "catenae/howl_guard.h"
#include "catenae/map.h"
#include "catenae/mix.h"
#include "catenae_fixtures/stages.h"
#include "catenae_test/check_trap.h"
#include "catenae_test/harness.h"
#include "rooms/rir_cabin.h"
#include "rooms/rir_rehearsal.h"

namespace {

    namespace cn = catenae_test::cancellers;


    // ------------------------------------------------------------------------------ the room

    /// The room outside a loop of one feed, as MuTap's `chain_loop` puts it: each microphone hears
    /// its near end and its path times the feed played `electrical` frames after the loop wrote it,
    /// clipped at the loudspeaker's limit of 1000, summed in double; the aux channels go straight
    /// in. The loop writes a hop's feeds B - 1 frames after its last frame, where MuTap's chain
    /// writes them with the hop, so MuTap's electrical delay D is D - (B - 1) here, at least a
    /// hop, so that a hop's microphones hear only feeds already written.
    template <typename S>
    class room_sim {
      public:
        room_sim(std::vector<std::vector<S>> paths, std::size_t electrical, std::size_t hop,
                 std::size_t aux_channels = 0)
        : m_paths(std::move(paths))
        , m_electrical(electrical)
        , m_hop(hop)
        , m_aux(aux_channels)
        , m_y(m_paths.size() * hop)
        , m_in((m_paths.size() + aux_channels) * hop)
        , m_out(hop) {
            std::size_t longest = 0;
            for (const std::vector<S>& p : m_paths) {
                longest = std::max(longest, p.size());
            }
            std::size_t h = 1;
            while (h < electrical + longest + 2 * hop) {
                h *= 2;
            }
            m_hist.assign(h, 0.0);
            m_mask = h - 1;
            m_t    = h; // a history's length in: a read never goes below 0
        }

        /// One hop of the near ends `v`, a hop each, and `aux`, `aux_channels` a frame, through
        /// the loop. @return the feed's RMS over the hop, infinite once it is not finite.
        template <typename Loop>
        double step(const Loop& loop, typename Loop::state& st, typename Loop::workspace& ws, const S* const* v,
                    const S* aux = nullptr) {
            const std::size_t b     = m_hop;
            const std::size_t mics  = m_paths.size();
            const std::size_t width = mics + m_aux;
            for (std::size_t m = 0; m < mics; ++m) {
                const std::vector<S>& f = m_paths[m];
                for (std::size_t i = 0; i < b; ++i) {
                    const std::size_t n   = m_t + i - m_electrical;
                    double            acc = 0.0;
                    for (std::size_t k = 0; k < f.size(); ++k) {
                        acc += static_cast<double>(f[k]) * m_hist[(n - k) & m_mask];
                    }
                    const S y           = static_cast<S>(static_cast<double>(v[m][i]) + acc);
                    m_y[m * b + i]      = y;
                    m_in[i * width + m] = y;
                }
            }
            for (std::size_t i = 0; i < b; ++i) {
                for (std::size_t a = 0; a < m_aux; ++a) {
                    m_in[i * width + mics + a] = aux[i * m_aux + a];
                }
            }
            const std::size_t made = loop.run(st, ws, catenae::span<const S>(m_in.data(), m_in.size()),
                                              catenae::span<S>(m_out.data(), m_out.size()));
            EXPECT_EQ(made, b);
            double rms = 0.0;
            for (std::size_t i = 0; i < b; ++i) {
                double s = static_cast<double>(m_out[i]);
                rms += s * s;
                if (!(s >= -1000.0)) { // NaN too
                    s = -1000.0;
                }
                if (s > 1000.0) {
                    s = 1000.0;
                }
                m_hist[(m_t + i) & m_mask] = s;
            }
            m_t += b;
            rms = std::sqrt(rms / static_cast<double>(b));
            return std::isfinite(rms) ? rms : std::numeric_limits<double>::infinity();
        }

        /// Microphone m's last hop.
        const S* mic_hop(std::size_t m) const {
            return m_y.data() + m * m_hop;
        }

        /// The loop's last hop of feeds.
        const std::vector<S>& speaker_hop() const {
            return m_out;
        }

      private:
        std::vector<std::vector<S>> m_paths;
        std::size_t                 m_electrical;
        std::size_t                 m_hop;
        std::size_t                 m_aux;
        std::vector<double>         m_hist; ///< the played feed, clipped
        std::size_t                 m_mask = 0;
        std::size_t                 m_t    = 0;
        std::vector<S>              m_y;
        std::vector<S>              m_in;
        std::vector<S>              m_out;
    };


    /// The index of v's largest magnitude, the first on a tie.
    template <typename S>
    std::size_t argmax_abs(const std::vector<S>& v) {
        std::size_t best = 0;
        for (std::size_t i = 1; i < v.size(); ++i) {
            if (std::abs(v[i]) > std::abs(v[best])) {
                best = i;
            }
        }
        return best;
    }


#if !CATENAE_TEST_CANCELLER_CLAIMS // the contract and MuTap's plumbing: not in the claims image

    using cn::memory;
    using cn::noise;
    using cn::run_in;
    using cn::same_bits;
    using cn::value_of;

    template <typename T>
    class feedback_loop_formats : public ::testing::Test {};

    using formats = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(feedback_loop_formats, formats, ); // the empty name generator: Clang asks for the third argument


    // ------------------------------------------------------------------------------ the parts

    /// The contract's canceller: 16 frames, 3 partitions, MuTap's Kalman defaults.
    template <typename S>
    using small_canceller = catenae::canceller<S, 1, 1, 16, 3>;

    template <typename S>
    small_canceller<S> small() {
        return small_canceller<S>{small_canceller<S>::design_type::from_table(cn::kalman_defaults<S>())};
    }


    /// The howl guard over the library's detector at the canceller's hop.
    template <typename S, std::size_t Hop = 16>
    using small_guard = catenae::howl_guard<S, 1, catenae::howl_detector<S, 1, 32, Hop>>;

    /// The contract's canceller with the guard, MuTap's feedback preset at 48 kHz.
    template <typename S>
    using guarded_canceller =
        catenae::canceller<S, 1, 1, 16, 3, catenae::kalman, catenae::no_prewhitening, small_guard<S>>;

    template <typename S>
    guarded_canceller<S> guarded() {
        const auto made = guarded_canceller<S>::from_spec(guarded_canceller<S>::spec_type::feedback(S(48000), 16));
        EXPECT_TRUE(made.has_value());
        return *made;
    }


    /// The guarded canceller with a ceiling at -6 dB and the arming's timeout and the quiet a few
    /// hops long, so that it opens under its cap on a quiet microphone and ducks on the first
    /// hop over the detector's ceiling.
    template <typename S>
    guarded_canceller<S> ducking() {
        auto       spec = guarded_canceller<S>::spec_type::feedback(S(48000), 16);
        const auto policy =
            spec.guard.policy.with_capped(true).with_cap_db(S(-6)).with_arming_timeout(S(0.01)).with_quiet(S(0.002));
        spec            = spec.with_guard(spec.guard.with_policy(policy));
        const auto made = guarded_canceller<S>::from_spec(spec);
        EXPECT_TRUE(made.has_value());
        return *made;
    }


    /// A Forward of one microphone that reads each of the canceller's three outputs.
    template <typename S>
    catenae::mix<S, 3, 1> weighted() {
        return catenae::mix<S, 3, 1>{{S(0.25), S(0.875), S(-0.5)}, 0};
    }


    /// MuTap's bus of one microphone: the residual.
    template <typename S>
    catenae::mix<S, 3, 1> residual_bus() {
        return catenae::mix<S, 3, 1>{{S(0), S(1), S(0)}, 0};
    }


    /// MuTap's affine stage at a scale of 1: x + 1.
    template <typename S>
    struct plus_one {
        constexpr S operator()(S x) const noexcept {
            return x + S(1);
        }
    };


    /// From hop `from` on, `design`.
    template <typename Design>
    struct design_from {
        std::size_t from;
        Design      design;
    };


    /// By hand, hop j's input to the canceller: the feeds of B + d frames ago, silent before the
    /// first, and the hop's microphones.
    template <std::size_t Aux, typename C>
    void hand_gather(std::vector<value_of<C>>& into, const std::vector<value_of<C>>& feeds,
                     const std::vector<value_of<C>>& in, std::size_t j, std::size_t delay) {
        using value_t               = value_of<C>;
        constexpr std::size_t refs  = C::references;
        constexpr std::size_t mics  = C::microphones;
        constexpr std::size_t hop   = C::hop_frames;
        constexpr std::size_t width = mics + Aux;
        for (std::size_t k = 0; k < hop; ++k) {
            const std::size_t n = j * hop + k;
            for (std::size_t r = 0; r < refs; ++r) {
                into[k * (refs + mics) + r] = n >= hop + delay ? feeds[(n - hop - delay) * refs + r] : value_t(0);
            }
            for (std::size_t m = 0; m < mics; ++m) {
                into[k * (refs + mics) + refs + m] = in[n * width + m];
            }
        }
    }


    /// By hand, the open loop's bypass: silent references, each microphone as its residual and no
    /// estimate.
    template <typename C>
    void hand_bypass(const std::vector<value_of<C>>& into, std::vector<value_of<C>>& between) {
        using value_t              = value_of<C>;
        constexpr std::size_t refs = C::references;
        constexpr std::size_t mics = C::microphones;
        constexpr std::size_t hop  = C::hop_frames;
        constexpr std::size_t mid  = refs + 2 * mics;
        for (std::size_t k = 0; k < hop; ++k) {
            for (std::size_t r = 0; r < refs; ++r) {
                between[k * mid + r] = value_t(0);
            }
            for (std::size_t m = 0; m < mics; ++m) {
                between[k * mid + refs + m]        = into[k * (refs + mics) + refs + m];
                between[k * mid + refs + mics + m] = value_t(0);
            }
        }
    }


    /// By hand, the guard's bus gain on the hop's feeds; the least into `least_bus`.
    template <typename C>
    void hand_duck(const typename C::state& st, std::vector<value_of<C>>& fed, double* least_bus) {
        constexpr std::size_t    refs = C::references;
        constexpr std::size_t    hop  = C::hop_frames;
        const value_of<C>* const bus  = C::bus_gain(st);
        for (std::size_t k = 0; k < hop; ++k) {
            if (least_bus != nullptr) {
                *least_bus = std::min(*least_bus, static_cast<double>(bus[k]));
            }
            for (std::size_t r = 0; r < refs; ++r) {
                fed[k * refs + r] = bus[k] * fed[k * refs + r];
            }
        }
    }


    /// By hand, hop j's aux channels through their mix onto the hop's feeds.
    template <std::size_t Aux, typename C, typename Mix>
    void hand_aux(const Mix& aux, catenae::state_of<Mix>& ramp, const std::vector<value_of<C>>& in, std::size_t j,
                  std::vector<value_of<C>>& fed) {
        using value_t               = value_of<C>;
        constexpr std::size_t refs  = C::references;
        constexpr std::size_t mics  = C::microphones;
        constexpr std::size_t hop   = C::hop_frames;
        constexpr std::size_t width = mics + Aux;
        std::vector<value_t>  aux_in(hop * Aux);
        std::vector<value_t>  mixed(hop * refs);
        for (std::size_t k = 0; k < hop; ++k) {
            for (std::size_t a = 0; a < Aux; ++a) {
                aux_in[k * Aux + a] = in[(j * hop + k) * width + mics + a];
            }
        }
        catenae::no_workspace none{};
        EXPECT_EQ(aux.run(ramp, none, catenae::span<const value_t>(aux_in.data(), aux_in.size()),
                          catenae::span<value_t>(mixed.data(), mixed.size())),
                  hop);
        for (std::size_t i = 0; i < hop * refs; ++i) {
            fed[i] = fed[i] + mixed[i];
        }
    }


    /// A loop's parts run by hand over `in`, as its card orders them, hop by hop: the canceller
    /// on the feeds of B + d frames ago and the hop's microphones, or open its bypass; Forward on
    /// its output; the guard's bus gain, closed; the aux channels' mix. @return what the loop
    /// writes: B - 1 frames of silence and then the feeds. `designs` gives the design from each
    /// hop on; the least bus gain into `least_bus`.
    template <std::size_t Aux, typename C, typename F>
    std::vector<value_of<C>>
    by_hand(const C& canceller, const F& forward,
            const std::vector<design_from<catenae::feedback_loop_design<value_of<C>, C::references, Aux>>>& designs,
            const std::vector<value_of<C>>& in, double* least_bus = nullptr) {
        using value_t                 = value_of<C>;
        constexpr std::size_t refs    = C::references;
        constexpr std::size_t mics    = C::microphones;
        constexpr std::size_t hop     = C::hop_frames;
        constexpr std::size_t width   = mics + Aux;
        constexpr std::size_t mid     = refs + 2 * mics;
        constexpr bool        guarded = !std::is_same<typename C::guard_type, catenae::no_guard>::value;
        using aux_mix                 = catenae::mix<value_t, (Aux > 0 ? Aux : 1), refs>;

        memory<C> c(canceller);
        auto      f_state  = std::make_unique<catenae::state_of<F>>();
        auto      f_work   = std::make_unique<catenae::workspace_of<F>>();
        auto      aux_ramp = std::make_unique<catenae::state_of<aux_mix>>();
        catenae::stage_traits<F>::reset(forward, *f_state);
        if constexpr (Aux > 0) {
            catenae::stage_traits<aux_mix>::reset(aux_mix{designs.front().design.aux}, *aux_ramp);
        }
        const std::size_t    frames = in.size() / width;
        const std::size_t    hops   = frames / hop;
        std::vector<value_t> feeds(hops * hop * refs, value_t(0));
        std::vector<value_t> into(hop * (refs + mics));
        std::vector<value_t> between(hop * mid);
        std::vector<value_t> fed(hop * refs);
        std::size_t          current = 0;
        if (least_bus != nullptr) {
            *least_bus = 1.0;
        }
        for (std::size_t j = 0; j < hops; ++j) {
            while (current + 1 < designs.size() && designs[current + 1].from <= j) {
                ++current;
            }
            const auto& d = designs[current].design;
            hand_gather<Aux, C>(into, feeds, in, j, d.delay);
            if (d.closed) {
                EXPECT_EQ(canceller.run(*c.state, *c.workspace, catenae::span<const value_t>(into.data(), into.size()),
                                        catenae::span<value_t>(between.data(), between.size())),
                          hop);
            }
            else {
                hand_bypass<C>(into, between);
            }
            EXPECT_EQ(forward.run(*f_state, *f_work, catenae::span<const value_t>(between.data(), between.size()),
                                  catenae::span<value_t>(fed.data(), fed.size())),
                      hop);
            if constexpr (guarded) {
                if (d.closed) {
                    hand_duck<C>(*c.state, fed, least_bus);
                }
            }
            if constexpr (Aux > 0) {
                hand_aux<Aux, C>(aux_mix{d.aux}, *aux_ramp, in, j, fed);
            }
            std::copy(fed.begin(), fed.end(), feeds.begin() + static_cast<std::ptrdiff_t>(j * hop * refs));
        }
        std::vector<value_t> out(frames * refs, value_t(0));
        for (std::size_t t = hop - 1; t < frames; ++t) {
            for (std::size_t r = 0; r < refs; ++r) {
                out[t * refs + r] = feeds[(t - (hop - 1)) * refs + r];
            }
        }
        return out;
    }


    /// The frames at which two outputs of `channels` values a frame differ in their bits.
    template <typename V>
    std::size_t frames_differing(const std::vector<V>& a, const std::vector<V>& b, std::size_t channels) {
        EXPECT_EQ(a.size(), b.size());
        std::size_t differ = 0;
        for (std::size_t f = 0; f * channels < std::min(a.size(), b.size()); ++f) {
            differ +=
                std::memcmp(a.data() + f * channels, b.data() + f * channels, channels * sizeof(V)) == 0 ? 0u : 1u;
        }
        return differ;
    }


    /// A loop's output over frames [from, to) of `in`, in calls of `step` frames, appended to `out`.
    template <typename L>
    void run_frames(const L& loop, memory<L>& m, const std::vector<value_of<L>>& in, std::size_t from, std::size_t to,
                    std::size_t step, std::vector<value_of<L>>& out) {
        constexpr std::size_t    k_in  = catenae::stage_traits<L>::input_port::values_per_frame;
        constexpr std::size_t    k_out = catenae::stage_traits<L>::output_port::values_per_frame;
        std::vector<value_of<L>> o;
        for (std::size_t at = from; at < to; at += step) {
            const std::size_t n = std::min(step, to - at);
            o.assign(n * k_out, value_of<L>{});
            EXPECT_EQ(loop.run(*m.state, *m.workspace,
                               catenae::span<const value_of<L>>(in.data() + at * k_in, n * k_in),
                               catenae::span<value_of<L>>(o.data(), o.size())),
                      n);
            out.insert(out.end(), o.begin(), o.end());
        }
    }


    // ------------------------------------------------------------------------------ the stage

    // Open and closed, with aux channels and without, unguarded and guarded: a stage of one frame
    // at a time, its counts exact, any chunking the same bits.
    // @relation(CAT-FEEDBACK-LOOP-001, CAT-FEEDBACK-LOOP-003, scope=function)
    TYPED_TEST(feedback_loop_formats, ItIsAFrameSynchronousStage) {
        using sample    = TypeParam;
        using plain_t   = catenae::feedback_loop<small_canceller<sample>, catenae::mix<sample, 3, 1>, 40>;
        using aux_t     = catenae::feedback_loop<small_canceller<sample>, catenae::mix<sample, 3, 1>, 40, 2>;
        using guarded_t = catenae::feedback_loop<guarded_canceller<sample>, catenae::mix<sample, 3, 1>, 40>;
        static_assert(catenae::is_stage<plain_t>::value && catenae::is_stage<aux_t>::value
                          && catenae::is_stage<guarded_t>::value,
                      "a stage");
        static_assert(
            std::is_same<typename catenae::stage_traits<aux_t>::input_port, catenae::port<sample, 3>>::value
                && std::is_same<typename catenae::stage_traits<aux_t>::output_port, catenae::port<sample, 1>>::value,
            "the microphones and the aux channels in, the feeds out");
        static_assert(catenae::stage_traits<plain_t>::is_in_place && !catenae::stage_traits<aux_t>::is_in_place,
                      "in place where its ports are one type");
        static_assert(!catenae::is_chain<plain_t>::value && sizeof(plain_t) <= catenae::max_configuration_bytes,
                      "its 512 bytes are its parts'");
        static_assert(catenae::is_chain<guarded_t>::value, "exempt where its canceller is");
        const plain_t closed{{21u, true}, small<sample>(), weighted<sample>()};
        const plain_t open{{21u, false}, small<sample>(), weighted<sample>()};
        const aux_t   with_aux{{21u, catenae::mix_design<sample, 2, 1>{{sample(0.5), sample(-0.25)}, 0u}, true},
                             small<sample>(),
                             weighted<sample>()};
        for (const plain_t* loop : {&closed, &open}) {
            EXPECT_TRUE(catenae_test::reset_ignores_storage(*loop));
            EXPECT_TRUE(catenae_test::counts_are_exact(*loop));
            EXPECT_TRUE(catenae_test::arrival_numbers_hold(*loop, true));
            EXPECT_TRUE(catenae_test::splitting_is_bit_exact(*loop));
        }
        EXPECT_TRUE(catenae_test::reset_ignores_storage(with_aux));
        EXPECT_TRUE(catenae_test::counts_are_exact(with_aux));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(with_aux));
        // A guarded double loop's state is 33 kB, which a driver holds on the stack: past the M4's
        // and the M33's 64 kB with the harness's frames, so there in float alone.
        if (std::is_same<sample, float>::value || CATENAE_TEST_CANCELLER_LONG) {
            const guarded_t guarded_loop{{21u, true}, guarded<sample>(), weighted<sample>()};
            EXPECT_TRUE(catenae_test::reset_ignores_storage(guarded_loop));
            EXPECT_TRUE(catenae_test::counts_are_exact(guarded_loop));
            EXPECT_TRUE(catenae_test::splitting_is_bit_exact(guarded_loop));
        }
    }

    // Each hop is its parts run by hand, bit for bit, in calls of 7 frames: one microphone with
    // two aux channels, two references and two microphones, and the guard opened under its cap and
    // then over its ceiling, whose bus gain falls below 1.
    // @relation(CAT-FEEDBACK-LOOP-002, CAT-FEEDBACK-LOOP-007, scope=function)
    TYPED_TEST(feedback_loop_formats, OneBlockIsItsPartsRunByHand) {
        using sample = TypeParam;
        {
            using loop_t = catenae::feedback_loop<small_canceller<sample>, catenae::mix<sample, 3, 1>, 40, 2>;
            const typename loop_t::design_type design{
                21u, catenae::mix_design<sample, 2, 1>{{sample(0.5), sample(-0.25)}, 0u}, true};
            const loop_t              loop{design, small<sample>(), weighted<sample>()};
            memory<loop_t>            m(loop);
            const std::vector<sample> in   = noise<sample>(16 * 60 * 3, 11);
            const std::vector<sample> out  = run_in(loop, m, in, 7);
            const std::vector<sample> hand = by_hand<2>(loop.canceller(), loop.forward(), {{0, design}}, in);
            EXPECT_EQ(frames_differing(out, hand, 1), 0u);
        }
        {
            using canceller_t = catenae::canceller<sample, 2, 2, 16, 2>;
            using forward_t   = catenae::mix<sample, 6, 2>;
            using loop_t      = catenae::feedback_loop<canceller_t, forward_t, 8>;
            const canceller_t c{canceller_t::design_type::from_table(cn::kalman_defaults<sample>())};
            const forward_t f{{sample(0.125), sample(0), sample(0.5), sample(0.5), sample(-0.25), sample(0), sample(0),
                               sample(0.25), sample(0.75), sample(-0.5), sample(0), sample(0.125)},
                              0};
            const typename loop_t::design_type design{5u, true};
            const loop_t                       loop{design, c, f};
            memory<loop_t>                     m(loop);
            const std::vector<sample>          in   = noise<sample>(16 * 60 * 2, 12);
            const std::vector<sample>          out  = run_in(loop, m, in, 7);
            const std::vector<sample>          hand = by_hand<0>(loop.canceller(), loop.forward(), {{0, design}}, in);
            EXPECT_EQ(frames_differing(out, hand, 2), 0u);
        }
        {
            using loop_t = catenae::feedback_loop<guarded_canceller<sample>, catenae::mix<sample, 3, 1>, 40>;
            const typename loop_t::design_type design{21u, true};
            const loop_t                       loop{design, ducking<sample>(), weighted<sample>()};
            memory<loop_t>                     m(loop);
            // Quiet for 80 hops, past the timeout, so that it opens under its cap; then 40 at 4
            // times full scale, over the detector's ceiling, so that it ducks.
            std::vector<sample> in = noise<sample>(16 * 120, 13);
            for (std::size_t i = 0; i < in.size(); ++i) {
                in[i] *= i < 16 * 80 ? sample(0.01) : sample(4);
            }
            const std::vector<sample> out       = run_in(loop, m, in, 7);
            double                    least_bus = 1.0;
            const std::vector<sample> hand =
                by_hand<0>(loop.canceller(), loop.forward(), {{0, design}}, in, &least_bus);
            std::printf("[ feedback loop ] guarded, quiet and then over the ceiling: the least bus gain %.4f\n",
                        least_bus);
            EXPECT_EQ(frames_differing(out, hand, 1), 0u);
            EXPECT_LT(least_bus, 1.0);
        }
    }

    // A design set between calls applies from the hop that ends next, the ring and the canceller
    // kept: the delay moved, the aux mix ramped, the loop opened (the canceller frozen) and closed
    // again (resumed where it was), against the parts by hand.
    // @relation(CAT-FEEDBACK-LOOP-004, CAT-FEEDBACK-LOOP-006, scope=function)
    TYPED_TEST(feedback_loop_formats, ItsDesignAppliesFromTheNextBlock) {
        using sample   = TypeParam;
        using loop_t   = catenae::feedback_loop<small_canceller<sample>, catenae::mix<sample, 3, 1>, 40, 2>;
        using design_t = typename loop_t::design_type;
        const catenae::mix_design<sample, 2, 1>  a{{sample(0.5), sample(-0.25)}, 8u};
        const catenae::mix_design<sample, 2, 1>  b{{sample(-0.75), sample(0.125)}, 8u};
        const std::vector<design_from<design_t>> designs{{0, design_t{21u, a, true}},
                                                         {200 / 16, design_t{3u, b, true}},
                                                         {401 / 16, design_t{3u, b, false}},
                                                         {600 / 16, design_t{40u, b, true}}};
        loop_t                                   loop{designs[0].design, small<sample>(), weighted<sample>()};
        memory<loop_t>                           m(loop);
        const std::vector<sample>                in = noise<sample>(16 * 60 * 3, 14);
        std::vector<sample>                      out;
        run_frames(loop, m, in, 0, 200, 7, out);
        loop.set_design(designs[1].design);
        run_frames(loop, m, in, 200, 401, 9, out);
        loop.set_design(designs[2].design);
        run_frames(loop, m, in, 401, 600, 5, out);
        loop.set_design(designs[3].design);
        run_frames(loop, m, in, 600, 16 * 60, 16, out);
        const std::vector<sample> hand = by_hand<2>(loop.canceller(), loop.forward(), designs, in);
        EXPECT_EQ(frames_differing(out, hand, 1), 0u);
    }

    // Open, the loop is Forward behind B - 1 frames: its latency and its tails are B - 1 and
    // Forward's, its residue Forward's, and noise through the first frame of hop 4 and then zeros
    // leaves exactly zero from that frame plus the tail on; the canceller's state is as reset left it.
    // @relation(CAT-FEEDBACK-LOOP-003, CAT-FEEDBACK-LOOP-006, scope=function)
    TYPED_TEST(feedback_loop_formats, OpenItIsForwardBehindABlock) {
        using sample    = TypeParam;
        using forward_t = decltype(weighted<sample>() | catenae::delay<sample, 1, 5>{});
        using loop_t    = catenae::feedback_loop<small_canceller<sample>, forward_t, 40>;
        const loop_t loop{{21u, false}, small<sample>(), weighted<sample>() | catenae::delay<sample, 1, 5>{}};
        EXPECT_FLOAT_EQ(loop.latency().nominal, 20.0f);
        EXPECT_FLOAT_EQ(loop.latency().deviation, 0.0f);
        static_assert(!loop_t::has_exact_latency, "a recursion around an adapting estimate");
        EXPECT_EQ(loop.tail_frames(), 20u);
        EXPECT_EQ(loop.practical_tail_frames(), 20u);
        EXPECT_FLOAT_EQ(loop.flush_residue(), 0.0f);
        memory<loop_t>      m(loop);
        std::vector<sample> in = noise<sample>(16 * 12, 3);
        std::fill(in.begin() + 16 * 4 + 1, in.end(), sample(0));
        const std::vector<sample> out = run_in(loop, m, in, 7);
        ASSERT_EQ(out.size(), 16u * 12u);
        EXPECT_FALSE(same_bits(out[16 * 4 + 20], sample(0))) << "the last frame of the tail";
        for (std::size_t f = 16 * 4 + 21; f < 16 * 12; ++f) {
            ASSERT_TRUE(same_bits(out[f], sample(0))) << "frame " << f;
        }
        memory<small_canceller<sample>> fresh(loop.canceller());
        EXPECT_EQ(std::memcmp(&loop_t::canceller_state(*m.state), fresh.state.get(),
                              sizeof(typename small_canceller<sample>::state)),
                  0);
        EXPECT_EQ(small_canceller<sample>::reading(loop_t::canceller_state(*m.state)).hops, 0u);
    }

    // from_spec() writes the loop period, B + d and Forward's nominal latency, into the guard's
    // detector, and set_design() writes it again: at 8 ms and 48 kHz, d 384 and a delay of 10 in
    // Forward, 458 frames; without a guard the canceller's design is the same bits.
    // @relation(CAT-FEEDBACK-LOOP-005, scope=function)
    TYPED_TEST(feedback_loop_formats, ItsLoopPeriodIsWrittenIntoTheGuard) {
        using sample = TypeParam;
        using canceller_t =
            catenae::canceller<sample, 1, 1, 64, 8, catenae::kalman, catenae::no_prewhitening, small_guard<sample, 64>>;
        using forward_t = decltype(residual_bus<sample>() | catenae::delay<sample, 1, 10>{});
        using loop_t    = catenae::feedback_loop<canceller_t, forward_t, 480>;
        const auto made = canceller_t::from_spec(canceller_t::spec_type::feedback(sample(48000), 64));
        ASSERT_TRUE(made.has_value());
        const canceller_t c    = *made;
        const auto        tick = [&c](std::uint32_t frames) {
            return c.design().guard().detector().with_loop_period(frames).design().numbers().growth_per_hop;
        };
        auto loop = loop_t::from_spec(typename loop_t::spec_type{sample(48000), sample(0.008), true}, c,
                                      residual_bus<sample>() | catenae::delay<sample, 1, 10>{});
        ASSERT_TRUE(loop.has_value());
        EXPECT_EQ(loop->design().delay, 384u);
        EXPECT_EQ(loop->loop_period(), 458u);
        EXPECT_TRUE(
            same_bits(loop->canceller().design().guard().detector().design().numbers().growth_per_hop, tick(458)));
        EXPECT_FALSE(same_bits(c.design().guard().detector().design().numbers().growth_per_hop, tick(458)));
        loop->set_design({100u, true});
        EXPECT_EQ(loop->loop_period(), 174u);
        EXPECT_TRUE(
            same_bits(loop->canceller().design().guard().detector().design().numbers().growth_per_hop, tick(174)));
        std::printf("[ feedback loop ] growth a hop: as made %.6f dB, at 458 frames %.6f, at 174 %.6f\n",
                    static_cast<double>(c.design().guard().detector().design().numbers().growth_per_hop),
                    static_cast<double>(tick(458)), static_cast<double>(tick(174)));

        using plain_t = catenae::feedback_loop<small_canceller<sample>, forward_t, 480>;
        const auto plain =
            plain_t::from_spec(typename plain_t::spec_type{sample(48000), sample(0.008), true}, small<sample>(),
                               residual_bus<sample>() | catenae::delay<sample, 1, 10>{});
        ASSERT_TRUE(plain.has_value());
        EXPECT_EQ(plain->loop_period(), 16u + 384u + 10u);
        // An unguarded canceller is held as it was given: the same output, bit for bit.
        const small_canceller<sample>   given = small<sample>();
        memory<small_canceller<sample>> held_m(plain->canceller());
        memory<small_canceller<sample>> given_m(given);
        const std::vector<sample>       x = noise<sample>(16 * 40 * 2, 5);
        EXPECT_EQ(frames_differing(run_in(plain->canceller(), held_m, x, 16), run_in(given, given_m, x, 16), 3), 0u);
    }

    // Forward a chain, a mix and a gain, or a mix and a hop stage of 8 frames in the canceller's
    // 16: the loop is the same stage and each hop its parts.
    // @relation(CAT-FEEDBACK-LOOP-001, CAT-FEEDBACK-LOOP-002, scope=function)
    TEST(feedback_loop, AForwardIsAChainOrABlockStage) {
        {
            using forward_t = decltype(weighted<float>() | catenae::gain<float, 1>{0.5f, 0});
            using loop_t    = catenae::feedback_loop<small_canceller<float>, forward_t, 40>;
            const loop_t loop{{21u, true}, small<float>(), weighted<float>() | catenae::gain<float, 1>{0.5f, 0}};
            EXPECT_TRUE(catenae_test::reset_ignores_storage(loop));
            EXPECT_TRUE(catenae_test::counts_are_exact(loop));
            EXPECT_TRUE(catenae_test::arrival_numbers_hold(loop, true));
            EXPECT_TRUE(catenae_test::splitting_is_bit_exact(loop));
            memory<loop_t>           m(loop);
            const std::vector<float> in   = noise<float>(16 * 60, 15);
            const std::vector<float> out  = run_in(loop, m, in, 7);
            const std::vector<float> hand = by_hand<0>(loop.canceller(), loop.forward(), {{0, loop.design()}}, in);
            EXPECT_EQ(frames_differing(out, hand, 1), 0u);
        }
        {
            using forward_t = decltype(weighted<float>() | catenae_fixtures::segmented_stage<1, 8>{});
            using loop_t    = catenae::feedback_loop<small_canceller<float>, forward_t, 40>;
            static_assert(catenae::stage_traits<forward_t>::input_group == 8, "a segmented stage");
            const loop_t loop{
                {21u, true}, small<float>(), weighted<float>() | catenae_fixtures::segmented_stage<1, 8>{}};
            EXPECT_TRUE(catenae_test::reset_ignores_storage(loop));
            EXPECT_TRUE(catenae_test::counts_are_exact(loop));
            EXPECT_TRUE(catenae_test::arrival_numbers_hold(loop, true));
            EXPECT_TRUE(catenae_test::splitting_is_bit_exact(loop));
            memory<loop_t>           m(loop);
            const std::vector<float> in   = noise<float>(16 * 60, 16);
            const std::vector<float> out  = run_in(loop, m, in, 7);
            const std::vector<float> hand = by_hand<0>(loop.canceller(), loop.forward(), {{0, loop.design()}}, in);
            EXPECT_EQ(frames_differing(out, hand, 1), 0u);
        }
    }

    // The guard's three events through canceller() and canceller_state(), each the same bits at
    // any split of the calls around it; the canceller's reading and its path reached between
    // calls; a stage of Forward set by apply_design, from the next hop.
    // @relation(CAT-FEEDBACK-LOOP-008, scope=function)
    TYPED_TEST(feedback_loop_formats, ItsPartsAreReachedAsAChainsStagesAre) {
        using sample = TypeParam;
        {
            using loop_t = catenae::feedback_loop<guarded_canceller<sample>, catenae::mix<sample, 3, 1>, 40>;
            if (std::is_same<sample, float>::value || CATENAE_TEST_CANCELLER_LONG) { // the stack, as above
                const loop_t loop{{21u, true}, guarded<sample>(), weighted<sample>()};
                const auto   clear = [](const loop_t& l, typename loop_t::state& st) {
                    l.canceller().clear(loop_t::canceller_state(st));
                };
                const auto begin = [](const loop_t& l, typename loop_t::state& st) {
                    l.canceller().begin_soundcheck(loop_t::canceller_state(st));
                };
                const auto end = [](const loop_t& l, typename loop_t::state& st) {
                    l.canceller().end_soundcheck(loop_t::canceller_state(st));
                };
                EXPECT_TRUE(catenae_test::events_are_exact_at_a_split(loop, std::make_tuple(clear, begin, end)));
            }
        }
        using forward_t = decltype(weighted<sample>() | catenae::gain<sample, 1>{sample(1), 0});
        using loop_t    = catenae::feedback_loop<small_canceller<sample>, forward_t, 40>;
        loop_t         loop{{21u, true}, small<sample>(), weighted<sample>() | catenae::gain<sample, 1>{sample(1), 0}};
        memory<loop_t> m(loop);
        const std::vector<sample> in = noise<sample>(16 * 30, 17);
        std::vector<sample>       out;
        run_frames(loop, m, in, 0, 16 * 20 + 5, 7, out);
        const auto reading = small_canceller<sample>::reading(loop_t::canceller_state(*m.state));
        EXPECT_EQ(reading.hops, 20u);
        std::vector<sample> taps(16 * 3);
        auto                scratch = std::make_unique<catenae::workspace_of<small_canceller<sample>>>();
        small_canceller<sample>::path(loop_t::canceller_state(*m.state), *scratch, 0, 0,
                                      catenae::span<sample>(taps.data(), taps.size()));
        EXPECT_GT(std::abs(taps[argmax_abs(taps)]), sample(0));
        catenae::apply_design<catenae::gain<sample, 1>>(loop.forward(), catenae::gain_design<sample>{sample(0), 0u});
        EXPECT_TRUE(same_bits(catenae::stage<catenae::gain<sample, 1>>(loop.forward()).design().level, sample(0)));
        run_frames(loop, m, in, 16 * 20 + 5, 16 * 30, 7, out);
        // The hop holding frame 325 ends after the change, so its feeds and every later one's
        // are silence, 15 frames later.
        for (std::size_t f = 16 * 20 + 15; f < 16 * 30; ++f) {
            ASSERT_EQ(std::fpclassify(out[f]), FP_ZERO) << "frame " << f;
        }
        EXPECT_NE(std::fpclassify(out[16 * 20 + 14]), FP_ZERO);
    }


    // --------------------------------------------------------------- MuTap's plumbing (afc_chain)

    // MuTap's `afc_chain`'s canceller at its plumbing tests' geometry: `pem_afc`, the Kalman core
    // behind the speech prewhitening at MuTap's defaults, hop 64, 4 partitions.
    template <typename S, std::size_t Refs, std::size_t Mics>
    using pem_canceller = catenae::canceller<S, Refs, Mics, 64, 4, catenae::kalman, cn::speech_whitening<S>>;

    template <typename S, std::size_t Refs, std::size_t Mics>
    pem_canceller<S, Refs, Mics> pem() {
        return pem_canceller<S, Refs, Mics>{
            pem_canceller<S, Refs, Mics>::design_type::from_table(cn::kalman_defaults<S>(), cn::speech_numbers<S>())};
    }


#if CATENAE_TEST_CANCELLER_LONG // a long check: the hosts and the M55

    /// The aux channel straight into the one feed.
    template <typename S>
    catenae::mix_design<S, 1, 1> unity_aux() {
        return {{S(1)}, 0u};
    }


    // One microphone, the bus the residual, MuTap's output delay of 100 frames a `delay` in Forward,
    // the aux channel at unity: each feed is `pem_afc` driven by the same microphone with the
    // previous hop of feeds as its reference, the residual 100 frames old plus the aux, bit for
    // bit, over 2000 hops in the room MuTap's test plays it in (its electrical delay 128, here
    // 128 - 63). As MuTap's, which counted 0 mismatches. The near ends are drawn a hop at a time
    // and the residuals held in a ring, so that the M55's heap runs the 2000 hops too.
    // @relation(CAT-FEEDBACK-LOOP-002, scope=function)
    TYPED_TEST(feedback_loop_formats, OneMicMatchesPemAfcBitExactly) {
        using sample                  = TypeParam;
        constexpr std::size_t hop     = 64;
        constexpr std::size_t delayed = 100;
        constexpr std::size_t hops    = 2000;
        constexpr std::size_t ring    = 128; // the residuals of the last `delayed` frames and more
        static_assert(ring > delayed, "a residual is read before the ring wraps onto it");
        using forward_t = decltype(residual_bus<sample>() | catenae::delay<sample, 1, delayed>{});
        using loop_t    = catenae::feedback_loop<pem_canceller<sample, 1, 1>, forward_t, 0, 1>;
        const loop_t        loop{{0u, unity_aux<sample>(), true},
                          pem<sample, 1, 1>(),
                          residual_bus<sample>() | catenae::delay<sample, 1, delayed>{}};
        memory<loop_t>      m(loop);
        std::vector<sample> room_path = cn::band_limited(cn::random_decaying_rir<sample>(256, 5));
        for (sample& x : room_path) {
            x = static_cast<sample>(static_cast<double>(x) * 0.25);
        }
        room_sim<sample>         room({room_path}, 2 * hop - (hop - 1), hop, 1);
        cn::ar_stream<sample>    v_stream(hops * hop, 3);
        cn::white_stream<sample> aux_stream(4);
        std::vector<sample>      v(hop);
        std::vector<sample>      aux(hop);

        cn::canceller_dut<pem_canceller<sample, 1, 1>> afc(loop.canceller());
        std::vector<sample>                            u(hop, sample(0)); // the previous hop of feeds
        std::vector<sample>                            e(hop);
        std::vector<sample>                            e_hist(ring, sample(0));
        std::vector<sample>                            expect(hop, sample(0));
        std::vector<sample>                            before(hop, sample(0));
        std::size_t                                    mismatches = 0;
        for (std::size_t blk = 0; blk < hops; ++blk) {
            for (std::size_t i = 0; i < hop; ++i) {
                v[i]   = v_stream.next();
                aux[i] = aux_stream.next();
            }
            const sample* vp[] = {v.data()};
            room.step(loop, *m.state, *m.workspace, vp, aux.data());
            afc.process_block(u.data(), room.mic_hop(0), e.data());
            before = expect;
            for (std::size_t i = 0; i < hop; ++i) {
                const std::size_t n          = blk * hop + i;
                e_hist[(n + delayed) % ring] = e[i];
                expect[i]                    = e_hist[n % ring] + aux[i];
            }
            // The loop writes a feed B - 1 frames late: this hop's output is the last 63 of the
            // hop before's feeds and the first of this one's.
            for (std::size_t i = 0; i < hop; ++i) {
                const std::size_t t    = blk * hop + i;
                const sample      want = t < hop - 1 ? sample(0) : (i < hop - 1 ? before[i + 1] : expect[0]);
                mismatches += same_bits(room.speaker_hop()[i], want) ? 0u : 1u;
            }
            u = expect;
        }
        EXPECT_EQ(mismatches, 0u);
    }

#endif

#if CATENAE_TEST_CANCELLER_LONG // a long check: the hosts and the M55

    // Forward runs its stages in order on the bus: twice the residual, plus 1, times 3, then the
    // aux, MuTap's speaker = 3 (1 (2 e + 0) + 1) + 0 + aux, bit for bit against the canceller run by
    // hand over 50 hops. MuTap's stages are detached again at the end of its test; a Forward is
    // a type, so that half is not carried.
    // @relation(CAT-FEEDBACK-LOOP-002, CAT-FEEDBACK-LOOP-007, scope=function)
    TYPED_TEST(feedback_loop_formats, StagesRunInOrderOnTheBus) {
        using sample                       = TypeParam;
        constexpr std::size_t hop          = 64;
        const auto            make_forward = [] {
            return catenae::mix<sample, 3, 1>{{sample(0), sample(2), sample(0)}, 0}
                   | catenae::map<sample, 1, plus_one<sample>>{plus_one<sample>{}}
                   | catenae::gain<sample, 1>{sample(3), 0};
        };
        using loop_t = catenae::feedback_loop<pem_canceller<sample, 1, 1>, decltype(make_forward()), 0, 1>;
        const loop_t              loop{{0u, unity_aux<sample>(), true}, pem<sample, 1, 1>(), make_forward()};
        memory<loop_t>            m(loop);
        const std::vector<sample> y   = cn::white_near_end<sample>(50 * hop, 7);
        const std::vector<sample> aux = cn::white_near_end<sample>(50 * hop, 8);
        std::vector<sample>       in(50 * hop * 2);
        for (std::size_t n = 0; n < 50 * hop; ++n) {
            in[2 * n]     = y[n];
            in[2 * n + 1] = aux[n];
        }
        const std::vector<sample>                      out = run_in(loop, m, in, hop);
        cn::canceller_dut<pem_canceller<sample, 1, 1>> afc(loop.canceller());
        std::vector<sample>                            u(hop, sample(0));
        std::vector<sample>                            e(hop);
        std::size_t                                    mismatches = 0;
        for (std::size_t blk = 0; blk < 50; ++blk) {
            afc.process_block(u.data(), &y[blk * hop], e.data());
            for (std::size_t i = 0; i < hop; ++i) {
                const std::size_t n = blk * hop + i;
                u[i]                = sample(3) * (sample(2) * e[i] + sample(1)) + aux[n];
                if (n + hop - 1 < out.size()) {
                    mismatches += same_bits(out[n + hop - 1], u[i]) ? 0u : 1u;
                }
            }
        }
        EXPECT_EQ(mismatches, 0u);
    }

#endif

#if CATENAE_TEST_CANCELLER_LONG // a long check: the hosts and the M55

    // Calls of four hops are four calls of one, and calls of 23 frames the same, with both
    // delays off the hop's grid (the reference's 37 frames, the output's 91 in Forward) and two
    // microphones summed into the bus, over 100 calls. As MuTap's, which counted 0 mismatches. The
    // calls of one hop and of 23 frames are compared as they run, so that the M55's heap holds
    // the 100 calls too.
    // @relation(CAT-FEEDBACK-LOOP-003, scope=function)
    TYPED_TEST(feedback_loop_formats, MultiBlockCallsMatchSingleBlocks) {
        using sample                       = TypeParam;
        constexpr std::size_t hop          = 64;
        constexpr std::size_t n            = 4 * hop;
        constexpr std::size_t calls        = 100;
        const auto            make_forward = [] {
            return catenae::mix<sample, 5, 1>{{sample(0), sample(1), sample(1), sample(0), sample(0)}, 0}
                   | catenae::delay<sample, 1, 91>{};
        };
        using loop_t = catenae::feedback_loop<pem_canceller<sample, 1, 2>, decltype(make_forward()), 64, 1>;
        const loop_t             loop{{37u, unity_aux<sample>(), true}, pem<sample, 1, 2>(), make_forward()};
        cn::white_stream<sample> y0(11);
        cn::white_stream<sample> y1(12);
        cn::white_stream<sample> aux(13);
        std::vector<sample>      in(calls * n * 3);
        for (std::size_t f = 0; f < calls * n; ++f) {
            in[3 * f]     = y0.next();
            in[3 * f + 1] = y1.next();
            in[3 * f + 2] = aux.next();
        }
        constexpr std::size_t k_out = catenae::stage_traits<loop_t>::output_port::values_per_frame;
        std::vector<sample>   a;
        {
            memory<loop_t> four(loop);
            a = run_in(loop, four, in, n);
        }
        std::vector<bool> differs(calls, false);
        const auto        compare = [&](std::size_t step) {
            memory<loop_t>      m(loop);
            std::vector<sample> o(loop_t::max_outputs_for(step) * k_out);
            for (std::size_t at = 0; at < calls * n; at += step) {
                const std::size_t k = std::min(step, calls * n - at);
                const std::size_t w =
                    loop.run(*m.state, *m.workspace, catenae::span<const sample>(in.data() + at * 3, k * 3),
                                    catenae::span<sample>(o.data(), o.size()));
                for (std::size_t j = 0; j < w * k_out; ++j) {
                    const std::size_t value = at * k_out + j;
                    if (value >= a.size() || !same_bits(o[j], a[value])) {
                        differs[std::min(value / (n * k_out), calls - 1)] = true;
                    }
                }
            }
        };
        compare(hop);
        compare(23);
        EXPECT_EQ(std::count(differs.begin(), differs.end(), true), 0);
    }

#endif

#if CATENAE_TEST_CANCELLER_LONG // a long check: the hosts and the M55

    // The canceller's reference is the feed B + d frames ago: with the microphone silent the
    // Kalman core does not move, so the residual is 0 and the first feed is the aux; a second feed,
    // Forward's copy of the first reference, is then the aux 64 + 150 frames ago, 63 more at the
    // loop's output. MuTap's lag is the same, 214; its latency, 64, counts the hop a frame waits
    // for, the loop's 63 the frames it waits.
    // @relation(CAT-FEEDBACK-LOOP-002, CAT-FEEDBACK-LOOP-003, scope=function)
    TYPED_TEST(feedback_loop_formats, ReferenceLagsTheSpeakerByBlockPlusDelay) {
        using sample              = TypeParam;
        constexpr std::size_t hop = 64;
        constexpr std::size_t ref = 150;
        using forward_t           = catenae::mix<sample, 4, 2>;
        using loop_t              = catenae::feedback_loop<pem_canceller<sample, 2, 1>, forward_t, ref, 1>;
        const forward_t f{{sample(0), sample(0), sample(1), sample(0), sample(1), sample(0), sample(0), sample(0)}, 0};
        const loop_t    loop{
               {static_cast<std::uint32_t>(ref), catenae::mix_design<sample, 1, 2>{{sample(1), sample(0)}, 0u}, true},
            pem<sample, 2, 1>(),
            f};
        EXPECT_EQ(loop.loop_period(), hop + ref);
        EXPECT_FLOAT_EQ(loop.latency().nominal, static_cast<float>(hop - 1));
        const std::vector<sample> aux = cn::white_near_end<sample>(40 * hop, 21);
        std::vector<sample>       in(40 * hop * 2, sample(0));
        for (std::size_t n = 0; n < 40 * hop; ++n) {
            in[2 * n + 1] = aux[n];
        }
        memory<loop_t>            m(loop);
        const std::vector<sample> out        = run_in(loop, m, in, hop);
        std::size_t               mismatches = 0;
        for (std::size_t t = 0; t < 40 * hop; ++t) {
            const bool        early = t < hop - 1;
            const std::size_t q     = early ? 0 : t - (hop - 1); // the feed's frame
            const sample      feed  = early ? sample(0) : aux[q];
            const sample      lag   = (early || q < hop + ref) ? sample(0) : aux[q - hop - ref];
            mismatches += same_bits(out[2 * t], feed) && same_bits(out[2 * t + 1], lag) ? 0u : 1u;
        }
        EXPECT_EQ(mismatches, 0u);
    }

#endif

    // from_spec() refuses what MuTap's constructor refuses that is not the type's: a rate of 0, not a
    // number or infinite (and below 0), a delay not finite or below 0; and past MaxDelay, out of
    // range. The rest of MuTap's are the type's: no microphone, a hop the canceller does not
    // take, an analysis window under two hops do not compile. A table's delay past MaxDelay
    // fails check::table_rejected, at the constructor and at set_design(). MuTap's largest, three
    // microphones and delays of 1000, is made.
    // @relation(CAT-FEEDBACK-LOOP-004, scope=function)
    TEST(feedback_loop, RejectsBadConfigs) {
        using loop_t      = catenae::feedback_loop<small_canceller<float>, catenae::mix<float, 3, 1>, 40>;
        using spec_t      = loop_t::spec_type;
        const auto status = [](const spec_t& spec) {
            const auto made = loop_t::from_spec(spec, small<float>(), residual_bus<float>());
            return made.has_value() ? 0 : static_cast<int>(made.error());
        };
        const float nan     = std::numeric_limits<float>::quiet_NaN();
        const float inf     = std::numeric_limits<float>::infinity();
        const int   invalid = static_cast<int>(catenae::status::invalid_argument);
        EXPECT_EQ(status({0.0f, 0.0001f, true}), invalid);
        EXPECT_EQ(status({nan, 0.0001f, true}), invalid);
        EXPECT_EQ(status({inf, 0.0001f, true}), invalid);
        EXPECT_EQ(status({-48000.0f, 0.0001f, true}), invalid);
        EXPECT_EQ(status({48000.0f, nan, true}), invalid);
        EXPECT_EQ(status({48000.0f, inf, true}), invalid);
        EXPECT_EQ(status({48000.0f, -1e-6f, true}), invalid);
        EXPECT_EQ(status({4.0f, 10.25f, true}), static_cast<int>(catenae::status::out_of_range)); // 41 frames
        EXPECT_EQ(status({4.0f, 10.0f, true}), 0);                                                // 40
        EXPECT_EQ(loop_t::from_spec({4.0f, 2.625f, true}, small<float>(), residual_bus<float>())->design().delay, 11u);
        EXPECT_EQ(loop_t::from_spec({4.0f, 2.6f, true}, small<float>(), residual_bus<float>())->design().delay, 10u);
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected,
                             static_cast<void>(loop_t({41u, true}, small<float>(), residual_bus<float>())));
        loop_t loop{{40u, true}, small<float>(), residual_bus<float>()};
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected, loop.set_design({41u, true}));
        CATENAE_EXPECT_NO_CHECK(loop.set_design({0u, false}));
        EXPECT_EQ(loop.design().delay, 0u);

        using large_t    = catenae::feedback_loop<pem_canceller<float, 1, 3>, catenae::mix<float, 7, 1>, 1000>;
        const auto large = large_t::from_spec({48000.0f, 1000.0f / 48000.0f, true}, pem<float, 1, 3>(),
                                              catenae::mix<float, 7, 1>{{0.0f, 1.0f, 1.0f, 1.0f, 0.0f, 0.0f, 0.0f}, 0});
        ASSERT_TRUE(large.has_value());
        EXPECT_EQ(large->design().delay, 1000u);
    }

    // After it is made, every entry is noexcept, as MuTap's chain's are; the guard's events and
    // the canceller's readings too, reached through it. MuTap's checks that a stage that throws
    // does not attach, which a build without exceptions has no counterpart of, and that a chain of
    // its raw NLMS core compiles: a loop around the NLMS canceller does.
    // @relation(CAT-FEEDBACK-LOOP-008, scope=function)
    TEST(feedback_loop, PostConstructionEntryPointsAreNoexcept) {
        using loop_t  = catenae::feedback_loop<guarded_canceller<float>, catenae::mix<float, 3, 1>, 40, 1>;
        using state_t = loop_t::state;
        using work_t  = loop_t::workspace;
        static_assert(noexcept(std::declval<const loop_t&>().run(std::declval<state_t&>(), std::declval<work_t&>(),
                                                                 catenae::span<const float>(), catenae::span<float>())),
                      "run");
        static_assert(noexcept(std::declval<const loop_t&>().reset(std::declval<state_t&>())), "reset");
        static_assert(noexcept(std::declval<loop_t&>().set_design(std::declval<const loop_t::design_type&>())),
                      "set_design");
        static_assert(noexcept(std::declval<const loop_t&>().design()), "design");
        static_assert(noexcept(std::declval<const loop_t&>().loop_period()), "loop_period");
        static_assert(noexcept(std::declval<const loop_t&>().latency()), "latency");
        static_assert(noexcept(std::declval<const loop_t&>().tail_frames()), "tail_frames");
        static_assert(noexcept(std::declval<loop_t&>().canceller()) && noexcept(std::declval<loop_t&>().forward()),
                      "the parts");
        static_assert(noexcept(loop_t::canceller_state(std::declval<state_t&>()))
                          && noexcept(loop_t::forward_state(std::declval<state_t&>())),
                      "their states");
        static_assert(
            noexcept(std::declval<const loop_t&>().canceller().clear(std::declval<guarded_canceller<float>::state&>())),
            "an event");
        static_assert(
            noexcept(guarded_canceller<float>::reading(std::declval<const guarded_canceller<float>::state&>()))
                && noexcept(guarded_canceller<float>::bus_gain(std::declval<const guarded_canceller<float>::state&>())),
            "a reading");
        static_assert(noexcept(loop_t::from_spec(std::declval<const loop_t::spec_type&>(),
                                                 std::declval<const guarded_canceller<float>&>(),
                                                 std::declval<const catenae::mix<float, 3, 1>&>())),
                      "make, outside the audio path, returns its status");
        using raw_t =
            catenae::feedback_loop<catenae::canceller<float, 1, 1, 64, 4, catenae::nlms>, catenae::mix<float, 3, 1>, 0>;
        static_assert(catenae::is_stage<raw_t>::value, "a loop around the NLMS core");
        SUCCEED();
    }

#endif // !CATENAE_TEST_CANCELLER_CLAIMS


    // ------------------------------------------------------------------------------ the closed loop

#if CATENAE_TEST_CANCELLER_CLAIMS || CATENAE_TEST_CANCELLER_LONG // the claims, or the canaries: long checks

    /// MuTap's misalignment: the filter `ir` against the path f delayed by `lag` taps, over the
    /// filter's length, dB.
    template <typename S>
    double misalignment_at(const std::vector<S>& f, std::size_t lag, const std::vector<S>& ir) {
        double num = 0.0;
        double den = 0.0;
        for (std::size_t i = 0; i < ir.size(); ++i) {
            const double t = (i >= lag && i - lag < f.size()) ? static_cast<double>(f[i - lag]) : 0.0;
            const double d = static_cast<double>(ir[i]) - t;
            num += d * d;
            den += t * t;
        }
        return 10.0 * std::log10(num / den);
    }


    constexpr std::size_t k_hop       = 64;
    constexpr std::size_t k_parts     = 16;                      ///< 1024 taps, the karaoke geometry
    constexpr std::size_t k_s1        = 480;                     ///< the round trip: 10 ms at 48 kHz
    constexpr std::size_t k_margin    = 32;                      ///< the jitter margin
    constexpr std::size_t k_tolerance = 4;                       ///< MuTap's on the direct path's tap
    constexpr std::size_t k_aligned   = k_s1 - k_hop - k_margin; ///< 384
    constexpr std::size_t k_electric  = k_s1 - (k_hop - 1);      ///< 417: the room behind the loop

    /// The exact limit's transform: 2^20 points on a host, as MuTap's; 2^15 on the M55, whose heap
    /// holds a canary's and not that (`ExactLimitOnTheM55sGridIsTheHosts`).
#if defined(CATENAE_TEST_EMULATED)
    constexpr std::size_t k_exact_bins = std::size_t{1} << 15;
#else
    constexpr std::size_t k_exact_bins = std::size_t{1} << 20;
#endif

    /// MuTap's `afc_chain`'s canceller at the karaoke geometry, `Mics` microphones on one feed.
    template <std::size_t Mics, typename S = float>
    using afc_canceller = catenae::canceller<S, 1, Mics, k_hop, k_parts, catenae::kalman, cn::speech_whitening<S>>;

    template <std::size_t Mics, typename S = float>
    afc_canceller<Mics, S> afc() {
        return afc_canceller<Mics, S>{
            afc_canceller<Mics, S>::design_type::from_table(cn::kalman_defaults<S>(), cn::speech_numbers<S>())};
    }


    /// MuTap's bus, the microphones' residuals summed, and its forward gain.
    template <std::size_t Mics, typename S>
    auto afc_forward(S level) {
        std::array<S, 1 + 2 * Mics> row{};
        for (std::size_t m = 0; m < Mics; ++m) {
            row[1 + m] = S(1);
        }
        return catenae::mix<S, 1 + 2 * Mics, 1>{row, 0} | catenae::gain<S, 1>{level, 0};
    }

    template <std::size_t Mics, typename S = float>
    using afc_loop = catenae::feedback_loop<afc_canceller<Mics, S>, decltype(afc_forward<Mics>(S(1))), k_s1>;


    /// A gain in dB as a level.
    float level_of(double gain_db) {
        return static_cast<float>(std::pow(10.0, gain_db / 20.0));
    }


    /// MuTap's karaoke rooms in double, then float: an image-source fixture's 1024 taps from
    /// `offset` at unit energy, or `random_decaying_rir` of 1024 taps at a seed (MuTap's "mtN"),
    /// each through the loudspeaker's band.
    template <typename S = float>
    std::vector<S> karaoke_room(const float* fixture, unsigned seed, std::size_t offset = 0) {
        std::vector<double> f;
        if (fixture != nullptr) {
            f.assign(fixture + offset, fixture + offset + 1024);
            double energy = 0.0;
            for (const double v : f) {
                energy += v * v;
            }
            for (double& v : f) {
                v /= std::sqrt(energy);
            }
        }
        else {
            f = cn::random_decaying_rir<double>(1024, seed);
        }
        const std::vector<double> banded = cn::band_limited(f);
        std::vector<S>            out(banded.size());
        for (std::size_t i = 0; i < banded.size(); ++i) {
            out[i] = static_cast<S>(banded[i]);
        }
        return out;
    }


    /// A loop's state and workspace on the heap, copied from a state.
    template <typename L>
    struct held {
        held(const L& loop, const typename L::state* from)
        : state(from != nullptr ? std::make_unique<typename L::state>(*from) : std::make_unique<typename L::state>())
        , workspace(std::make_unique<typename L::workspace>()) {
            if (from == nullptr) {
                loop.reset(*state);
            }
        }

        std::unique_ptr<typename L::state>     state;
        std::unique_ptr<typename L::workspace> workspace;
    };


    /// Microphone m's filter, its 1024 taps, read through canceller_state().
    template <std::size_t Mics>
    std::vector<float> filter_of(const typename afc_loop<Mics>::state& st, std::size_t m) {
        std::vector<float> ir(k_hop * k_parts);
        auto               scratch = std::make_unique<catenae::workspace_of<afc_canceller<Mics>>>();
        afc_canceller<Mics>::path(afc_loop<Mics>::canceller_state(st), *scratch, m, 0,
                                  catenae::span<float>(ir.data(), ir.size()));
        return ir;
    }


    /// One room, one seed, one reference delay (MuTap's `run_alignment`): converged 1500 hops of
    /// speech at the exact limit less 6 dB, its direct path's tap read; bisected, the loop's limit
    /// on a probe of 5 s and the dry loop's on the same probe, to 0.5 dB.
    struct alignment_run {
        std::size_t true_tap = 0; ///< the room's largest tap
        std::size_t tap      = 0; ///< the filter's
        double      mis_db   = 0.0;
        double      unc_db   = 0.0;
        double      loop_db  = 0.0;
        double      open_db  = 0.0; ///< the dry loop's; the stable gain added is the difference
    };

    alignment_run run_alignment(const std::vector<float>& path, unsigned seed, std::size_t ref_delay, bool bisect) {
        alignment_run r;
        r.true_tap                = argmax_abs(path);
        const double exact        = cn::exact_msg_db(path, k_s1, k_exact_bins);
        const auto   v_conv       = cn::ar_near_end<float>(1500 * k_hop, seed);
        const float  converge_lvl = level_of(exact - 6.0);
        using loop_t              = afc_loop<1>;
        const loop_t loop{{static_cast<std::uint32_t>(ref_delay), true}, afc<1>(), afc_forward<1>(converge_lvl)};
        held<loop_t> m(loop, nullptr);
        {
            room_sim<float> room({path}, k_electric, k_hop);
            for (std::size_t blk = 0; blk < 1500; ++blk) {
                const float* v[] = {&v_conv[blk * k_hop]};
                room.step(loop, *m.state, *m.workspace, v);
            }
        }
        const std::vector<float> ir = filter_of<1>(*m.state, 0);
        r.tap                       = argmax_abs(ir);
        r.mis_db                    = misalignment_at(path, k_s1 - k_hop - ref_delay, ir);
        r.unc_db                    = 10.0
                   * std::log10(static_cast<double>(
                       afc_canceller<1>::reading(loop_t::canceller_state(*m.state)).microphones[0].uncertainty));
        if (!bisect) {
            return r;
        }
        const auto                         probe = cn::ar_near_end<float>(3750 * k_hop, seed + 10); // 5 s
        cn::closed_loop_sim<float>::config dry;
        dry.feedback_path = path;
        dry.hop_size      = k_hop;
        dry.forward_delay = k_s1;
        r.open_db         = cn::measured_msg_db<float>(dry, nullptr, probe, exact - 10.0, exact + 10.0, 0.5);
        const auto howls  = [&](double gain_db) {
            loop_t      probe_loop = loop;
            const float g          = level_of(gain_db);
            catenae::apply_design<catenae::gain<float, 1>>(probe_loop.forward(), catenae::gain_design<float>{g, 0u});
            held<loop_t>    p(probe_loop, m.state.get());
            room_sim<float> room({path}, k_electric, k_hop);
            for (std::size_t blk = 0; blk < 3750; ++blk) {
                const float* v[] = {&probe[blk * k_hop]};
                if (room.step(probe_loop, *p.state, *p.workspace, v) / static_cast<double>(g) >= 100.0) {
                    return true; // the bus, the residual before the gain, 40 dB over the near end
                }
            }
            return false;
        };
        double lo = exact - 15.0;
        double hi = exact + 30.0;
        if (howls(lo)) {
            r.loop_db = lo;
            return r;
        }
        while (hi - lo > 0.5) {
            const double mid = 0.5 * (lo + hi);
            if (howls(mid)) {
                hi = mid;
            }
            else {
                lo = mid;
            }
        }
        r.loop_db = lo;
        return r;
    }


    /// A two-microphone run's readings.
    struct two_mic_run {
        double      unc_db[2]   = {0.0, 0.0};
        std::size_t tap[2]      = {0, 0};
        std::size_t true_tap[2] = {0, 0};
        double      mis_db[2]   = {0.0, 0.0};
        double      peak_rms    = 0.0; ///< the bus's largest hop RMS
        bool        finite      = true;
    };


    /// The sum of two microphones' paths, whose exact limit is the loop's.
    std::vector<float> path_sum(const std::vector<std::vector<float>>& paths) {
        std::vector<float> sum(paths[0].size());
        for (std::size_t i = 0; i < sum.size(); ++i) {
            sum[i] = paths[0][i] + paths[1][i];
        }
        return sum;
    }


    /// Two microphones on `paths` on one feed, the reference aligned, the near ends `v`, the bus at
    /// the exact limit of the paths' sum less 6 dB, from reset for `hops` hops.
    two_mic_run run_two_mics(const std::vector<std::vector<float>>& paths, const std::array<std::vector<float>, 2>& v,
                             std::size_t hops) {
        const double exact = cn::exact_msg_db(path_sum(paths), k_s1, k_exact_bins);
        const float  g     = level_of(exact - 6.0);
        using loop_t       = afc_loop<2>;
        const loop_t    loop{{static_cast<std::uint32_t>(k_aligned), true}, afc<2>(), afc_forward<2>(g)};
        held<loop_t>    m(loop, nullptr);
        room_sim<float> room(paths, k_electric, k_hop);
        two_mic_run     r;
        for (std::size_t blk = 0; blk < hops; ++blk) {
            const float* x[] = {&v[0][blk * k_hop], &v[1][blk * k_hop]};
            const double rms = room.step(loop, *m.state, *m.workspace, x) / static_cast<double>(g);
            r.finite         = r.finite && std::isfinite(rms);
            r.peak_rms       = std::max(r.peak_rms, rms);
        }
        const auto reading = afc_canceller<2>::reading(loop_t::canceller_state(*m.state));
        for (std::size_t mic = 0; mic < 2; ++mic) {
            const std::vector<float> ir = filter_of<2>(*m.state, mic);
            r.unc_db[mic]               = 10.0 * std::log10(static_cast<double>(reading.microphones[mic].uncertainty));
            r.tap[mic]                  = argmax_abs(ir);
            r.true_tap[mic]             = argmax_abs(paths[mic]);
            r.mis_db[mic]               = misalignment_at(paths[mic], k_margin, ir);
        }
        return r;
    }


    /// MuTap's `run_two_mics`: cabin and mt5, independent speech at each.
    two_mic_run run_two_mics(unsigned seed, std::size_t hops) {
        const std::array<std::vector<float>, 2> v = {cn::ar_near_end<float>(hops * k_hop, seed),
                                                     cn::ar_near_end<float>(hops * k_hop, seed + 1000)};
        return run_two_mics({karaoke_room(catenae_test::rooms::cabin, 0), karaoke_room(nullptr, 5)}, v, hops);
    }


#if CATENAE_TEST_CANCELLER_CLAIMS

    // MuTap's claim, over the five seed sets: cabin (image-source) and mt9 (random_decaying_rir),
    // aligned (a delay of 384) and not (0), each converged and bisected against the dry loop on the
    // same probe. MuTap measured (float):
    //
    //                     direct tap (true)   ASG median (per seed)
    //   cabin aligned     83 in 5 of 5 (51)   +19.80 (+19.10 .. +20.16)
    //   cabin unaligned   467 in 5 of 5       +16.29 (+15.23 .. +17.34)
    //   mt9   aligned     44 in 3 of 5 (12)   +21.91 (+21.91 .. +22.27)
    //   mt9   unaligned   441 in 4 of 5       +16.29 (+15.59 .. +17.70)
    //
    // The tap is asserted on the image-source room alone, as MuTap's is: a random room's largest
    // taps near-tie.
    void reference_delay_aligns_the_direct_path() {
        const char* const        names[] = {"cabin", "mt9"};
        const std::vector<float> rooms[] = {karaoke_room(catenae_test::rooms::cabin, 0), karaoke_room(nullptr, 9)};
        for (std::size_t room = 0; room < 2; ++room) {
            std::vector<double> asg[2];
            for (std::size_t a = 0; a < 2; ++a) {
                for (unsigned set = 0; set < cn::claim_seed_sets; ++set) {
                    const alignment_run r =
                        run_alignment(rooms[room], cn::seed_in_set(2, set), a == 0 ? k_aligned : 0, true);
                    std::printf("[ feedback loop ] %s %s set %u: true tap %u, direct tap %u, misalignment "
                                "%+.2f dB, loop %+.2f, open %+.2f, ASG %+.2f\n",
                                names[room], a == 0 ? "aligned" : "unaligned", set, static_cast<unsigned>(r.true_tap),
                                static_cast<unsigned>(r.tap), r.mis_db, r.loop_db, r.open_db, r.loop_db - r.open_db);
                    asg[a].push_back(r.loop_db - r.open_db);
                    if (room == 0) {
                        const std::size_t want = r.true_tap + (a == 0 ? k_margin : k_s1 - k_hop);
                        EXPECT_NEAR(static_cast<double>(r.tap), static_cast<double>(want),
                                    static_cast<double>(k_tolerance))
                            << names[room] << (a == 0 ? " aligned" : " unaligned") << " set " << set;
                    }
                }
            }
            std::printf("[ feedback loop ] %s ASG median: aligned %+.2f, unaligned %+.2f (MuTap %s)\n", names[room],
                        cn::median(asg[0]), cn::median(asg[1]), room == 0 ? "+19.80, +16.29" : "+21.91, +16.29");
            EXPECT_GE(cn::median(asg[0]), cn::median(asg[1])) << names[room];
        }
    }

#else // the canary

    // The canary, cabin on seed set 0, the taps alone: aligned the direct path at the true tap plus
    // the margin, unaligned 416 taps later. MuTap measured 83 and 467 (true 51) in every set.
    void reference_delay_aligns_the_direct_path() {
        const std::vector<float> cabin = karaoke_room(catenae_test::rooms::cabin, 0);
        for (std::size_t a = 0; a < 2; ++a) {
            const alignment_run r    = run_alignment(cabin, cn::seed_in_set(2, 0), a == 0 ? k_aligned : 0, false);
            const std::size_t   want = r.true_tap + (a == 0 ? k_margin : k_s1 - k_hop);
            std::printf("[ feedback loop ] cabin %s set 0: true tap %u, direct tap %u (MuTap %s), misalignment "
                        "%+.2f dB, uncertainty %+.2f dB\n",
                        a == 0 ? "aligned" : "unaligned", static_cast<unsigned>(r.true_tap),
                        static_cast<unsigned>(r.tap), a == 0 ? "83" : "467", r.mis_db, r.unc_db);
            EXPECT_NEAR(static_cast<double>(r.tap), static_cast<double>(want), static_cast<double>(k_tolerance));
        }
    }

#endif

#if !CATENAE_TEST_CANCELLER_CLAIMS && !defined(CATENAE_TEST_EMULATED)

    // The M55 takes the exact limit, which sets the canaries' gains, over 2^15 bins where the hosts
    // take 2^20, whose transform in double is 16 MB: over the rooms the closed rows run (cabin, mt5,
    // mt9 and the two microphones' sum), at the round trip, the two differ by 0.0057 to 0.0167 dB,
    // so the M55's canaries run at the hosts' gains within 0.02 dB.
    // @relation(CAT-FEEDBACK-LOOP-009, CAT-FEEDBACK-LOOP-010, scope=function)
    TEST(feedback_loop_closed, ExactLimitOnTheM55sGridIsTheHosts) {
        const std::vector<float> cabin = karaoke_room(catenae_test::rooms::cabin, 0);
        const std::vector<float> mt5   = karaoke_room(nullptr, 5);
        std::vector<float>       sum(cabin.size());
        for (std::size_t i = 0; i < sum.size(); ++i) {
            sum[i] = cabin[i] + mt5[i];
        }
        const char* const        names[] = {"cabin", "mt5", "mt9", "cabin + mt5"};
        const std::vector<float> rooms[] = {cabin, mt5, karaoke_room(nullptr, 9), sum};
        double                   worst   = 0.0;
        for (std::size_t r = 0; r < 4; ++r) {
            const double d = cn::exact_grid_difference_db(rooms[r], k_s1);
            std::printf("[ feedback loop ] %s: the exact limit on 2^15 bins is %.4f dB from 2^20's\n", names[r], d);
            worst = std::max(worst, d);
        }
        EXPECT_LE(worst, 0.02);
    }


    // MuTap's TwoMicLoop.OneMicDryLoopIsClosedLoopSim: with one microphone and the loop open, the
    // loop around the battery's room is the battery's closed-loop simulation at a forward delay of
    // the round trip, K z^-d F, sample for sample, so a row that bisects its dry loop on the one and
    // its canceller's loop on the other (ReferenceDelayAlignsTheDirectPath's claim) compares like
    // with like. In double, on the rehearsal room at 480 frames, 3 dB under its exact limit, on 2,000
    // hops of the held note at seed 2, the loop ringing; MuTap measured a difference of 0 between its
    // two harnesses. On the hosts alone, its 2,000 hops of double past the M55's heap.
    // @relation(CAT-FEEDBACK-LOOP-006, scope=function)
    TEST(feedback_loop_closed, OneMicOpenLoopIsTheClosedLoopSim) {
        const std::vector<double> path = karaoke_room<double>(catenae_test::rooms::rehearsal, 0);
        const double              gain = cn::exact_msg_db(path, k_s1, k_exact_bins) - 3.0;
        const double              g    = std::pow(10.0, gain / 20.0);
        const std::vector<double> v    = cn::voiced_near_end<double>(2000 * k_hop, 2);
        using loop_t                   = afc_loop<1, double>;
        const loop_t                        loop{{0u, false}, afc<1, double>(), afc_forward<1>(g)};
        held<loop_t>                        m(loop, nullptr);
        room_sim<double>                    room({path}, k_electric, k_hop);
        cn::closed_loop_sim<double>::config cc;
        cc.feedback_path   = path;
        cc.hop_size        = k_hop;
        cc.forward_delay   = k_s1;
        cc.forward_gain_db = gain;
        cn::closed_loop_sim<double> sim(cc);
        double                      worst = 0.0;
        double                      peak  = 0.0;
        for (std::size_t blk = 0; blk < 2000; ++blk) {
            const double* x[] = {&v[blk * k_hop]};
            static_cast<void>(room.step(loop, *m.state, *m.workspace, x));
            static_cast<void>(sim.step(x[0], static_cast<cn::open_loop*>(nullptr)));
            for (std::size_t i = 0; i < k_hop; ++i) {
                worst = std::max(worst, std::abs(room.mic_hop(0)[i] - sim.error_hop()[i]));
                peak  = std::max(peak, std::abs(sim.error_hop()[i]));
            }
        }
        std::printf("[ feedback loop ] one microphone open: the largest difference from the closed-loop simulation "
                    "%g, its peak %g\n",
                    worst, peak);
        EXPECT_GT(peak, 1.0); // the loop rings, 3 dB under its limit
        EXPECT_LE(worst, 1e-9 * peak);
    }


    /// MuTap's dry two-microphone loop's limit (its `open_limit_db`): the loop around `paths` at a
    /// round trip of `round_trip` frames, the canceller bypassed, in double, bisected to 0.1 dB
    /// between 10 dB under `exact` and 10 over on 10 s of the unison pair at seeds 12 and 1012, a
    /// howl a hop of the bus at an RMS of 100.
    double dry_two_mic_db(const std::vector<std::vector<double>>& paths, std::size_t round_trip, double exact) {
        constexpr std::size_t                    hops = 7500;
        const std::array<std::vector<double>, 2> v    = {cn::voiced_near_end<double>(hops * k_hop, 12, 160),
                                                         cn::voiced_near_end<double>(hops * k_hop, 1012, 160)};
        using loop_t                                  = afc_loop<2, double>;
        const auto howls                              = [&](double gain_db) {
            const double     g = std::pow(10.0, gain_db / 20.0);
            const loop_t     loop{{0u, false}, afc<2, double>(), afc_forward<2>(g)};
            held<loop_t>     m(loop, nullptr);
            room_sim<double> room(paths, round_trip - (k_hop - 1), k_hop);
            for (std::size_t blk = 0; blk < hops; ++blk) {
                const double* x[] = {&v[0][blk * k_hop], &v[1][blk * k_hop]};
                if (room.step(loop, *m.state, *m.workspace, x) / g >= 100.0) {
                    return true;
                }
            }
            return false;
        };
        double lo = exact - 10.0;
        double hi = exact + 10.0;
        if (howls(lo)) {
            return lo;
        }
        while (hi - lo > 0.1) {
            const double mid = 0.5 * (lo + hi);
            if (howls(mid)) {
                hi = mid;
            }
            else {
                lo = mid;
            }
        }
        return lo;
    }


    // MuTap's TwoMicLoop.DryTwoMicLimitIsTheSummedPaths: the dry loop of two microphones, the
    // canceller bypassed and the two residuals summed, howls at the exact limit of the two paths'
    // sum, the loop from the bus to the bus being K z^-d (F0 + F1). Bisected to 0.1 dB on 10 s of the
    // unison pair with no leakage, in double, on the cabin's two windows (taps 0 and 256 on) and on
    // mt5 and mt9, at 480 and 960 frames. MuTap's code at c6ce7a7 gives here what its comment
    // quotes: on both pairs +0.08 dB over the exact limit at 480 and +0.16 at 960. The gate is
    // MuTap's, within 1 dB. On the hosts alone, its bisections' probes past the M55's time.
    // @relation(CAT-FEEDBACK-LOOP-016, scope=function)
    TEST(feedback_loop_closed, DryTwoMicLimitIsTheSummedPaths) {
        const char* const                      names[] = {"cabin", "mt5 + mt9"};
        const std::vector<std::vector<double>> pairs[] = {
            {karaoke_room<double>(catenae_test::rooms::cabin, 0),
             karaoke_room<double>(catenae_test::rooms::cabin, 0, 256)},
            {karaoke_room<double>(nullptr, 5), karaoke_room<double>(nullptr, 9)}};
        for (std::size_t p = 0; p < 2; ++p) {
            std::vector<double> sum(pairs[p][0].size());
            for (std::size_t i = 0; i < sum.size(); ++i) {
                sum[i] = pairs[p][0][i] + pairs[p][1][i];
            }
            for (const std::size_t round_trip : {k_s1, std::size_t{960}}) {
                const double exact = cn::exact_msg_db(sum, round_trip, k_exact_bins);
                const double open  = dry_two_mic_db(pairs[p], round_trip, exact);
                std::printf("[ feedback loop ] %s at %u frames: the dry two-microphone limit %+.2f dB, the exact %+.2f "
                            "(%+.2f; MuTap's %s)\n",
                            names[p], static_cast<unsigned>(round_trip), open, exact, open - exact,
                            round_trip == k_s1 ? "+0.08" : "+0.16");
                EXPECT_NEAR(open, exact, 1.0) << names[p] << " at " << round_trip;
            }
        }
    }


    // Where this build's double engine takes no transform of the exact limit's 2^20 frames (vDSP's
    // longest is 65,536), the path's spectrum is the battery's radix-2 transform: on the cabin over
    // 2^15 frames, which every engine takes, its bins are the engine's within 1e-12 of the largest
    // (the ends' imaginary parts, which are not bins, left out).
    // @relation(CAT-FEEDBACK-LOOP-009, CAT-FEEDBACK-LOOP-010, scope=function)
    TEST(feedback_loop_closed, RadixTwoSpectrumIsTheEngines) {
        const std::vector<float>                    cabin = karaoke_room(catenae_test::rooms::cabin, 0);
        constexpr std::size_t                       n     = std::size_t{1} << 15;
        const std::vector<catenae::complex<double>> ours  = cn::radix2_spectrum(cabin, n);
        const std::vector<catenae::complex<double>> its   = cn::path_spectrum(cabin, n);
        ASSERT_EQ(ours.size(), its.size());
        double largest = 0.0;
        double worst   = 0.0;
        for (std::size_t k = 0; k < its.size(); ++k) {
            const bool   end = k == 0 || k + 1 == its.size();
            const double im  = end ? 0.0 : its[k].im;
            largest          = std::max(largest, std::hypot(its[k].re, im));
            worst            = std::max(worst, std::hypot(ours[k].re - its[k].re, (end ? 0.0 : ours[k].im) - im));
        }
        std::printf("[ feedback loop ] cabin over 2^15 frames: the radix-2 spectrum is the engine's within %.3g of "
                    "its largest bin\n",
                    worst / largest);
        EXPECT_LT(worst / largest, 1e-12);
    }

#endif

    // The reference's delay, 384 frames, puts the direct path near tap 32 of the filter, as MuTap's
    // alignment does. The loop period the loop writes is B + d, 448 frames, where MuTap's detector
    // read the round trip, 480: the margin is the difference.
    // @relation(CAT-FEEDBACK-LOOP-009, scope=function)
    TEST(feedback_loop_closed, ReferenceDelayAlignsTheDirectPath) {
        const afc_loop<1> loop{{static_cast<std::uint32_t>(k_aligned), true}, afc<1>(), afc_forward<1>(1.0f)};
        std::printf("[ feedback loop ] the loop period %" PRIu32 " frames, MuTap's %u\n", loop.loop_period(),
                    static_cast<unsigned>(k_s1));
        EXPECT_EQ(loop.loop_period(), k_hop + k_aligned);
        reference_delay_aligns_the_direct_path();
    }

    // Two microphones on two rooms (cabin, mt5) on one aligned reference, independent speech at
    // each, the bus at the exact limit of the two paths' sum less 6 dB, 1500 hops: both filters
    // converge and the bus stays finite; no added stable gain is claimed. The claim over the five
    // seed sets, the canary set 0. MuTap measured (float, sets 0 to 4): uncertainty cabin -19.04 to
    // -19.31 dB and mt5 -18.76 to -18.95, misalignment cabin -6.19 to -7.01 dB and mt5 -5.87 to
    // -6.54, the bus's largest hop RMS 2.898 to 3.232.
    // @relation(CAT-FEEDBACK-LOOP-010, scope=function)
    TEST(feedback_loop_closed, TwoMicsBothConverge) {
        const unsigned sets = CATENAE_TEST_CANCELLER_CLAIMS ? cn::claim_seed_sets : 1u;
        for (unsigned set = 0; set < sets; ++set) {
            const two_mic_run r = run_two_mics(cn::seed_in_set(2, set), 1500);
            std::printf("[ feedback loop ] two microphones, set %u: uncertainty %+.2f / %+.2f dB, misalignment "
                        "%+.2f / %+.2f dB, taps %u (true %u) / %u (true %u), the bus's largest RMS %.3f\n",
                        set, r.unc_db[0], r.unc_db[1], r.mis_db[0], r.mis_db[1], static_cast<unsigned>(r.tap[0]),
                        static_cast<unsigned>(r.true_tap[0]), static_cast<unsigned>(r.tap[1]),
                        static_cast<unsigned>(r.true_tap[1]), r.peak_rms);
            EXPECT_TRUE(r.finite) << "set " << set;
            EXPECT_LT(r.peak_rms, 100.0) << "set " << set << ": MuTap measured 3.232 at most";
            for (std::size_t m = 0; m < 2; ++m) {
                EXPECT_LT(r.unc_db[m], -16.0) << "set " << set << " mic " << m << ": MuTap measured -18.76 at most";
                EXPECT_LT(r.mis_db[m], -4.0) << "set " << set << " mic " << m << ": MuTap measured -5.87 at most";
            }
        }
    }

#if CATENAE_TEST_CANCELLER_CLAIMS || !defined(CATENAE_TEST_EMULATED)

    /// What MuTap's two singers sing: independent speech, or the unison pair, one held note at 300 Hz
    /// at both, whose seeds move only the floor under it, so the two are locked in phase.
    enum class singers { speech, unison };


    /// The two microphones' near ends over `n` frames, MuTap's `make_scenario`'s: singer j at
    /// `seed` + 1000 j, each heard at the other's microphone through its leakage path 10 dB down,
    /// made in double and taken to float.
    std::array<std::vector<float>, 2> leaked_near_ends(singers who, std::size_t n, unsigned seed) {
        std::array<std::vector<double>, 2> own;
        for (unsigned j = 0; j < 2; ++j) {
            own[j] = who == singers::speech ? cn::ar_near_end<double>(n, seed + 1000 * j)
                                            : cn::voiced_near_end<double>(n, seed + 1000 * j, 160);
        }
        std::array<std::vector<float>, 2> x;
        for (std::size_t m = 0; m < 2; ++m) {
            const std::vector<double> heard = cn::near_end_at(m, own[m], own[1 - m], -10.0);
            x[m].assign(heard.size(), 0.0f);
            for (std::size_t i = 0; i < heard.size(); ++i) {
                x[m][i] = static_cast<float>(heard[i]);
            }
        }
        return x;
    }


    // MuTap's TwoMicSmoke.BothMicsConvergeOnTheSharedReference: two microphones in mt5 and mt9 on
    // the aligned reference, each hearing the other's singer through a leakage path 10 dB down,
    // from reset at the exact limit of the two paths' sum less 6 dB for 1500 hops: both filters
    // converge and the bus stays finite, for independent speech and for the unison pair, the worst
    // case, two held notes locked in phase. The claim over the five seed sets, the canary set 0, on
    // the hosts alone: the M55 runs the two microphones' loop in TwoMicsBothConverge. MuTap's code
    // at c6ce7a7 gives here what its comment quotes (float): speech uncertainty -17.98 to -17.67 dB
    // (medians -17.80 and -17.89), misalignment -5.99 to -4.50 (medians -4.58 and -5.69), the bus's
    // largest hop RMS at most 3.78; unison uncertainty -15.34 to -10.65 (medians -11.18 and -13.60),
    // at most 3.14, its misalignment +6.05 to +14.61 and not gated, since after a held note the
    // estimate carries the closed loop's bias and not the room. The gates are MuTap's: the bus finite
    // and its largest RMS under 20, and each microphone's median uncertainty under -14 dB and
    // misalignment under -3 for speech, its uncertainty under -7 for the unison pair. The claim
    // measures speech within 0.01 dB of MuTap's values in every set, the bus at 3.79 at most; and the
    // unison pair's uncertainty -14.26 to -10.13 dB (medians -12.14 and -13.05), the bus at 3.14 at
    // most, its misalignment +7.54 to +15.28. MuTap's harness applies the forward gain in double,
    // where the loop's gain stage multiplies in float; with its gain in float MuTap's harness gave
    // this loop's unison values in set 0 before the pitch search by transform (-10.83 and -12.88 dB,
    // +12.67 and +9.26), so the held note, locked in phase at both microphones, moves with the gain's
    // last bit and with the prewhitening's, as speech does not.
    // @relation(CAT-FEEDBACK-LOOP-017, scope=function)
    TEST(feedback_loop_closed, TwoMicsConvergeThroughLeakage) {
        const unsigned                        sets  = CATENAE_TEST_CANCELLER_CLAIMS ? cn::claim_seed_sets : 1u;
        const std::vector<std::vector<float>> paths = {karaoke_room(nullptr, 5), karaoke_room(nullptr, 9)};
        for (const singers who : {singers::speech, singers::unison}) {
            const char*         name = who == singers::speech ? "speech" : "unison";
            std::vector<double> unc[2];
            std::vector<double> mis[2];
            for (unsigned set = 0; set < sets; ++set) {
                const two_mic_run r =
                    run_two_mics(paths, leaked_near_ends(who, 1500 * k_hop, cn::seed_in_set(2, set)), 1500);
                std::printf("[ feedback loop ] two microphones through leakage, %s, set %u: uncertainty %+.2f / "
                            "%+.2f dB, misalignment %+.2f / %+.2f dB, the bus's largest RMS %.2f\n",
                            name, set, r.unc_db[0], r.unc_db[1], r.mis_db[0], r.mis_db[1], r.peak_rms);
                EXPECT_TRUE(r.finite) << name << " set " << set;
                EXPECT_LT(r.peak_rms, 20.0) << name << " set " << set << ": MuTap measured 3.78 at most";
                for (std::size_t m = 0; m < 2; ++m) {
                    unc[m].push_back(r.unc_db[m]);
                    mis[m].push_back(r.mis_db[m]);
                }
            }
            for (std::size_t m = 0; m < 2; ++m) {
                if (who == singers::speech) {
                    EXPECT_LT(cn::median(unc[m]), -14.0) << "speech mic " << m << ": MuTap measured -17.80 at most";
                    EXPECT_LT(cn::median(mis[m]), -3.0) << "speech mic " << m << ": MuTap measured -4.58 at most";
                }
                else {
                    EXPECT_LT(cn::median(unc[m]), -7.0) << "unison mic " << m << ": MuTap measured -11.18 at most";
                }
            }
        }
    }

#endif

#endif

} // namespace
