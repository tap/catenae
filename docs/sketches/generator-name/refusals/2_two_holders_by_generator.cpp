// stage<generator>() where an emit and an overlay hold one generator type.
#include "common.h"
constexpr auto two = catenae::emit{tone_t{0.01, 0.1f}} | catenae::overlay{tone_t{0.02, 0.1f}};
int main() { return static_cast<int>(two.stage<tone_t>().generator().design().frequency); }
