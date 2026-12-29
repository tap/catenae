// Copyright 2026 Timothy Place
//
// A multiband past 512 bytes in one arm of a parallel, a dry gain in the other. prove_d54.sh compiles it
// over the library as it is, which refuses the pair as a stage past 512 bytes, and over a copy with
// d54.patch, which compiles it.

#include "catenae/gain.h"
#include "catenae/parallel.h"
#include "catenae/svf.h"
#include "sketch/multiband.h"

namespace {

    using trim  = catenae::gain<float, 2>;
    using band  = catenae::chain<catenae::svf<float, 2>, catenae::svf<float, 2>, trim>;
    using split = sketch::crossover<float, 2, 5, 4, sketch::redesign::steps>;
    using large = sketch::multiband_by_caller<split, band, band, band, band, band>;
    static_assert(sizeof(large) > catenae::max_configuration_bytes, "a chain past a stage's size, which is no trouble");
    static_assert(catenae::stage_traits<large>::input_group == 1, "read");

    using arms = catenae::parallel<trim, large, catenae::align::by_caller>;
    static_assert(catenae::stage_traits<arms>::input_group == 1, "the pair is a stage");

} // namespace
