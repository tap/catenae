#include <catenae/catenae.h>
#include <cstdio>
int main() {
    const auto f = catenae::svf<float, 2, 1>::from_spec(
        catenae::svf_spec<float>{}.with_response(catenae::svf_response::lowpass).with_frequency(700.0 / 48000.0));
    std::printf("a low-pass with no q given: %s\n", f ? "made" : "refused");
}
