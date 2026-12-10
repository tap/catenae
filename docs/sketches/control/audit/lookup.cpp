#include "catenae/catenae.h"
#include <cstdio>
struct cutoff {};
int main() {
    using namespace catenae;
    const auto inner = name<cutoff>(gain<float, 1>{0.5f, 0}) | gain<float, 1>{1.0f, 0};
#if WHICH == 0
    const auto strip = gain<float, 1>{1.0f, 0} | inner;              // flattened: found
#elif WHICH == 1
    const auto strip = gain<float, 1>{1.0f, 0} | with_block<16>(inner);
#elif WHICH == 2
    const auto strip = gain<float, 1>{1.0f, 0} | steady{inner};
#elif WHICH == 3
    struct section {};
    const auto strip = gain<float, 1>{1.0f, 0} | name<section>(inner);
#endif
    std::printf("%f\n", static_cast<double>(strip.template stage<cutoff>().design().level));
    return 0;
}
