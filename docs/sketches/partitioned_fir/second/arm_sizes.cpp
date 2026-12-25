// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir/second): what a core whose size_t is 32 bits says of the
// revised stage, printed under QEMU (arm.sh): the bytes of the design, the stage and the state by
// sizeof, the most paths a configuration of 512 bytes holds there, and the designer's refusal of a
// ring and of a table whose count of bins does not fit a size_t.

#include <array>
#include <cstdio>

#include "partitioned_fir_sketch2.h"

namespace {

    using sketch2::exchange;

    template <std::size_t In, std::size_t Out, std::size_t Spread = 0, exchange X = exchange::step>
    using stage_t = sketch2::partitioned_fir<float, In, Out, 64, Spread, X>;

    template <std::size_t In, std::size_t Out>
    void row() {
        std::printf("  %2u by %-3u  design %4u B  stage %4u B\n", static_cast<unsigned>(In), static_cast<unsigned>(Out),
                    static_cast<unsigned>(sizeof(typename stage_t<In, Out>::design_type)),
                    static_cast<unsigned>(sizeof(stage_t<In, Out>)));
    }

    std::array<float, 64>                      g_taps;
    std::array<catenae::complex<float>, 65>    g_table;

} // namespace

int main() {
    std::printf("size_t %u bits, a pointer %u\n", static_cast<unsigned>(8 * sizeof(std::size_t)),
                static_cast<unsigned>(8 * sizeof(void*)));
    row<1, 1>();
    row<2, 2>();
    row<4, 4>();
    row<11, 11>();
    row<1, 123>();
    row<1, 124>();
    row<1, 125>();
    std::printf("  2 by 2, Hop 64, the state: step %u B, fade %u B, step spread %u B, fade spread %u B\n",
                static_cast<unsigned>(sizeof(stage_t<2, 2>::state)),
                static_cast<unsigned>(sizeof(stage_t<2, 2, 0, exchange::fade>::state)),
                static_cast<unsigned>(sizeof(stage_t<2, 2, 32>::state)),
                static_cast<unsigned>(sizeof(stage_t<2, 2, 32, exchange::fade>::state)));

    using design_t = stage_t<2, 2>::design_type;
    g_taps.fill(0.0f);
    g_taps[0] = 1.0f;
    const catenae::span<design_t::scratch_type, design_t::scratch_size> scratch(nullptr, std::size_t{0});
    const auto spec = design_t::spec_type{}.with_response(0, 0, g_taps);
    const struct {
        std::uint32_t most;
    } rows[] = {{1u}, {33038209u}, {33038210u}, {0xFFFFFFFFu}};
    for (const auto& r : rows) {
        const auto made = design_t::from_spec(spec.with_most_partitions(r.most), g_table, scratch);
        std::printf("  most_partitions %10lu: a ring of %10lu bins by ring_size_for (a product in 32 bits gives %10lu): "
                    "from_spec %s\n",
                    static_cast<unsigned long>(r.most), static_cast<unsigned long>(design_t::ring_size_for(r.most)),
                    static_cast<unsigned long>(static_cast<std::uint32_t>(2u * r.most * 65u)),
                    made ? "made" : catenae::status_words(made.error()));
    }
    const design_t::counts_type counts{{16519105u, 16519105u, 16519105u, 16519105u}};
    std::printf("  counts of 16,519,105 a path: table_size %lu bins (a product in 32 bits gives %lu)\n",
                static_cast<unsigned long>(design_t::table_size(counts)),
                static_cast<unsigned long>(static_cast<std::uint32_t>(4u * 16519105u * 65u)));
    return 0;
}
