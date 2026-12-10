#include "catenae/catenae.h"
#include <cstdio>
// A stage that records the first value of each step it runs and how many frames it was given.
static float       g_first[16];
static std::size_t g_frames[16];
static std::size_t g_steps = 0;
class probe : public catenae::one_to_one_immediate {
  public:
    using input_port  = catenae::port<float, 1>;
    using output_port = catenae::port<float, 1>;
    static constexpr bool is_in_place = true;
    struct state {
        float last;
    };
    static constexpr bool rests_at_zero = true;
    using workspace                     = catenae::no_workspace;
    std::size_t run(state&, workspace&, catenae::span<const float> in, catenae::span<float> out) const noexcept {
        if (g_steps < 16) {
            g_frames[g_steps] = in.size();
            ++g_steps;
        }
        for (std::size_t i = 0; i < in.size(); ++i) { out[i] = in[i]; }
        return in.size();
    }
};
namespace catenae {
template <>
struct is_stage<probe> : std::true_type {};
}
struct pair {};
template <typename T>
static void facts(const char* what) {
    using tr = catenae::stage_traits<T>;
    std::printf("  %-44s leaves %zu, ratio %u:%u, frame-synchronous %d\n", what, catenae::detail::leaves_of<T>::k_count,
                static_cast<unsigned>(tr::rate_ratio.up), static_cast<unsigned>(tr::rate_ratio.down),
                static_cast<int>(tr::input_group == 1));
}
int main() {
    using namespace catenae;
    const auto strip = up2<float, 1>{} | down2<float, 1>{} | probe{};
    static decltype(strip)::state     st;
    static decltype(strip)::workspace ws;
    static float in[200], out[200];
    strip.reset(st);
    const std::size_t made = strip.process(st, ws, span<const float>(in), span<float>(out));
    std::printf("  up2 | down2 | probe, 200 frames in: %zu out; the probe's steps:", made);
    for (std::size_t i = 0; i < g_steps; ++i) { std::printf(" %zu", g_frames[i]); }
    std::printf(" (the chain's blocks of 64: 64 64 64 8)\n");
    facts<up2<float, 1>>("up2");
    facts<down2<float, 1>>("down2");
    facts<chain<up2<float, 1>, down2<float, 1>>>("chain<up2, down2>");
    facts<named<pair, chain<up2<float, 1>, down2<float, 1>>>>("named<pair, chain<up2, down2>>");
    facts<oversample<2, gain<float, 1>>>("oversample<2, gain>");
    facts<steady<chain<stft<float, 256, 64, 1>, istft<float, 256, 64, 1>>>>("steady<chain<stft, istft>>");
    return 0;
}
