// What a generator's type finds, over a checkout with generator_name.patch applied. Throwaway.

#include <catenae/catenae.h>

#include <cstdio>
#include <cstring>
#include <type_traits>
#include <vector>

namespace {

    using saw_t  = catenae::oscillator<float, 2, catenae::oscillator_control::frequency>;
    using tone_t = catenae::tone<float, 2>;
    using emit_t = catenae::emit<2, saw_t>;
    struct voice;

    constexpr saw_t k_saw{catenae::oscillator_design<float>{}.with_amplitude(0.25f)};

    int failures = 0;

    void expect(bool ok, const char* what) {
        std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
        failures += ok ? 0 : 1;
    }

    template <typename Chain, typename... Controls>
    std::vector<float> render(const Chain& chain, std::size_t frames, const Controls&... controls) {
        catenae::memory_of<Chain> memory{};
        chain.reset(memory.state);
        std::vector<float> sound(frames * 2);
        const std::size_t  n = chain.process(memory, sound, sound, controls...);
        sound.resize(n * 2);
        return sound;
    }

    bool same(const std::vector<float>& a, const std::vector<float>& b) {
        return a.size() == b.size() && std::memcmp(a.data(), b.data(), a.size() * sizeof(float)) == 0;
    }

} // namespace

int main() {
    const std::size_t  frames = 4800;
    std::vector<float> pitch(frames);
    for (std::size_t i = 0; i < frames; ++i) {
        pitch[i] = (110.0f + 0.05f * static_cast<float>(i)) / 24000.0f;
    }

    // 1. An emit found by its generator's type, by its own type and by a name: one sound.
    const auto bare    = catenae::chain(catenae::emit{k_saw});
    const auto by_name = catenae::chain(catenae::name<voice>(catenae::emit{k_saw}));
    const auto a       = render(bare, frames, catenae::control<saw_t, catenae::unit::frequency>(pitch));
    const auto b       = render(bare, frames, catenae::control<emit_t, catenae::unit::frequency>(pitch));
    const auto c       = render(by_name, frames, catenae::control<voice, catenae::unit::frequency>(pitch));
    expect(a.size() == frames * 2 && same(a, b), "control<generator> is control<emit<Ch, generator>>, bit for bit");
    expect(same(a, c), "and is the named emit's, bit for bit");

    // 2. stage<generator>() is the emit, and its state the generator's.
    static_assert(std::is_same<decltype(bare.stage<saw_t>()), const emit_t&>::value);
    static_assert(std::is_same<decltype(catenae::stage<saw_t>(bare)), const emit_t&>::value);
    static_assert(std::is_same<decltype(bare.stage<saw_t>().generator()), const saw_t&>::value);
    catenae::memory_of<decltype(bare)> memory{};
    static_assert(std::is_same<decltype(bare.stage_state<saw_t>(memory.state)), saw_t::state&>::value);
    expect(&bare.stage<saw_t>() == &bare.stage<emit_t>() && &bare.stage<saw_t>() == &bare.stage<0>(),
           "stage<generator>() is stage<emit<Ch, generator>>() and stage<0>()");

    // 3. The published entry keeps the emit's type: no type of any chain moves.
    static_assert(
        std::is_same<catenae::stage_traits<decltype(bare)>::controls,
                     catenae::control_list<catenae::control_at<emit_t, catenae::control_port<float, catenae::unit::frequency>>>>::value);

    // 4. An overlay, behind a delay, inside a chain of its own chunk: found the same way.
    const auto under = catenae::delay<float, 2, 7>{} | catenae::with_chunk<64>(catenae::chain(catenae::overlay{k_saw}));
    const auto d     = render(under, frames, catenae::control<saw_t, catenae::unit::frequency>(pitch));
    expect(same(a, d), "an overlay over silence, in a chain of its own chunk behind a delay, is the emit's sound");
    expect(under.latency_before<saw_t>().nominal == 7.0, "latency_before<generator>() is the delay's 7 frames");

    // 5. With no control: two holders of one generator type are each still found by their own.
    const auto two = catenae::emit{tone_t{440.0 / 48000.0, 0.1f}} | catenae::overlay{tone_t{660.0 / 48000.0, 0.1f}};
    expect(two.stage<catenae::emit<2, tone_t>>().generator().design().frequency
               != two.stage<catenae::overlay<2, tone_t>>().generator().design().frequency,
           "an emit and an overlay of one generator type are each found by their own type");

    std::printf("%d failed\n", failures);
    return failures == 0 ? 0 : 1;
}
