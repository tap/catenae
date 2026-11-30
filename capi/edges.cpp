/// @file edges.cpp
/// @brief The C ABI's section for notebooks/edges.ipynb: the byte paths of examples/edges.cpp.
// Copyright 2026 Timothy Place and the catenae contributors
#include <type_traits>

#include "catenae/chain.h"
#include "catenae/convert.h"
#include "catenae/dither.h"
#include "catenae/gain.h"
#include "catenae/mix.h"
#include "catenae/pack.h"
#include "catenae/sample_format.h"
#include "catenae/sanitize.h"
#include "catenae/unpack.h"
#include "catenae/wire.h"
#include "catenae_c_definitions.h"

namespace catenae_c_types {

    namespace edges {
        namespace wire = catenae::wire;

        /// A codec's 24-bit stereo at the top of 32-bit words in, a gain in float, packed 24-bit out.
        inline constexpr auto path = catenae::chain(catenae::unpack<wire::s24le_in32_msb, 2>{})
                                     | catenae::convert<catenae::q31, float, 2>{} | catenae::gain<2>{0.5f, 0}
                                     | catenae::convert<float, catenae::q31, 2>{}
                                     | catenae::pack<wire::s24le_packed, 2>{};
        /// A host's float stereo in, 16-bit mono out, dithered before its one rounding.
        inline constexpr auto to_sixteen = catenae::chain(catenae::sanitize<2>{}) | catenae::mix<2, 1>{{0.5f, 0.5f}, 64}
                                           | catenae::dither<1, 16>{} | catenae::convert<float, catenae::q15, 1>{}
                                           | catenae::pack<wire::s16le, 1>{};
        /// The same without the dither: what it buys.
        inline constexpr auto undithered = catenae::chain(catenae::sanitize<2>{}) | catenae::mix<2, 1>{{0.5f, 0.5f}, 64}
                                           | catenae::convert<float, catenae::q15, 1>{}
                                           | catenae::pack<wire::s16le, 1>{};
        /// Packed 24-bit little-endian in, big-endian out.
        inline constexpr auto swap24 =
            catenae::chain(catenae::unpack<wire::s24le_packed, 1>{}) | catenae::pack<wire::s24be_packed, 1>{};
    } // namespace edges

    struct edge_path {
        using type = std::remove_cv_t<decltype(edges::path)>;
        static type shipped() noexcept { return edges::path; }
    };
    struct to_sixteen {
        using type = std::remove_cv_t<decltype(edges::to_sixteen)>;
        static type shipped() noexcept { return edges::to_sixteen; }
    };
    struct undithered {
        using type = std::remove_cv_t<decltype(edges::undithered)>;
        static type shipped() noexcept { return edges::undithered; }
    };
    struct swap24 {
        using type = std::remove_cv_t<decltype(edges::swap24)>;
        static type shipped() noexcept { return edges::swap24; }
    };

} // namespace catenae_c_types

CATENAE_C_DEFINE_SECTION(CATENAE_C_EDGES)
