// stage<analyzer>() where two taps hold one analyzer type.
#include "common.h"
using meter_t = catenae::peak_meter<float, 2, 480>;
constexpr auto two = catenae::tap{meter_t{}} | catenae::gain<float, 2>{0.5f, 0} | catenae::tap{meter_t{}};
int main() { return static_cast<int>(sizeof(two.stage<meter_t>())); }
