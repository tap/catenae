// From the review: a generator type that is also the name of a controlled stage inside another member. Prints 7.
// latency_before<T>() for a T that is a name inside an inner chain and a generator type outside.
#include <catenae/catenae.h>
#include "catenae_fixtures/controlled.h"
#include <cstdio>
using gen_t = catenae_fixtures::counter<2>;   // a generator with no control
using fx_t  = catenae_fixtures::swept<2>;     // a stage with a level control
int main() {
    const auto c = catenae::emit{gen_t{}}
                   | catenae::with_chunk<64>(catenae::delay<float, 2, 7>{} | catenae::name<gen_t>(fx_t{}));
    std::printf("latency_before<gen_t>() = %g\n", static_cast<double>(c.latency_before<gen_t>().nominal));
    return 0;
}
