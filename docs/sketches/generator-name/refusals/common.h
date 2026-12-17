#include <catenae/catenae.h>
#include <vector>
using saw_t  = catenae::oscillator<float, 2, catenae::oscillator_control::frequency>;
using tone_t = catenae::tone<float, 2>;
struct voice;
constexpr saw_t k_saw{catenae::oscillator_design<float>{}};
