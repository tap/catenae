// Throwaway (docs/sketches/key): the prototype of the key's port (key.patch) through the
// library's chain, on the host. A keyed stage given its own input as its key is the unkeyed
// stage bit for bit (host_check), so a chain that hands it its input as the key must give the
// unkeyed chain's bits: any slip in how a key is sliced, a block at a time, shows.
//
//   build-key/chain_check
//
// Copyright 2026 Timothy Place

#include <cstdio>
#include <cstring>
#include <random>
#include <vector>

#include "catenae/delay.h"
#include "catenae/gain.h"
#include "catenae/named.h"
#include "catenae/steady.h"
#include "catenae_fixtures/stages.h"
#include "key_sketch.h"

using namespace catenae;

namespace {

int failures = 0;

void report(const char* what, bool ok) {
    std::printf("  %-78s %s\n", what, ok ? "holds" : "FAILS");
    failures += ok ? 0 : 1;
}

std::vector<float> noise_bursts(std::size_t frames, std::size_t ch, unsigned seed) {
    std::mt19937                          gen(seed);
    std::uniform_real_distribution<float> u(-1.0f, 1.0f);
    std::vector<float>                    x(frames * ch);
    float                                 level = 0.1f;
    for (std::size_t f = 0; f < frames; ++f) {
        if (f % 1000 == 0) {
            level = std::pow(10.0f, -2.5f * (u(gen) + 1.0f));
        }
        for (std::size_t c = 0; c < ch; ++c) {
            x[f * ch + c] = level * u(gen);
        }
    }
    return x;
}

/// The call lengths: irregular, some longer than a block, one of a frame.
const std::size_t k_calls[] = {37, 100, 1, 513, 64, 65, 200, 7};

/// Runs a chain over x in the calls above, with `key_of` making each call's extra arguments.
template <typename Chain, typename Extra>
std::vector<float> through(const Chain& c, const std::vector<float>& x, std::size_t ch, Extra extra) {
    memory_of<Chain> m{};
    c.reset(m.state);
    std::vector<float> y(x.size());
    std::size_t        f = 0;
    std::size_t        k = 0;
    while (f < x.size() / ch) {
        const std::size_t n = std::min(k_calls[k++ % 8], x.size() / ch - f);
        const auto        w = extra(m, span<const float>(x.data() + f * ch, n * ch), span<float>(y.data() + f * ch, n * ch), f, n);
        static_cast<void>(w);
        f += n;
    }
    return y;
}

bool same(const std::vector<float>& a, const std::vector<float>& b) {
    return a.size() == b.size() && std::memcmp(a.data(), b.data(), a.size() * sizeof(float)) == 0;
}

struct duck;

/// A stage with a key and a control: each sample times the control, plus the key's frame value.
/// Its run takes the key after out and the control after the key.
template <std::size_t Ch>
struct keyed_and_controlled : one_to_one_immediate {
    using input_port                    = port<float, Ch>;
    using output_port                   = port<float, Ch>;
    using controls                      = control_list<key_port<float, 1>, control_port<float, unit::level>>;
    static constexpr bool is_in_place   = true;
    static constexpr bool rests_at_zero = true;
    struct state {
        float level;
    };
    using workspace = no_workspace;
    std::size_t run(state& st, workspace&, span<const float> in, span<float> out, span<const float> k,
                    span<const float> level) const noexcept {
        for (std::size_t f = 0; f < in.size() / Ch; ++f) {
            for (std::size_t c = 0; c < Ch; ++c) {
                out[f * Ch + c] = in[f * Ch + c] * level[f] + k[f];
            }
            st.level = level[f];
        }
        return in.size() / Ch;
    }
    std::size_t run_held(state& st, workspace&, span<const float> in, span<float> out) const noexcept {
        for (std::size_t i = 0; i < in.size(); ++i) {
            out[i] = in[i] * st.level;
        }
        return in.size() / Ch;
    }
};

} // namespace

namespace catenae {
template <std::size_t Ch>
struct is_stage<keyed_and_controlled<Ch>> : std::true_type {};
} // namespace catenae

int main() {
    constexpr std::size_t Ch = 2;
    const auto            x  = noise_bursts(20000, Ch, 3);
    const auto cd = compressor_design<float>::make(compressor_spec{-30.0, 4.0, 6.0, 48.0, 4800.0, 3.0}).value();
    const auto ed = expander_design<float>::make(expander_spec{-40.0, 3.0, 4.0, 40.0, 24.0, 480u, 2400.0}).value();

    std::printf("chain: the prototype's key through the library's chain, 20,000 stereo frames in uneven calls\n");

    // 1. Behind a gain, keyed by the gain's own input times the gain: the unkeyed chain's bits.
    {
        const auto plain = chain(gain<float, Ch>(0.5f, 0u)) | sketch::compressor<float, Ch>(cd);
        const auto keyed = chain(gain<float, Ch>(0.5f, 0u)) | sketch::compressor<float, Ch, sketch::detect::key<2>>(cd);
        std::vector<float> halved(x.size());
        for (std::size_t i = 0; i < x.size(); ++i) {
            halved[i] = x[i] * 0.5f;
        }
        const auto a = through(plain, x, Ch, [&](auto& m, auto in, auto out, std::size_t, std::size_t) {
            return plain.process(m, in, out);
        });
        const auto b = through(keyed, x, Ch, [&](auto& m, auto in, auto out, std::size_t f, std::size_t n) {
            using K = sketch::compressor<float, Ch, sketch::detect::key<2>>;
            return keyed.process(m, in, out, key<K>(span<const float>(halved.data() + f * Ch, n * Ch)));
        });
        report("a key of two channels behind a gain, by the stage's type", same(a, b));
    }
    // 2. A mono key of each frame's larger magnitude, by a name, with a block of 16 inside.
    {
        std::vector<float> mono(x.size() / Ch);
        for (std::size_t f = 0; f < mono.size(); ++f) {
            mono[f] = std::max(std::fabs(x[2 * f]), std::fabs(x[2 * f + 1]));
        }
        const auto plain = chain(with_block<16>(sketch::expander<float, Ch>(ed)));
        const auto keyed = chain(with_block<16>(name<duck>(sketch::expander<float, Ch, sketch::detect::key<1>>(ed))));
        const auto a     = through(plain, x, Ch, [&](auto& m, auto in, auto out, std::size_t, std::size_t) {
            return plain.process(m, in, out);
        });
        const auto b     = through(keyed, x, Ch, [&](auto& m, auto in, auto out, std::size_t f, std::size_t n) {
            return keyed.process(m, in, out, key<duck>(span<const float>(mono.data() + f, n)));
        });
        report("a mono key, by a name, in a chain of its own block of 16", same(a, b));
    }
    // 3. Inside steady, ahead of a block stage of 32 frames.
    {
        using blk        = catenae_fixtures::block_stage<Ch, 32>;
        const auto plain = chain(steady{chain(sketch::compressor<float, Ch>(cd)) | blk{}});
        const auto keyed = chain(steady{chain(sketch::compressor<float, Ch, sketch::detect::key<2>>(cd)) | blk{}});
        const auto a     = through(plain, x, Ch, [&](auto& m, auto in, auto out, std::size_t, std::size_t) {
            return plain.process(m, in, out);
        });
        const auto b     = through(keyed, x, Ch, [&](auto& m, auto in, auto out, std::size_t f, std::size_t n) {
            using K = sketch::compressor<float, Ch, sketch::detect::key<2>>;
            return keyed.process(m, in, out, key<K>(span<const float>(x.data() + f * Ch, n * Ch)));
        });
        report("a key carried by steady to a stage ahead of its block stage", same(a, b));
    }
    // 4. A flush: behind a delay of 300 frames, the key is silence for the tail.
    {
        using K          = sketch::compressor<float, Ch, sketch::detect::key<2>>;
        const auto keyed = chain(delay<float, Ch, 300>{}) | K(cd);
        memory_of<decltype(keyed)> m{};
        keyed.reset(m.state);
        std::vector<float> y(x.size() + 300 * Ch);
        const std::size_t  w = keyed.process(m, span<const float>(x), span<float>(y.data(), x.size()),
                                             key<K>(span<const float>(x)));
        const std::size_t  t = keyed.flush(m, span<float>(y.data() + w * Ch, 300 * Ch), tail::exact);
        // The same by hand: the delay's output through the stage, the key x and then silence.
        std::vector<float> d(x.size() + 300 * Ch, 0.0f);
        std::copy(x.begin(), x.end(), d.begin() + 300 * Ch);
        const K            stage(cd);
        K::state           st{};
        K::workspace       ws{};
        stage_traits<K>::reset(stage, st);
        std::vector<float> z(d.size());
        stage.run(st, ws, span<const float>(d.data(), x.size()), span<float>(z.data(), x.size()), span<const float>(x));
        stage.run_held(st, ws, span<const float>(d.data() + x.size(), 300 * Ch), span<float>(z.data() + x.size(), 300 * Ch));
        char line[96];
        std::snprintf(line, sizeof line, "a flush runs the stage with a silent key (%zu + %zu frames)", w, t);
        report(line, same(y, z) && w + t == x.size() / Ch + 300);
    }
    // 5. A key and a control on one stage, given at the call in either order.
    {
        using S          = keyed_and_controlled<Ch>;
        const auto c     = chain(gain<float, Ch>(0.25f, 0u)) | S{};
        std::vector<float> k(x.size() / Ch);
        std::vector<float> level(x.size() / Ch);
        for (std::size_t f = 0; f < k.size(); ++f) {
            k[f]     = 0.001f * static_cast<float>(f % 97);
            level[f] = 1.0f + 0.01f * static_cast<float>(f % 13);
        }
        const auto a = through(c, x, Ch, [&](auto& m, auto in, auto out, std::size_t f, std::size_t n) {
            return c.process(m, in, out, control<S, unit::level>(span<const float>(level.data() + f, n)),
                             key<S>(span<const float>(k.data() + f, n)));
        });
        bool ok = true;
        for (std::size_t f = 0; f < k.size(); ++f) {
            for (std::size_t ch = 0; ch < Ch; ++ch) {
                ok = ok && a[f * Ch + ch] == (x[f * Ch + ch] * 0.25f) * level[f] + k[f];
            }
        }
        report("a key and a control on one stage, the control given first at the call", ok);
        const auto b = through(c, x, Ch, [&](auto& m, auto in, auto out, std::size_t f, std::size_t n) {
            return c.process(m, in, out, key<S>(span<const float>(k.data() + f, n)),
                             control<S, unit::level>(span<const float>(level.data() + f, n)));
        });
        report("the same, the key given first", same(a, b));
    }
    std::printf("%s\n", failures == 0 ? "every case holds" : "a case fails");
    return failures == 0 ? 0 : 1;
}
