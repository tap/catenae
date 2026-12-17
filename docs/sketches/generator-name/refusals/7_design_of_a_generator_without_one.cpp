// apply_design<generator>() where the generator has no design: a phasor's emit has no set_design().
#include "common.h"
struct level {
    using output_port = catenae::port<float, 2>;
    struct state {};
    static constexpr bool rests_at_zero = true;
    void generate(state&, catenae::span<float>) const noexcept {}
};
template <>
struct catenae::is_generator<level> : std::true_type {};
int main() {
    auto lead = catenae::chain(catenae::emit{level{}});
    catenae::apply_design<level>(lead, 1);
    return 0;
}
