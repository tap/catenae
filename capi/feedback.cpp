/// @file feedback.cpp
/// @brief The C ABI's section for notebooks/feedback.ipynb: the loop of examples/feedback.h, its
/// guard's thresholds set and read and its three events; bare cancellers at a hop of 64 frames and
/// 4 partitions, each made from numbers, for the closed loop the notebook writes around them; and
/// the loop of a talker who pauses, each core made from numbers.
//
// Copyright 2026 Timothy Place

#include "feedback.h"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <type_traits>
#include <utility>

#include "catenae/canceller.h"
#include "catenae/chain.h"
#include "catenae/expected.h"
#include "catenae/feedback_loop.h"
#include "catenae/mix.h"
#include "catenae_c_definitions.h"

namespace catenae_c_types {

    namespace feedback_section {

        /// The bare cancellers' geometry: MuTap's notebook's, 4 partitions of 64 frames, 256 taps.
        inline constexpr std::size_t hop = 64;

        /// The rate the presets are read at.
        inline constexpr float rate = 48000.0f;

        using naive_t      = catenae::canceller<float, 1, 1, hop, 4, catenae::nlms>;
        using pem_t        = catenae::canceller<float, 1, 1, hop, 4, catenae::nlms, example::speech>;
        using pem_warped_t = catenae::canceller<float, 1, 1, hop, 4, catenae::nlms, example::warped>;
        using pem_kalman_t = catenae::canceller<float, 1, 1, hop, 4, catenae::kalman, example::speech>;

        /// The pauses' cancellers: the test's, 16 partitions of 64 frames on the speech cascade.
        using kalman16_t = catenae::canceller<float, 1, 1, hop, 16, catenae::kalman, example::speech>;
        using nlms16_t   = catenae::canceller<float, 1, 1, hop, 16, catenae::nlms, example::speech>;

        /// The loop around a pauses' canceller, the residual at a gain as its forward path.
        template <typename C>
        using loop_of = catenae::feedback_loop<C, example::forward_t, 512>;

        template <typename Stage>
        constexpr auto chained(const Stage& s) noexcept {
            return catenae::chain(s);
        }

        template <typename Stage>
        using chained_t = decltype(chained(std::declval<Stage>()));

        /// The path from the reference to the microphone, its `Taps` taps, through a workspace of
        /// its own.
        template <typename C, std::size_t Taps>
        void path_of(const catenae::state_of<C>& st, float* out) noexcept {
            typename C::workspace ws{};
            C::path(st, ws, 0, 0, catenae::span<float>(out, Taps));
        }

        /// A canceller of `spec`; its spec is valid, so the designer cannot refuse it.
        template <typename C>
        catenae::expected<chained_t<C>, catenae::status> made(const typename C::spec_type& spec) noexcept {
            const auto c = C::from_spec(spec);
            if (!c) {
                return catenae::unexpected(c.error());
            }
            return chained(*c);
        }

        /// A pauses' loop of 95 frames' delay past a hop, closed, at `gain`.
        template <typename C>
        catenae::expected<chained_t<loop_of<C>>, catenae::status> loop(const typename C::spec_type& spec,
                                                                       float                        gain) noexcept {
            const auto c = C::from_spec(spec);
            if (!c) {
                return catenae::unexpected(c.error());
            }
            return chained(
                loop_of<C>{typename loop_of<C>::design_type{example::loop_delay, true}, *c, example::forward_at(gain)});
        }

        /// The NLMS core's spec at the preset, its gates on or off.
        template <typename C>
        typename C::spec_type nlms_spec(bool ipc_step_scaling, float transient_freeze_ratio) noexcept {
            return C::spec_type::feedback(rate, hop)
                .with_ipc_step_scaling(ipc_step_scaling)
                .with_transient_freeze_ratio(transient_freeze_ratio);
        }

        /// A value set into one threshold only: the other not a number, which the guard keeps.
        inline constexpr float kept = std::numeric_limits<float>::quiet_NaN();

        /// The example's canceller, inside its loop.
        using loop_t = example::loop_t;

    } // namespace feedback_section

    /// The example's loop: the microphone in, the feed out; the forward path's gain and the guard's
    /// two thresholds set between calls, its reading read, and its three events.
    struct feedback {
        using type = std::remove_const_t<example::feedback_t>;

        static type shipped() noexcept {
            return example::feedback;
        }

        /// The forward path's weight of the residual, the system's gain.
        static void set_gain(type& c, float gain) noexcept {
            c.stage<feedback_section::loop_t>().forward().set_design(example::forward_at(gain).design());
        }

        /// The guard's threshold of D, in dB, as the soundcheck suggests it; re-arms the guard.
        static void set_d_threshold(type& c, float d_db) noexcept {
            example::feedback_canceller& k = c.stage<feedback_section::loop_t>().canceller();
            k.set_design(k.design().with_guard(k.design().guard().with_thresholds(0, d_db, feedback_section::kept)));
        }

        /// The guard's threshold of A', in dB; re-arms the guard.
        static void set_a_threshold(type& c, float a_db) noexcept {
            example::feedback_canceller& k = c.stage<feedback_section::loop_t>().canceller();
            k.set_design(k.design().with_guard(k.design().guard().with_thresholds(0, feedback_section::kept, a_db)));
        }

        /// The guard's reading: its mode (as howl_guard_mode numbers them), gain and level in dB,
        /// strikes, trips, ducks and re-arms, the last hop's A' and D, the last soundcheck's hops
        /// and suggested thresholds of D and A' in dB, and whether a soundcheck samples.
        static void guard(const type&, const catenae::state_of<type>& st, float* out) noexcept {
            const auto r = example::feedback_canceller::reading(
                feedback_section::loop_t::canceller_state(type::stage_state<feedback_section::loop_t>(st)));
            const auto& g = r.microphones[0].guard;
            out[0]        = static_cast<float>(g.mode);
            out[1]        = g.gain_db;
            out[2]        = g.level_db;
            out[3]        = static_cast<float>(g.strikes);
            out[4]        = static_cast<float>(g.trips);
            out[5]        = static_cast<float>(g.ducks);
            out[6]        = static_cast<float>(g.rearms);
            out[7]        = g.uncertainty;
            out[8]        = g.shadow;
            out[9]        = static_cast<float>(g.soundcheck.hops);
            out[10]       = g.soundcheck.d_db;
            out[11]       = g.soundcheck.a_db;
            out[12]       = r.soundchecking ? 1.0f : 0.0f;
        }

        /// The canceller's estimate of the path from the feed to the microphone, 1024 taps.
        static void path(const type&, const catenae::state_of<type>& st, float* out) noexcept {
            feedback_section::path_of<example::feedback_canceller, 1024>(
                feedback_section::loop_t::canceller_state(type::stage_state<feedback_section::loop_t>(st)), out);
        }

        /// The soundcheck starts sampling D and A' from the next hop.
        static void begin_soundcheck(const type& c, catenae::state_of<type>& st) noexcept {
            c.stage<feedback_section::loop_t>().canceller().begin_soundcheck(
                feedback_section::loop_t::canceller_state(type::stage_state<feedback_section::loop_t>(st)));
        }

        /// The soundcheck ends: its statistics and suggested thresholds into the reading.
        static void end_soundcheck(const type& c, catenae::state_of<type>& st) noexcept {
            c.stage<feedback_section::loop_t>().canceller().end_soundcheck(
                feedback_section::loop_t::canceller_state(type::stage_state<feedback_section::loop_t>(st)));
        }

        /// The guard's back-off cleared: no strike, a level of 0 dB.
        static void clear(const type& c, catenae::state_of<type>& st) noexcept {
            c.stage<feedback_section::loop_t>().canceller().clear(
                feedback_section::loop_t::canceller_state(type::stage_state<feedback_section::loop_t>(st)));
        }
    };

    /// The NLMS core with no prewhitening, MuTap's naive canceller: the reference and the
    /// microphone in, the reference, the residual and the estimate out; make() takes the relative
    /// regularization and the two gates.
    struct naive {
        using type = feedback_section::chained_t<feedback_section::naive_t>;

        static type shipped() noexcept {
            return *make(0.01, 0, 0.0);
        }

        static catenae::expected<type, catenae::status> make(double relative_regularization, int ipc_step_scaling,
                                                             double transient_freeze_ratio) noexcept {
            return feedback_section::made<feedback_section::naive_t>(
                feedback_section::nlms_spec<feedback_section::naive_t>(ipc_step_scaling != 0,
                                                                       static_cast<float>(transient_freeze_ratio))
                    .with_relative_regularization(static_cast<float>(relative_regularization)));
        }

        /// The path's estimate, 256 taps.
        static void path(const type&, const catenae::state_of<type>& st, float* out) noexcept {
            feedback_section::path_of<feedback_section::naive_t, 256>(type::stage_state<0>(st), out);
        }

        /// The IPC of the last hop that adapted.
        static void ipc(const type&, const catenae::state_of<type>& st, float* out) noexcept {
            out[0] = feedback_section::naive_t::reading(type::stage_state<0>(st)).microphones[0].ipc;
        }
    };

    /// The NLMS core behind the speech cascade, MuTap's PEM canceller; make() takes the two gates.
    struct pem {
        using type = feedback_section::chained_t<feedback_section::pem_t>;

        static type shipped() noexcept {
            return *make(0, 0.0);
        }

        static catenae::expected<type, catenae::status> make(int    ipc_step_scaling,
                                                             double transient_freeze_ratio) noexcept {
            return feedback_section::made<feedback_section::pem_t>(feedback_section::nlms_spec<feedback_section::pem_t>(
                ipc_step_scaling != 0, static_cast<float>(transient_freeze_ratio)));
        }

        /// The path's estimate, 256 taps.
        static void path(const type&, const catenae::state_of<type>& st, float* out) noexcept {
            feedback_section::path_of<feedback_section::pem_t, 256>(type::stage_state<0>(st), out);
        }

        /// The IPC of the last hop that adapted, on the prewhitened pair.
        static void ipc(const type&, const catenae::state_of<type>& st, float* out) noexcept {
            out[0] = feedback_section::pem_t::reading(type::stage_state<0>(st)).microphones[0].ipc;
        }
    };

    /// The NLMS core behind the warped predictor; make() takes the IPC step scaling.
    struct pem_warped {
        using type = feedback_section::chained_t<feedback_section::pem_warped_t>;

        static type shipped() noexcept {
            return *make(0);
        }

        static catenae::expected<type, catenae::status> make(int ipc_step_scaling) noexcept {
            return feedback_section::made<feedback_section::pem_warped_t>(
                feedback_section::nlms_spec<feedback_section::pem_warped_t>(ipc_step_scaling != 0, 0.0f));
        }

        /// The path's estimate, 256 taps.
        static void path(const type&, const catenae::state_of<type>& st, float* out) noexcept {
            feedback_section::path_of<feedback_section::pem_warped_t, 256>(type::stage_state<0>(st), out);
        }
    };

    /// The Kalman core behind the speech cascade; make() takes its transient floor, 0 off.
    struct pem_kalman {
        using type = feedback_section::chained_t<feedback_section::pem_kalman_t>;

        static type shipped() noexcept {
            return *make(0.0);
        }

        static catenae::expected<type, catenae::status> make(double transient_floor) noexcept {
            return feedback_section::made<feedback_section::pem_kalman_t>(
                feedback_section::pem_kalman_t::spec_type::feedback(feedback_section::rate, feedback_section::hop)
                    .with_transient_floor(static_cast<float>(transient_floor)));
        }

        /// The path's estimate, 256 taps.
        static void path(const type&, const catenae::state_of<type>& st, float* out) noexcept {
            feedback_section::path_of<feedback_section::pem_kalman_t, 256>(type::stage_state<0>(st), out);
        }
    };

    /// The pauses' loop on the Kalman core: the microphone in, the feed out; make() takes the
    /// transient floor, 0 off, and the forward path's gain.
    struct loop_kalman {
        using type = feedback_section::chained_t<feedback_section::loop_of<feedback_section::kalman16_t>>;

        static type shipped() noexcept {
            return *make(0.0, 1.0);
        }

        static catenae::expected<type, catenae::status> make(double transient_floor, double gain) noexcept {
            return feedback_section::loop<feedback_section::kalman16_t>(
                feedback_section::kalman16_t::spec_type::feedback(feedback_section::rate, feedback_section::hop)
                    .with_transient_floor(static_cast<float>(transient_floor)),
                static_cast<float>(gain));
        }
    };

    /// The pauses' loop on the NLMS core; make() takes whether its gates are on (the IPC step
    /// scaling and the transient gate at 4) and the forward path's gain.
    struct loop_nlms {
        using type = feedback_section::chained_t<feedback_section::loop_of<feedback_section::nlms16_t>>;

        static type shipped() noexcept {
            return *make(0, 1.0);
        }

        static catenae::expected<type, catenae::status> make(int gated, double gain) noexcept {
            return feedback_section::loop<feedback_section::nlms16_t>(
                feedback_section::nlms_spec<feedback_section::nlms16_t>(gated != 0, gated != 0 ? 4.0f : 0.0f),
                static_cast<float>(gain));
        }
    };

} // namespace catenae_c_types


CATENAE_C_DEFINE_SECTION(CATENAE_C_FEEDBACK)
