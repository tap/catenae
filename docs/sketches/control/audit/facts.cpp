#include "catenae/catenae.h"
#include <cstdio>
int main() {
    using namespace catenae;
    std::printf("  has_exact_latency: fir<float, 1, 63> %d, biquad<float, 1, 1> %d, svf<float, 1, 1> %d, "
                "chain<biquad, gain> %d, chain<delay, gain> %d\n",
                static_cast<int>(stage_traits<fir<float, 1, 63>>::has_exact_latency),
                static_cast<int>(stage_traits<biquad<float, 1, 1>>::has_exact_latency),
                static_cast<int>(stage_traits<svf<float, 1, 1>>::has_exact_latency),
                static_cast<int>(chain<biquad<float, 1, 1>, gain<float, 1>>::has_exact_latency),
                static_cast<int>(chain<delay<float, 1, 31>, gain<float, 1>>::has_exact_latency));
    std::printf("  bytes of design and of stage: float x1 %zu %zu, double x1 %zu %zu, float x4 %zu %zu, double x4 %zu %zu\n",
                sizeof(svf_design<float, 1>), sizeof(svf<float, 1, 1>), sizeof(svf_design<double, 1>),
                sizeof(svf<double, 1, 1>), sizeof(svf_design<float, 4>), sizeof(svf<float, 1, 4>),
                sizeof(svf_design<double, 4>), sizeof(svf<double, 1, 4>));
    std::printf("  q31 x1 %zu %zu, q15 x1 %zu %zu\n", sizeof(svf_design<q31, 1>), sizeof(svf<q31, 1, 1>),
                sizeof(svf_design<q15, 1>), sizeof(svf<q15, 1, 1>));
    return 0;
}
