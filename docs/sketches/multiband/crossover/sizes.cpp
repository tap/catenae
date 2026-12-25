// Copyright 2026 Timothy Place

/// @file sizes.cpp
/// @brief The bytes of a crossover on this target: its configuration, its state and its workspace in
/// both forms, and the most bands a design of 512 bytes holds at each order.
///
/// Throwaway (docs/sketches/multiband). It prints what crossover/README.md quotes.

#include <cstddef>
#include <cstdio>
#include <type_traits>

#include "catenae/stage_traits.h"
#include "sketch/band_sum.h"
#include "sketch/crossover.h"

namespace {

    using sketch::crossover;
    using sketch::redesign;

    unsigned long count(std::size_t n) {
        return static_cast<unsigned long>(n);
    }

    template <typename S>
    const char* name_of() {
        return sizeof(S) == 4 ? "float " : "double";
    }

    /// A workspace's bytes: none where it is the library's empty one.
    template <typename Stage>
    constexpr std::size_t workspace_of() {
        return std::is_empty<typename Stage::workspace>::value ? 0 : sizeof(typename Stage::workspace);
    }

    template <typename S, std::size_t Bands, std::size_t Order>
    void row() {
        using stepped  = crossover<S, 1, Bands, Order, redesign::steps>;
        using stepped2 = crossover<S, 2, Bands, Order, redesign::steps>;
        using ramped   = crossover<S, 1, Bands, Order, redesign::ramps>;
        using ramped2  = crossover<S, 2, Bands, Order, redesign::ramps>;
        std::printf("  %s  %2lu   %-4s  %8lu  %6lu  %6lu %6lu  %5lu  %5lu   %5lu  %5lu  %8lu\n", name_of<S>(),
                    count(Bands), Order == 2 ? "LR2" : (Order == 4 ? "LR4" : "LR8"), count(stepped::sections),
                    count(sketch::crossover_words(Order)), count(sizeof(stepped)), count(sizeof(ramped)),
                    count(sizeof(typename stepped::state)), count(sizeof(typename stepped2::state)),
                    count(sizeof(typename ramped::state)), count(sizeof(typename ramped2::state)),
                    count(workspace_of<stepped>() + workspace_of<ramped>()));
    }

    template <typename S, std::size_t Order>
    void rows() {
        row<S, 2, Order>();
        row<S, 3, Order>();
        row<S, 4, Order>();
        row<S, 8, Order>();
        row<S, 10, Order>();
    }

    /// Whether a design of `Bands` at `Order` is within the configuration's 512 bytes in this form.
    template <typename S, std::size_t Bands, std::size_t Order, bool Ramps>
    constexpr bool fits() {
        return (Ramps ? sizeof(sketch::ramped_crossover_design<S, Bands, Order>)
                      : sizeof(sketch::crossover_design<S, Bands, Order>))
               <= catenae::max_configuration_bytes;
    }

    /// The most bands, to the sketch's 16, whose design is within 512 bytes.
    template <typename S, std::size_t Order, bool Ramps, std::size_t Bands = sketch::crossover_max_bands>
    constexpr std::size_t most_bands() {
        if constexpr (Bands <= 2) {
            return 2;
        }
        else {
            return fits<S, Bands, Order, Ramps>() ? Bands : most_bands<S, Order, Ramps, Bands - 1>();
        }
    }

    template <std::size_t Order>
    void most() {
        std::printf("  %5lu  %5lu  %12lu %12lu  %12lu %12lu\n", count(Order), count(sketch::crossover_words(Order)),
                    count(most_bands<float, Order, false>()), count(most_bands<float, Order, true>()),
                    count(most_bands<double, Order, false>()), count(most_bands<double, Order, true>()));
    }

} // namespace


int main() {
    std::printf("A crossover's bytes on this target (a pointer is %lu bytes, svf_numbers %lu).\n", count(sizeof(void*)),
                count(sizeof(catenae::svf_numbers)));
    std::printf(
        "The configuration is the stage, which holds its design; the state is per instance; neither form has a\n");
    std::printf("workspace. The paired form of a side's real poles is %s.\n\n",
                sketch::crossover_pairs_real_poles ? "on" : "off");
    std::printf("                       sections  words  configuration   steps: state  ramps: state\n");
    std::printf("  type    bands order  a channel a split  steps  ramps   1 ch   2 ch    1 ch   2 ch  workspace\n");
    rows<float, 4>();
    rows<float, 8>();
    rows<double, 4>();
    rows<double, 8>();
    std::printf("\nAt LR2, where the paired form makes a side's two real poles one section:\n\n");
    row<float, 4, 2>();
    row<float, 10, 2>();
    row<double, 4, 2>();
    row<double, 10, 2>();
    std::printf("\nband_sum: configuration %lu, state %lu (both empty types), workspace 0, at any count of bands.\n",
                count(sizeof(sketch::band_sum<float, 2, 4>)), count(sizeof(sketch::band_sum<float, 2, 4>::state)));
    std::printf("\nThe most bands, to the sketch's %lu, whose design is within the configuration's %lu bytes:\n\n",
                count(sketch::crossover_max_bands), count(catenae::max_configuration_bytes));
    std::printf("  order  words  float: steps        ramps  double: steps       ramps\n");
    most<1>();
    most<2>();
    most<3>();
    most<4>();
    most<5>();
    most<6>();
    most<7>();
    most<8>();
    most<9>();
    most<10>();
    most<11>();
    most<12>();
    most<13>();
    most<14>();
    most<15>();
    most<16>();
    return 0;
}
