/// @file echo.cpp
/// @brief The C ABI's section for notebooks/echo.ipynb: the chains of examples/echo.h, the canceller
/// and the residual suppressor behind it at 16 kHz and at 48 kHz, and each canceller alone, with
/// what each stage reports and the canceller's estimate of the path.
//
// Copyright 2026 Timothy Place

#include "echo.h"

#include <cstddef>

#include "catenae/canceller.h"
#include "catenae/chain.h"
#include "catenae/residual_suppressor.h"
#include "catenae_c_definitions.h"

namespace catenae_c_types {

    namespace echo_section {

        /// The canceller at 48 kHz alone.
        inline constexpr auto canceller_48k = catenae::chain(example::echo_canceller_48k{example::canceller_48k});
        using canceller_48k_t               = decltype(canceller_48k);

        /// The canceller's reading: the last hop's explained ratio, its uncertainty, whether the
        /// latch has certified it, the rescues so far, and the hops processed.
        template <typename C>
        void canceller_reading(const catenae::state_of<C>& st, float* out) noexcept {
            const auto r = C::reading(st);
            out[0]       = r.microphones[0].explained;
            out[1]       = r.microphones[0].uncertainty;
            out[2]       = r.microphones[0].latched ? 1.0f : 0.0f;
            out[3]       = static_cast<float>(r.microphones[0].rescues);
            out[4]       = static_cast<float>(r.hops);
        }

        /// The suppressor's reading: the last hop's explained ratio over its segment, the receive
        /// guard's gain, whether its latch has certified it, and whether the guard last read the far
        /// end active.
        inline void suppressor_reading(const catenae::state_of<example::echo_suppressor>& st, float* out) noexcept {
            const auto r = example::echo_suppressor::reading(st);
            out[0]       = r.microphones[0].explained;
            out[1]       = r.microphones[0].guard;
            out[2]       = r.microphones[0].latched ? 1.0f : 0.0f;
            out[3]       = r.receive_active ? 1.0f : 0.0f;
        }

        /// The path from the far end to the microphone, its `Taps` taps, through a workspace of its
        /// own.
        template <typename C, std::size_t Taps>
        void path_of(const catenae::state_of<C>& st, float* out) noexcept {
            typename C::workspace ws{};
            C::path(st, ws, 0, 0, catenae::span<float>(out, Taps));
        }

    } // namespace echo_section

    /// A wideband call's echo path at 16 kHz: the far end and the microphone in, the send out.
    struct echo_path {
        using type = example::echo_path_t;

        static type shipped() noexcept {
            return example::echo_path;
        }

        /// The canceller's reading, five values.
        static void canceller(const type&, const catenae::state_of<type>& st, float* out) noexcept {
            echo_section::canceller_reading<example::echo_canceller_16k>(type::stage_state<0>(st), out);
        }

        /// The suppressor's reading, four values.
        static void suppressor(const type&, const catenae::state_of<type>& st, float* out) noexcept {
            echo_section::suppressor_reading(type::stage_state<1>(st), out);
        }

        /// The canceller's estimate of the path, 1024 taps.
        static void path(const type&, const catenae::state_of<type>& st, float* out) noexcept {
            echo_section::path_of<example::echo_canceller_16k, 1024>(type::stage_state<0>(st), out);
        }
    };

    /// The same path at 48 kHz.
    struct echo_path_48k {
        using type = example::echo_path_48k_t;

        static type shipped() noexcept {
            return example::echo_path_48k;
        }

        /// The canceller's reading, five values.
        static void canceller(const type&, const catenae::state_of<type>& st, float* out) noexcept {
            echo_section::canceller_reading<example::echo_canceller_48k>(type::stage_state<0>(st), out);
        }

        /// The suppressor's reading, four values.
        static void suppressor(const type&, const catenae::state_of<type>& st, float* out) noexcept {
            echo_section::suppressor_reading(type::stage_state<1>(st), out);
        }

        /// The canceller's estimate of the path, 2048 taps.
        static void path(const type&, const catenae::state_of<type>& st, float* out) noexcept {
            echo_section::path_of<example::echo_canceller_48k, 2048>(type::stage_state<0>(st), out);
        }
    };

    /// The canceller alone at 16 kHz: the far end, the residual and the estimate out.
    struct echo_canceller {
        using type = example::echo_canceller_t;

        static type shipped() noexcept {
            return example::echo_canceller;
        }

        /// Its reading, five values.
        static void canceller(const type&, const catenae::state_of<type>& st, float* out) noexcept {
            echo_section::canceller_reading<example::echo_canceller_16k>(type::stage_state<0>(st), out);
        }

        /// Its estimate of the path, 1024 taps.
        static void path(const type&, const catenae::state_of<type>& st, float* out) noexcept {
            echo_section::path_of<example::echo_canceller_16k, 1024>(type::stage_state<0>(st), out);
        }
    };

    /// The canceller alone at 48 kHz.
    struct echo_canceller_48k {
        using type = echo_section::canceller_48k_t;

        static type shipped() noexcept {
            return echo_section::canceller_48k;
        }

        /// Its reading, five values.
        static void canceller(const type&, const catenae::state_of<type>& st, float* out) noexcept {
            echo_section::canceller_reading<example::echo_canceller_48k>(type::stage_state<0>(st), out);
        }

        /// Its estimate of the path, 2048 taps.
        static void path(const type&, const catenae::state_of<type>& st, float* out) noexcept {
            echo_section::path_of<example::echo_canceller_48k, 2048>(type::stage_state<0>(st), out);
        }
    };

} // namespace catenae_c_types


CATENAE_C_DEFINE_SECTION(CATENAE_C_ECHO)
