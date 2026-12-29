// Copyright 2026 Timothy Place

/// @file sizes_main.cpp
/// @brief The bytes of every type counted on this target: its configuration, state and workspace.
///
/// Throwaway (docs/sketches/multiband). An empty type counts as 0; a count is
/// printed as an int, since newlib-nano's printf has no %zu. Each type is given alone and as the
/// chain of it a row runs; `table` is what a design views, its caller's.

#include <cstdio>
#include <type_traits>

#include "shapes.h"

namespace {

    using shapes::redesign;

    template <typename T>
    constexpr int bytes_of() noexcept {
        return std::is_empty<T>::value ? 0 : static_cast<int>(sizeof(T));
    }

    template <typename Stage>
    void row(const char* name, std::size_t table = 0) {
        std::printf("SIZEOF %-22s stage %5d %6d %6d", name, bytes_of<Stage>(), bytes_of<catenae::state_of<Stage>>(),
                    bytes_of<catenae::workspace_of<Stage>>());
        if constexpr (catenae::is_chain<Stage>::value) {
            std::printf("  chain %5d %6d %6d", bytes_of<Stage>(), bytes_of<catenae::state_of<Stage>>(),
                        bytes_of<catenae::workspace_of<Stage>>());
        }
        else {
            using path = catenae::chain<Stage>;
            std::printf("  chain %5d %6d %6d", bytes_of<path>(), bytes_of<catenae::state_of<path>>(),
                        bytes_of<catenae::workspace_of<path>>());
        }
        std::printf("  table %5d\n", static_cast<int>(table));
    }

    template <std::size_t Bands, std::size_t Order>
    void crossovers() {
        char name[32];
        std::snprintf(name, sizeof name, "xo_steps_b%d_o%d", static_cast<int>(Bands), static_cast<int>(Order));
        row<shapes::split<2, Bands, Order, redesign::steps>>(name);
        std::snprintf(name, sizeof name, "xo_ramps_b%d_o%d", static_cast<int>(Bands), static_cast<int>(Order));
        row<shapes::split<2, Bands, Order, redesign::ramps>>(name);
    }

    template <typename Path>
    void path_row(const char* what, std::size_t bands, const Path&) {
        char name[32];
        std::snprintf(name, sizeof name, "%s_b%d", what, static_cast<int>(bands));
        row<Path>(name);
    }

    template <std::size_t Bands>
    void multibands() {
        path_row("split_sum_steps", Bands, shapes::split_sum<2, Bands, 4, redesign::steps>());
        path_row("split_sum_ramps", Bands, shapes::split_sum<2, Bands, 4, redesign::ramps>());
        path_row("mb_gain_steps", Bands, shapes::multiband<2, Bands, 4, redesign::steps>(shapes::half));
        path_row("mb_gain_ramps", Bands, shapes::multiband<2, Bands, 4, redesign::ramps>(shapes::half));
    }

#if SK_HAS_CATEDYN
    template <std::size_t Bands, std::size_t Order = 4>
    void compressors() {
        const catedyn::compressor<float, 2> bus{example::bus_design};
        path_row(Order == 8 ? "mb_comp_steps_o8" : "mb_comp_steps", Bands,
                 shapes::multiband<2, Bands, Order, redesign::steps>(bus));
        path_row(Order == 8 ? "mb_comp_ramps_o8" : "mb_comp_ramps", Bands,
                 shapes::multiband<2, Bands, Order, redesign::ramps>(bus));
    }
#endif

    template <std::size_t Bands>
    void holders() {
        path_row("each_band", Bands, shapes::flat(shapes::half, std::make_index_sequence<Bands>{}));
        path_row("nested", Bands, shapes::nested<Bands>(shapes::half));
        path_row("balanced", Bands, shapes::balanced<Bands>(shapes::half));
    }

    template <std::size_t Ch, std::size_t Bands, std::size_t Sections, redesign Form = redesign::steps>
    void bank() {
        using stage = shapes::bank<Ch, Bands, Sections, Form>;
        char name[32];
        std::snprintf(name, sizeof name, Form == redesign::ramps ? "bank_ramps_%dx%d_ch%d" : "bank_%dx%d_ch%d",
                      static_cast<int>(Bands), static_cast<int>(Sections), static_cast<int>(Ch));
        row<stage>(name,
                   stage::design_type::holds_by_value ? 0 : sizeof(typename stage::design_type::table_type::rows_type));
    }

    template <std::size_t Ch, std::size_t Sections>
    void meter() {
        char name[32];
        std::snprintf(name, sizeof name, "meter_31x%d_ch%d", static_cast<int>(Sections), static_cast<int>(Ch));
        row<catenae::tap<Ch, shapes::meter<Ch, 31, Sections>>>(
            name, sizeof(typename sketch::filter_bank_design<float, 31, Sections>::table_type::rows_type));
    }

} // namespace

int main() {
    crossovers<2, 4>();
    crossovers<3, 4>();
    crossovers<4, 4>();
    crossovers<5, 4>();
    crossovers<6, 4>();
    crossovers<8, 4>();
    crossovers<2, 8>();
    crossovers<3, 8>();
    crossovers<4, 8>();
    crossovers<2, 1>();
    crossovers<2, 2>();
    crossovers<2, 3>();
    multibands<2>();
    multibands<3>();
    multibands<4>();
    multibands<5>();
    multibands<6>();
    multibands<8>();
#if SK_HAS_CATEDYN
    compressors<2>();
    compressors<3>();
    compressors<4>();
    compressors<5>();
    compressors<6>();
    compressors<3, 8>();
    row<catedyn::compressor<float, 2>>("compressor");
#endif
    path_row("today_gain", 2, shapes::today(shapes::half));
    path_row("today_two_gain", 2, shapes::today_two(shapes::half));
    holders<4>();
    holders<8>();
    bank<1, 10, 1>();
    bank<2, 10, 1>();
    bank<1, 31, 1>();
    bank<2, 31, 1>();
    bank<1, 31, 3>();
    bank<2, 31, 3>();
    bank<1, 24, 1>();
    bank<2, 24, 1>();
    bank<1, 10, 1, redesign::ramps>();
    bank<2, 10, 1, redesign::ramps>();
    bank<1, 31, 1, redesign::ramps>();
    bank<2, 31, 1, redesign::ramps>();
    bank<1, 31, 3, redesign::ramps>();
    bank<2, 31, 3, redesign::ramps>();
    meter<1, 1>();
    meter<2, 1>();
    meter<1, 3>();
    meter<2, 3>();
    row<catenae::svf<float, 2, 4>>("svf_4");
    std::printf("SIZEOF_DONE\n");
    return 0;
}
