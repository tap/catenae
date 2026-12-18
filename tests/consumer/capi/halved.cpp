/// @file halved.cpp
/// @brief The outside library's C ABI definitions: its trim, shipped at a half and made from a
/// number, by catenae's definitions under the prefix outside_c_.
//
// Copyright 2026 Timothy Place

#include <cstdint>

#include "catenae/chain.h"
#include "catenae/expected.h"
#include "outside/trim.h"
#include "outside_c.h"

#define CATENAE_C_PREFIX outside_c_
#include "catenae_c_definitions.h"

namespace catenae_c_types {

    /// A stereo trim.
    struct halved {
        using type = decltype(catenae::chain(outside::trim<2>{32}));

        static type shipped() noexcept {
            return catenae::chain(outside::trim<2>{32});
        }

        /// A trim of w sixty-fourths, 0 to 64.
        static catenae::expected<type, catenae::status> make(std::int64_t sixty_fourths) noexcept {
            if (sixty_fourths < 0 || sixty_fourths > 64) {
                return catenae::unexpected(catenae::status::out_of_range);
            }
            return catenae::chain(outside::trim<2>{sixty_fourths});
        }
    };

} // namespace catenae_c_types


CATENAE_C_DEFINE_SECTION(OUTSIDE_C_MANIFEST)
