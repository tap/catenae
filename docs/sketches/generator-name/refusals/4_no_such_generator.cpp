// A generator's type that no emit of the chain holds.
#include "common.h"
int main() {
    const auto lead = catenae::chain(catenae::emit{k_saw});
    return static_cast<int>(lead.stage<tone_t>().generator().design().frequency);
}
