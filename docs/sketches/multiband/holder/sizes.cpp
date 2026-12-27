// Copyright 2026 Timothy Place

/// @file sizes.cpp
/// @brief The bytes of `each_band` against nested `parallel`s, and of whole multibands, on this target.
///
/// Throwaway (docs/sketches/multiband). It prints what holder/README.md quotes, and returns 1 where
/// the flat holder's workspace is not the smaller or a multiband's two spellings differ.

#include <cstdio>
#include <type_traits>
#include <utility>

#include "catenae/biquad.h"
#include "catenae/fft_fir.h"
#include "catenae/steady.h"
#include "multiband_class.h"
#include "multiband_support.h"
#if defined(SKETCH_HAS_CATEDYN)
#include "catedyn/compressor.h"
#endif

namespace {

    using catenae::delay;
    using catenae::gain;
    using holder_test::count;
    using holder_test::nested;
    using holder_test::repeated;
    using sketch::crossover;
    using sketch::each_band;
    using sketch::multiband;
    using sketch::redesign;

    template <typename Stage>
    constexpr std::size_t state_bytes() {
        return std::is_empty<catenae::state_of<Stage>>::value ? 0 : sizeof(catenae::state_of<Stage>);
    }

    template <typename Stage>
    constexpr std::size_t workspace_bytes() {
        return std::is_empty<catenae::workspace_of<Stage>>::value ? 0 : sizeof(catenae::workspace_of<Stage>);
    }

    template <typename... Stages>
    bool against(const char* what, std::size_t ch, const Stages&... stages) {
        using flat = each_band<Stages...>;
        using deep = decltype(nested(stages...));
        std::printf("  %lu bands of %lu ch, %-24s  each_band %6lu %7lu %6lu   nested parallel %6lu %7lu %6lu\n",
                    count(sizeof...(Stages)), count(ch), what, count(sizeof(flat)), count(state_bytes<flat>()),
                    count(workspace_bytes<flat>()), count(sizeof(deep)), count(state_bytes<deep>()),
                    count(workspace_bytes<deep>()));
        return workspace_bytes<flat>() < workspace_bytes<deep>();
    }

    template <std::size_t Ch, typename Stage, std::size_t... I>
    bool alike_row(const char* what, const Stage& stage, std::index_sequence<I...>) {
        return against(what, Ch, (static_cast<void>(I), stage)...);
    }

    /// Band I a delay of 8 I frames, so every band but the latest waits.
    template <std::size_t Ch, std::size_t... I>
    bool unlike_row(std::index_sequence<I...>) {
        return against("delays of 8 to 8 N", Ch, delay<float, Ch, 8 * (I + 1)>{}...);
    }

    template <std::size_t Bands, std::size_t Ch>
    bool holder_rows() {
        bool ok = alike_row<Ch>("gains", holder_test::level<float, Ch>(1.0), std::make_index_sequence<Bands>{});
        ok &= alike_row<Ch>("matrices, not in place", holder_test::matrix<float, Ch, Ch>(),
                            std::make_index_sequence<Bands>{});
        ok &= unlike_row<Ch>(std::make_index_sequence<Bands>{});
        return ok;
    }

    template <typename Crossover, typename Stage, std::size_t... I>
    bool multiband_row(const char* what, std::index_sequence<I...>) {
        using alias  = multiband<Crossover, repeated<Stage, I>...>;
        using braces = holder_test::multiband_class<Crossover, repeated<Stage, I>...>;
        using around = catenae::chain<gain<float, 2>, braces>; // the class inside a chain is one stage
        using whole  = std::remove_const_t<decltype(catenae::chain<gain<float, 2>>(holder_test::level<float, 2>(1.0))
                                                   | std::declval<const alias&>())>;
        std::printf("  %lu bands, %-34s  %6lu %7lu %6lu   after a gain: flattened %6lu, the class %6lu\n",
                    count(Crossover::bands), what, count(sizeof(alias)), count(state_bytes<alias>()),
                    count(workspace_bytes<alias>()), count(workspace_bytes<whole>()), count(workspace_bytes<around>()));
        return sizeof(alias) == sizeof(braces) && state_bytes<alias>() == state_bytes<braces>()
               && workspace_bytes<alias>() == workspace_bytes<braces>();
    }

    /// A band with a workspace of its own, by itself and in holders of 1, 4 and 8 of it: every band's is
    /// held.
    template <typename Stage>
    void own_workspace_row(const char* what) {
        std::printf("  a band of %-26s %6lu   each_band of 1, 4 and 8 of them %6lu %6lu %6lu\n", what,
                    count(workspace_bytes<Stage>()), count(workspace_bytes<each_band<Stage>>()),
                    count(workspace_bytes<each_band<Stage, Stage, Stage, Stage>>()),
                    count(workspace_bytes<each_band<Stage, Stage, Stage, Stage, Stage, Stage, Stage, Stage>>()));
    }

    template <std::size_t Bands>
    bool multiband_rows() {
        constexpr std::make_index_sequence<Bands> all{};
        bool ok = multiband_row<crossover<float, 2, Bands, 4, redesign::steps>, gain<float, 2>>("steps, gains", all);
        ok &= multiband_row<crossover<float, 2, Bands, 4, redesign::ramps>, gain<float, 2>>("ramps, gains", all);
#if defined(SKETCH_HAS_CATEDYN)
        ok &= multiband_row<crossover<float, 2, Bands, 4, redesign::steps>, catedyn::compressor<float, 2>>(
            "steps, catedyn's compressors", all);
        ok &= multiband_row<crossover<float, 2, Bands, 4, redesign::ramps>, catedyn::compressor<float, 2>>(
            "ramps, catedyn's compressors", all);
#endif
        return ok;
    }

} // namespace

int main() {
    bool ok = true;
    std::printf("bytes, float: configuration, state, workspace (an empty struct counted as 0)\n");
    ok &= holder_rows<2, 1>();
    ok &= holder_rows<2, 2>();
    ok &= holder_rows<4, 2>();
    ok &= holder_rows<8, 2>();
    std::printf("a band with a workspace of its own: its bytes\n");
    using trim = gain<float, 2>;
    own_workspace_row<decltype(std::declval<const trim&>() | std::declval<const trim&>())>("gain | gain, stereo");
    own_workspace_row<catenae::steady<catenae::fft_fir<float, 1, 257, 256>>>("steady<fft_fir>, 257 taps");
    std::printf("whole multibands, stereo, LR4: configuration, state, workspace\n");
    ok &= multiband_rows<2>();
    ok &= multiband_rows<3>();
    ok &= multiband_rows<4>();
    ok &= multiband_rows<8>();
    return ok ? 0 : 1;
}
