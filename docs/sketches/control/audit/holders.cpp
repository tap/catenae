#include "catenae/catenae.h"
#include <cstdio>
static std::size_t g_held = 0, g_controlled = 0;
// A stage written as 3.2 asks: its controls declared, and two forms of run.
template <typename S>
class swept : public catenae::one_to_one_immediate {
  public:
    using input_port  = catenae::port<S, 1>;
    using output_port = catenae::port<S, 1>;
    static constexpr bool is_in_place = true;
    struct controls {}; // stands for control_list<control_port<S, unit::frequency>>
    struct state {
        S last;
    };
    static constexpr bool rests_at_zero = true;
    using workspace                     = catenae::no_workspace;
    std::size_t run(state&, workspace&, catenae::span<const S> in, catenae::span<S> out,
                    catenae::span<const S>) const noexcept {
        g_controlled += in.size();
        for (std::size_t i = 0; i < in.size(); ++i) { out[i] = in[i]; }
        return in.size();
    }
    std::size_t run(state&, workspace&, catenae::span<const S> in, catenae::span<S> out) const noexcept {
        g_held += in.size();
        for (std::size_t i = 0; i < in.size(); ++i) { out[i] = in[i]; }
        return in.size();
    }
};
namespace catenae {
template <typename S>
struct is_stage<swept<S>> : std::true_type {};
}
template <typename Chain>
static void drive(const char* what, const Chain& c) {
    static typename Chain::state     st;
    static typename Chain::workspace ws;
    static float in[64], out[256];
    g_held = 0; g_controlled = 0;
    c.reset(st);
    (void)c.process(st, ws, catenae::span<const float>(in), catenae::span<float>(out));
    std::printf("  %-28s compiles; of 64 frames, %zu by the held form and %zu with a control\n", what, g_held, g_controlled);
}
int main() {
    using namespace catenae;
    const swept<float> s{};
    drive("planar_section<1, swept>", chain(planar_section<1, swept<float>>{s}));
    drive("steady{swept}", chain(steady{chain(s)}));
    drive("with_block<16>(swept)", gain<float, 1>{1.0f, 0} | with_block<16>(chain(s)));
    const auto d = agc_design<float, 1>::make(agc_spec{});
    if (d) {
        drive("agc<float, 1, swept>", chain(agc<float, 1, swept<float>>{*d, s}));
    }
    return 0;
}
