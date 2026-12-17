// From the review: two overlays of one controlled generator type, of different chunks.
// Two overlays of one controlled generator type, with chunks of two sizes: two types today.
#include <catenae/catenae.h>
#include "catenae_fixtures/controlled.h"
using G = catenae_fixtures::leveled<2>;
constexpr auto pair = catenae::gain<float, 2>{1.0f, 0} | catenae::overlay<2, G, 32>{G{}} | catenae::overlay<2, G, 64>{G{}};
int main() { return static_cast<int>(sizeof(catenae::memory_of<decltype(pair)>)); }
