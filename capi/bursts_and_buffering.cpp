/// @file bursts_and_buffering.cpp
/// @brief The C ABI's section for notebooks/bursts_and_buffering.ipynb: the 128-frame block region
/// of examples/bursts_and_buffering.cpp, bare, in steady<>, and on the far side of a handoff.
//
// Copyright 2026 Timothy Place

#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "catenae/chain.h"
#include "catenae/fed_by.h"
#include "catenae/handoff.h"
#include "catenae/port.h"
#include "catenae/span.h"
#include "catenae/steady.h"
#include "catenae_c_definitions.h"
#include "segmented_region.h"

namespace catenae_c_types {

    namespace bursts {

        inline constexpr auto region = catenae::chain(example::segmented_region<128>{});
        using region_t               = decltype(region);
        inline constexpr auto smooth = catenae::chain(catenae::steady{example::segmented_region<128>{}});
        using smooth_t               = decltype(smooth);

        /// The example's pull side as one junction: pushes of 64 frames into the handoff, and
        /// requests of 64 filled through the region by fed_by, with at most one pull each.
        struct feed {
            using ring_t      = catenae::handoff<float, 1, 1024, 256, 64>;
            using sink_port   = catenae::port<float, 1>;
            using source_port = catenae::port<float, 1>;
            using report_type = catenae::handoff_report;

            static constexpr std::size_t largest_push = 64;
            static constexpr std::size_t largest_pull = 64;

            struct state {
                catenae::state_of<ring_t>               ring;
                catenae::fed_by_state<region_t>         pull;
                catenae::fed_by_workspace<region_t, 64> work;
            };

            ring_t                        ring{};
            std::remove_const_t<region_t> chain = region; // a copy the consumer holds

            void reset(state& st) const noexcept {
                ring.reset(st.ring);
                catenae::reset(chain, st.pull);
            }

            std::size_t push(state& st, catenae::span<const float> in) const noexcept {
                return ring.push(st.ring, in);
            }

            std::size_t pull(state& st, catenae::span<float> out) const noexcept {
                return catenae::fed_by(ring, st.ring, chain, st.pull, st.work, out);
            }

            report_type report(const state& st) const noexcept {
                return ring.report(st.ring);
            }
        };

    } // namespace bursts

    /// The bare region: 0 or 128 frames out for 64 in.
    struct region {
        using type = bursts::region_t;

        static type shipped() noexcept {
            return bursts::region;
        }
    };

    /// The region in steady<>: 64 out for 64 in, 127 frames later; `held` is its FIFO's fill.
    struct smooth {
        using type = bursts::smooth_t;

        static type shipped() noexcept {
            return bursts::smooth;
        }

        static void held(const type&, const catenae::state_of<type>& st, std::uint64_t* out) noexcept {
            *out = type::stage_state<0>(st).held;
        }
    };

    /// The handoff and the region behind it; `fill` is the handoff's fill in frames.
    struct region_feed {
        using type = bursts::feed;

        static type shipped() noexcept {
            return bursts::feed{};
        }

        static void fill(const type& c, const catenae::state_of<type>& st, std::uint32_t* out) noexcept {
            *out = c.report(st).fill_frames;
        }
    };

} // namespace catenae_c_types


CATENAE_C_DEFINE_SECTION(CATENAE_C_BURSTS_AND_BUFFERING)
