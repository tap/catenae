// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir): what a chain does when a design set between calls
// asks for another backing than its state was bound with. "bound 1" sets a design of the same
// most_partitions and another response, "bound 2" one of more, "bound 3" one of fewer; each
// then runs a hop and prints how the call ended. The program's handler prints the failed
// check's code and leaves, so at the audit level the chain's own check is seen (README.md).

#include <cstdio>
#include <cstdlib>
#include <vector>

#include "catenae/gain.h"
#include "partitioned_fir_sketch.h"

void catenae::check_failed(catenae::check code) noexcept {
    std::printf("check %d failed (catenae/check.h: 73 is backing_changed)\n", static_cast<int>(code));
    std::fflush(stdout);
    std::_Exit(0);
}

int main(int argc, char** argv) {
    constexpr std::size_t hop = 64;
    using stage_t             = sketch::partitioned_fir<float, 1, 1, hop>;
    using design_t            = stage_t::design_type;
    const int           which = argc > 1 ? std::atoi(argv[1]) : 1;
    const std::uint32_t most  = which == 2 ? 7u : which == 3 ? 3u : 5u;

    std::vector<float> first(3 * hop, 0.0f);
    std::vector<float> second(3 * hop, 0.0f);
    first[0]    = 1.0f;
    second[100] = 0.5f;
    std::vector<design_t::bin_type>       table_a(design_t::table_size_for(first.size()));
    std::vector<design_t::bin_type>       table_b(design_t::table_size_for(second.size()));
    std::vector<catenae::complex<double>> work(design_t::workspace_size);
    const catenae::span<catenae::complex<double>, design_t::workspace_size> workspace(work.data(), work.size());
    const auto a = design_t::from_spec(design_t::spec_type{}.with_response(0, 0, first).with_most_partitions(5),
                                       table_a, workspace);
    const auto b = design_t::from_spec(design_t::spec_type{}.with_response(0, 0, second).with_most_partitions(most),
                                       table_b, workspace);
    if (!a || !b) {
        return 2;
    }

    auto c        = catenae::chain(catenae::gain<float, 1>(1.0f, 0u)) | stage_t(*a);
    using chain_t = decltype(c);
    std::vector<catenae::memory_of<chain_t>> memory(1);
    std::vector<catenae::complex<float>>     ring(c.backing_sizes()[0]);
    c.reset(memory[0].state, catenae::backing<stage_t>(ring));
    std::vector<float> in(hop, 1.0f);
    std::vector<float> out(hop);
    static_cast<void>(c.process(memory[0], in, out));

    std::printf("%s level: bound with backing_sizes() {%zu}; a design of most_partitions %u set, backing_sizes() "
                "{%zu}: ",
                CATENAE_CHECKS == CATENAE_CHECKS_AUDIT ? "audit" : "boundary", ring.size(),
                static_cast<unsigned>(most), (catenae::apply_design<stage_t>(c, *b), c.backing_sizes()[0]));
    std::fflush(stdout);
    const std::size_t wrote = c.process(memory[0], in, out);
    std::printf("the call ran, %zu frames, out[36] %g\n", wrote, static_cast<double>(out[36]));
    return 0;
}
