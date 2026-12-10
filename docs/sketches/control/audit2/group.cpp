// The second audit's check of 3.2's second refusal against 3.10's rows, on the library as it
// stands: the input group of what `steady` would hold with a stage ahead of its block stage, and
// of a chain that ends in a decimator. Throwaway; audit2_checks.py builds and runs it.
#include <cstdio>

#include "catenae/catenae.h"
#include "catenae_fixtures/stages.h"

int main() {
    using namespace catenae;
    using region = chain<gain<float, 2>, catenae_fixtures::block_stage<2, 16>>;
    using tail   = chain<gain<float, 2>, down2<float, 2>>;
    std::printf("  chain<gain, block_stage<2, 16>>: input_group %zu; steady of it: input_group %zu\n",
                stage_traits<region>::input_group, stage_traits<steady<region>>::input_group);
    std::printf("  chain<gain, down2>: input_group %zu\n", stage_traits<tail>::input_group);
    return 0;
}
