// A named emit answers to its name and not to its generator's type.
#include "common.h"
int main() {
    const auto lead = catenae::chain(catenae::name<voice>(catenae::emit{k_saw}));
    catenae::memory_of<decltype(lead)> memory{};
    lead.reset(memory.state);
    std::vector<float> sound(128), pitch(64, 0.01f);
    return static_cast<int>(lead.process(memory, sound, sound, catenae::control<saw_t, catenae::unit::frequency>(pitch)));
}
