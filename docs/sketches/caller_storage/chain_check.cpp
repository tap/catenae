// Throwaway (docs/sketches/caller_storage): the contract's patch (backing.patch) through the
// library's chain. Each case runs the delay inside a holder and compares its output, bit for
// bit, with the sketch's stage called directly over its own backing:
//
//   chain     gain | delay, the backing named by the stage's type
//   named     a delay found by a name, in a chain of its own chunk
//   two       two delays by name in one chain, their backings given in either order
//   longer    a backing longer than backing_size(): its first values used, the rest untouched
//   steady    the delay inside steady<>
//   parallel  a delay on one arm of parallel<..., align::by_caller>, a gain on the other
//   nested    a chain holding a named chain that holds the delay
//   flush     a flush after the input: the tail the chain reports, through the delay
//   sizes     each backing sized from the chain's backing_sizes(), through a name and steady<>
//
// Copyright 2026 Timothy Place

#include <array>
#include <cstdio>
#include <cstring>
#include <vector>

#include "catenae/gain.h"
#include "catenae/named.h"
#include "catenae/parallel.h"
#include "catenae/steady.h"
#include "delay_line_sketch.h"

using namespace catenae;
using sketch::delay_line;
using sketch::delay_line_design;
using sketch::delay_line_spec;
using sketch::delay_read;

namespace {

int g_failures = 0;

void expect(bool ok, const char* what) {
    std::printf("%-58s %s\n", what, ok ? "ok" : "FAILED");
    g_failures += ok ? 0 : 1;
}

/// A signal of `frames` frames on `ch` channels, a different value on each.
std::vector<float> signal(std::size_t frames, std::size_t ch) {
    std::vector<float> x(frames * ch);
    std::uint32_t      seed = 12345u;
    for (float& v : x) {
        seed = seed * 1664525u + 1013904223u;
        v    = static_cast<float>(static_cast<std::int32_t>(seed)) * (1.0f / 2147483648.0f);
    }
    return x;
}

template <typename S, std::size_t Ch, delay_read Read>
using design_of = delay_line_design<S, Read>;

/// The sketch's stage called directly, a call of `chunk` frames at a time, its design changed to
/// `later` at frame `change` (no change where `change` is past the end).
template <std::size_t Ch, delay_read Read>
std::vector<float> direct(const design_of<float, Ch, Read>& first, const design_of<float, Ch, Read>& later,
                          std::size_t change, const std::vector<float>& in, std::size_t chunk, float pre_gain) {
    delay_line<float, Ch, Read>                   d(first);
    typename delay_line<float, Ch, Read>::state   st{};
    no_workspace                                   ws{};
    std::vector<float>                             line(d.backing_size());
    d.reset(st, span<float>(line));
    std::vector<float> x(in);
    for (float& v : x) {
        v *= pre_gain;
    }
    std::vector<float> out(in.size());
    const std::size_t  frames = in.size() / Ch;
    for (std::size_t done = 0; done < frames; done += chunk) {
        if (done == change) {
            d.set_design(later);
        }
        const std::size_t n = std::min(chunk, frames - done);
        d.run(st, ws, span<const float>(x.data() + done * Ch, n * Ch), span<float>(out.data() + done * Ch, n * Ch));
    }
    return out;
}

/// The same signal through a chain, a call of `chunk` frames at a time, the design changed by
/// `retune` at frame `change`.
template <typename Chain, typename Retune, typename... Bs>
std::vector<float> through(const Chain& c0, Retune retune, std::size_t change, const std::vector<float>& in,
                           std::size_t ch, std::size_t chunk, const Bs&... bs) {
    auto              c = c0;
    memory_of<Chain>  m{};
    c.reset(m.state, bs...);
    std::vector<float> out(in.size());
    const std::size_t  frames = in.size() / ch;
    for (std::size_t done = 0; done < frames; done += chunk) {
        if (done == change) {
            retune(c);
        }
        const std::size_t n = std::min(chunk, frames - done);
        static_cast<void>(c.process(m, span<const float>(in.data() + done * ch, n * ch),
                                    span<float>(out.data() + done * ch, n * ch)));
    }
    return out;
}

bool same_bits(const std::vector<float>& a, const std::vector<float>& b) {
    return a.size() == b.size() && std::memcmp(a.data(), b.data(), a.size() * sizeof(float)) == 0;
}

struct slap {};
struct echo {};
struct group {};

} // namespace

int main() {
    constexpr std::size_t frames = 4096;
    using H2                     = delay_line<float, 2, delay_read::hermite>;
    using H1                     = delay_line<float, 1, delay_read::hermite>;
    const auto a = delay_line_design<float, delay_read::hermite>::from_spec({480, 0.37f, 1000, 64}).value();
    const auto b = delay_line_design<float, delay_read::hermite>::from_spec({731, 0.5f, 1000, 64}).value();
    const auto x2 = signal(frames, 2);
    const auto x1 = signal(frames, 1);
    const auto x3 = signal(frames, 3);

    {
        const auto want = direct<2, delay_read::hermite>(a, b, 1000, x2, 100, 0.5f);
        const auto c    = gain<float, 2>(0.5f, 0) | H2(a);
        std::vector<float> line(H2(a).backing_size());
        const auto got = through(c, [&](auto& k) { k.template stage<H2>().set_design(b); }, 1000, x2, 2, 100,
                                 backing<H2>(line));
        expect(same_bits(want, got), "chain: gain | delay, backing<H2>, a fade at 1000");
    }
    {
        const auto want = direct<2, delay_read::hermite>(a, b, 1000, x2, 37, 1.0f);
        const auto c    = with_chunk<16>(name<slap>(H2(a)));
        std::vector<float> line(H2(a).backing_size());
        const auto got =
            through(c, [&](auto& k) { k.template stage<slap>().set_design(b); }, 1000, x2, 2, 37, backing<slap>(line));
        expect(same_bits(want, got), "named: backing<slap>, a chain of chunk 16, calls of 37");
    }
    {
        const auto want = direct<2, delay_read::hermite>(b, b, frames, direct<2, delay_read::hermite>(a, a, frames, x2,
                                                                                                    64, 1.0f),
                                                         64, 1.0f);
        const auto         c = name<slap>(H2(a)) | name<echo>(H2(b));
        std::vector<float> l1(H2(a).backing_size());
        std::vector<float> l2(H2(b).backing_size());
        const auto got1 = through(c, [](auto&) {}, frames, x2, 2, 64, backing<slap>(l1), backing<echo>(l2));
        const auto got2 = through(c, [](auto&) {}, frames, x2, 2, 64, backing<echo>(l2), backing<slap>(l1));
        expect(same_bits(want, got1) && same_bits(want, got2), "two: two delays by name, either order");
    }
    {
        const auto         want = direct<2, delay_read::hermite>(a, b, 1000, x2, 64, 1.0f);
        const auto         c    = chain(H2(a));
        const std::size_t  size = H2(a).backing_size();
        std::vector<float> line(size + 10, 7.0f);
        const auto got = through(c, [&](auto& k) { k.template stage<H2>().set_design(b); }, 1000, x2, 2, 64,
                                 backing<H2>(line));
        bool untouched = true;
        for (std::size_t i = size; i < line.size(); ++i) {
            untouched = untouched && line[i] == 7.0f;
        }
        expect(same_bits(want, got) && untouched, "longer: its first backing_size() values, the rest untouched");
    }
    {
        const auto         want = direct<2, delay_read::hermite>(a, b, 1000, x2, 50, 1.0f);
        const auto         c    = chain(steady<H2>(H2(a)));
        std::vector<float> line(H2(a).backing_size());
        const auto got = through(c, [&](auto& k) { k.template stage<0>().inner().set_design(b); }, 1000, x2, 2, 50,
                                 backing<H2>(line));
        expect(same_bits(want, got), "steady: the delay inside steady<>");
    }
    {
        const auto         want_a = direct<1, delay_read::hermite>(a, a, frames, x1, 64, 1.0f);
        const auto         p      = parallel<H1, gain<float, 2>, align::by_caller>(H1(a), gain<float, 2>(0.25f, 0));
        const auto         c      = chain(p);
        std::vector<float> line(H1(a).backing_size());
        std::vector<float> in3(x3);
        for (std::size_t f = 0; f < frames; ++f) {
            in3[f * 3] = x1[f];
        }
        const auto got = through(c, [](auto&) {}, frames, in3, 3, 64, backing<H1>(line));
        bool       ok  = true;
        for (std::size_t f = 0; f < frames; ++f) {
            ok = ok && std::memcmp(&got[f * 3], &want_a[f], sizeof(float)) == 0 && got[f * 3 + 1] == 0.25f * in3[f * 3 + 1]
                 && got[f * 3 + 2] == 0.25f * in3[f * 3 + 2];
        }
        expect(ok, "parallel: a delay on arm a, a gain on arm b, by_caller");
    }
    {
        const auto         want  = direct<2, delay_read::hermite>(a, a, frames, x2, 64, 0.5f);
        const auto         inner = gain<float, 2>(0.5f, 0) | name<slap>(H2(a));
        const auto         c     = name<group>(inner) | gain<float, 2>(1.0f, 0); // chain(inner) would flatten
        static_assert(is_chain<std::remove_const_t<std::remove_reference_t<decltype(c.stage<0>())>>>::value,
                      "the inner chain is the outer chain's first stage");
        std::vector<float> line(H2(a).backing_size());
        const auto         got = through(c, [](auto&) {}, frames, x2, 2, 64, backing<slap>(line));
        expect(same_bits(want, got), "nested: a chain holding a named chain that holds the delay");
    }
    {
        const auto         c = chain(H2(a));
        memory_of<decltype(c)> m{};
        std::vector<float> line(H2(a).backing_size());
        c.reset(m.state, backing<H2>(line));
        std::vector<float> one(2, 1.0f);
        std::vector<float> out(2);
        static_cast<void>(c.process(m, span<const float>(one), span<float>(out)));
        const std::size_t  tail = c.tail_frames();
        std::vector<float> rest(2 * (tail + 8));
        const std::size_t  written = c.flush(m, span<float>(rest));
        // The impulse comes out where the read reaches it: Hermite's weights at 480.37 over four frames.
        std::size_t loud = 0;
        for (std::size_t f = 0; f < written; ++f) {
            loud += rest[f * 2] != 0.0f ? 1u : 0u;
        }
        std::printf("    flush: tail_frames %zu, written %zu, frames not zero %zu\n", tail, written, loud);
        expect(tail == 1003 && loud == 4, "flush: tail 1000 + 3, the impulse's four weighted frames");
    }
    {
        // The audit's finding 13 (M22): the caller sizes each backing from the chain alone.
        const auto d2 = design_of<float, 2, delay_read::hermite>::from_spec({100, 0.5f, 333, 16}).value();
        const auto c  = gain<float, 2>(0.5f, 0) | name<slap>(H2(a)) | steady<named<echo, H2>>(name<echo>(H2(d2)));
        const auto sizes = c.backing_sizes();
        std::vector<float> s0(sizes[0]);
        std::vector<float> s1(sizes[1]);
        memory_of<decltype(c)> m{};
        c.reset(m.state, backing<echo>(s1), backing<slap>(s0));
        std::vector<float> in(x2.begin(), x2.begin() + 128);
        std::vector<float> out(in.size());
        static_cast<void>(c.process(m, span<const float>(in), span<float>(out)));
        std::printf("    sizes: %zu and %zu values\n", sizes[0], sizes[1]);
        expect(sizes.size() == 2 && sizes[0] == H2(a).backing_size() && sizes[1] == H2(d2).backing_size(),
               "sizes: backing_sizes() in the list's order, through a name and steady<>");
    }
    std::printf("CHAIN_CHECK %s\n", g_failures == 0 ? "ok" : "FAILED");
    return g_failures == 0 ? 0 : 1;
}
