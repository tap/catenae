// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir/structures): what the structures do, on a host, each
// beside the draft's (P0). `structures_check N` runs section N, and no argument all; each prints a
// table and a PASS or FAIL line.
//
//   1  the arithmetic against the convolution summed directly, and calls of many lengths
//   2  a design set between calls: a step
//   3  the same: a fade
//   4  what an exchange does to the output's movement and level, P0 and products_kept
//   5  silence, a value that is not finite, a reset
//   6  rounding in float
//   7  the bytes each takes
//   8  the generic harness (tests/support/catenae_test/harness.h)

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <memory>
#include <type_traits>
#include <utility>
#include <vector>

#include "catenae/chain.h"
#include "catenae/gain.h"
#include "catenae/steady.h"
#include "catenae_test/harness.h"
#include "structures.h"

namespace {

    using structures::change;
    using structures::tail_as;

    template <typename S, std::size_t In, std::size_t Out, std::size_t Hop, change C = change::step>
    using p0 = sketch3::partitioned_fir<S, In, Out, Hop, 0, C>;
    template <typename S, std::size_t In, std::size_t Out, std::size_t Hop, change C = change::step>
    using kept = structures::stage<structures::products_kept<S, In, Out, Hop, C>>;
    template <typename S, std::size_t In, std::size_t Out, std::size_t Hop, change C = change::step>
    using padded = structures::stage<structures::padded<S, In, Out, Hop, C>>;
    template <typename S, std::size_t In, std::size_t Out, std::size_t Hop, change C = change::step>
    using joined = structures::stage<structures::padded<S, In, Out, Hop, C, tail_as::bins>>;
    template <typename S, std::size_t In, std::size_t Out, std::size_t Hop, std::size_t M,
              change C = change::step>
    using strided = structures::stage<structures::strided<S, In, Out, Hop, M, C>>;
    template <typename S, std::size_t In, std::size_t Out, std::size_t Hop, std::size_t M,
              change C = change::step>
    using along = structures::stage<structures::along<S, In, Out, Hop, M, C>>;

    /// Calls f.template operator()<Stage>(name) for P0 and each structure.
    template <typename Stage>
    struct tag {
        using type = Stage;
    };

    template <typename S, std::size_t In, std::size_t Out, std::size_t Hop, change C, typename F>
    void each(F f) {
        f(tag<p0<S, In, Out, Hop, C>>{}, "P0");
        f(tag<kept<S, In, Out, Hop, C>>{}, "A products kept");
        f(tag<padded<S, In, Out, Hop, C>>{}, "B padded, tail samples");
        f(tag<joined<S, In, Out, Hop, C>>{}, "B padded, tail bins");
        f(tag<strided<S, In, Out, Hop, 1, C>>{}, "C strided, M 1");
        f(tag<strided<S, In, Out, Hop, 2, C>>{}, "C strided, M 2");
        f(tag<strided<S, In, Out, Hop, 3, C>>{}, "C strided, M 3");
        f(tag<strided<S, In, Out, Hop, 7, C>>{}, "C strided, M 7");
        f(tag<along<S, In, Out, Hop, 4, C>>{}, "S1 along, M 4");
        f(tag<along<S, In, Out, Hop, 8, C>>{}, "S1 along, M 8");
        f(tag<along<S, In, Out, Hop, 16, C>>{}, "S1 along, M 16");
    }

    /// Whether a structure's output is the new design's own from the hop that takes it up.
    template <typename Stage>
    struct exact_exchange : std::true_type {};
    template <typename S, std::size_t In, std::size_t Out, std::size_t Hop, change C>
    struct exact_exchange<kept<S, In, Out, Hop, C>> : std::false_type {};

    bool g_ok = true;

    void verdict(bool ok, const char* what) {
        std::printf("%s: %s\n\n", ok ? "PASS" : "FAIL", what);
        g_ok = g_ok && ok;
    }

    double db(double ratio) {
        return ratio > 0.0 ? 20.0 * std::log10(ratio) : -999.0;
    }

    struct noise {
        std::uint64_t s;

        explicit noise(std::uint64_t seed)
        : s(seed * 0x9E3779B97F4A7C15ull + 0x632BE59BD9B4E019ull) {}

        std::uint32_t bits() {
            s ^= s << 13u;
            s ^= s >> 7u;
            s ^= s << 17u;
            return static_cast<std::uint32_t>(s >> 32u);
        }

        double next() { // [-1, 1), 24 bits: exact in float
            return static_cast<double>(bits() >> 8u) / 8388608.0 - 1.0;
        }
    };

    /// A response of n taps of noise falling 60 dB over them, in float's own values.
    std::vector<double> decaying(std::size_t n, std::uint64_t seed, double level = 0.25) {
        noise               r(seed);
        std::vector<double> h(n);
        for (std::size_t k = 0; k < n; ++k) {
            h[k] = static_cast<double>(static_cast<float>(
                r.next() * level
                * std::exp(-6.9078 * static_cast<double>(k) / static_cast<double>(n))));
        }
        return h;
    }

    using paths_t = std::vector<std::vector<double>>;

    template <typename T>
    std::vector<T> typed(const std::vector<double>& v) {
        std::vector<T> t(v.size());
        for (std::size_t k = 0; k < v.size(); ++k) {
            t[k] = static_cast<T>(v[k]);
        }
        return t;
    }

    std::vector<double> noise_input(std::size_t frames, std::size_t channels, std::uint64_t seed) {
        noise               r(seed);
        std::vector<double> x(frames * channels);
        for (double& v : x) {
            v = r.next() * 0.5;
        }
        return x;
    }

    /// A design and the table it views. `most_taps`: the longest response a state is to be bound
    /// for.
    template <typename Stage>
    struct held_design {
        using design_type = typename Stage::design_type;
        using bin_type    = typename Stage::bin_type;
        std::vector<bin_type>        table;
        std::unique_ptr<design_type> design;

        held_design(const paths_t& paths, std::size_t most_taps) {
            using T = typename Stage::value_type;
            std::vector<std::vector<T>>                 taps;
            typename design_type::spec_type             spec{};
            std::array<std::size_t, design_type::paths> lengths{};
            for (const auto& p : paths) {
                taps.push_back(typed<T>(p));
            }
            for (std::size_t k = 0; k < paths.size(); ++k) {
                spec.responses[k] = catenae::span<const T>(taps[k]);
                lengths[k]        = taps[k].size();
            }
            spec.most_partitions =
                static_cast<std::uint32_t>(design_type::partitions_for(most_taps));
            table.resize(design_type::table_size_for(lengths)
                         + 1); // one more, so a table is never empty
            std::vector<bin_type> frame(design_type::scratch_size + 1);
            const auto            made = make(spec, frame.data());
            if (!made.has_value()) {
                std::printf("a design was refused\n");
                std::exit(2);
            }
            design = std::make_unique<design_type>(made.value());
        }

      private:
        catenae::expected<design_type, catenae::status>
        make(const typename design_type::spec_type& spec, bin_type* frame) {
            const catenae::span<bin_type> whole(table);
            if constexpr (design_type::scratch_size == 0 && !std::is_same<Stage, void>::value) {
                static_cast<void>(frame);
                return design_type::from_spec(spec, whole, {});
            }
            else {
                return design_type::from_spec(spec, whole,
                                              catenae::span<bin_type, design_type::scratch_size>(
                                                  frame, design_type::scratch_size));
            }
        }
    };

    template <typename Stage>
    struct runner {
        using T = typename Stage::value_type;
        Stage                                  stage;
        std::unique_ptr<typename Stage::state> state = std::make_unique<typename Stage::state>();
        std::unique_ptr<typename Stage::workspace> ws =
            std::make_unique<typename Stage::workspace>();
        std::vector<typename Stage::backing_value> ring;

        explicit runner(const typename Stage::design_type& d)
        : stage(d)
        , ring(stage.backing_size()) {
            std::memset(static_cast<void*>(state.get()), 0x5A, sizeof(typename Stage::state));
            std::memset(static_cast<void*>(ws.get()), 0xFF, sizeof(typename Stage::workspace));
            std::memset(static_cast<void*>(ring.data()), 0xFF,
                        ring.size() * sizeof ring[0]); // every part a NaN
            reset();
        }

        void reset() {
            stage.reset(*state, catenae::span<typename Stage::backing_value>(ring));
        }

        void run(const T* in, std::size_t frames, std::vector<T>& out) {
            const std::size_t made = Stage::outputs_for(*state, frames) * Stage::outputs;
            const std::size_t at   = out.size();
            out.resize(at + made);
            const std::size_t written =
                stage.run(*state, *ws, catenae::span<const T>(in, frames * Stage::inputs),
                          catenae::span<T>(out.data() + at, made));
            if (written * Stage::outputs != made) {
                std::printf("a call wrote another count than outputs_for()\n");
                std::exit(2);
            }
        }
    };

    template <typename Stage>
    std::vector<typename Stage::value_type>
    through(const typename Stage::design_type&             d,
            const std::vector<typename Stage::value_type>& in) {
        runner<Stage>                           r(d);
        std::vector<typename Stage::value_type> out;
        r.run(in.data(), in.size() / Stage::inputs, out);
        return out;
    }

    /// The convolution summed directly in long double, `frames` frames of `out` channels, added to
    /// y; x's frame n of channel i times gate[n].
    void direct(const paths_t& paths, std::size_t in, std::size_t out, const std::vector<double>& x,
                const std::vector<double>& gate, std::vector<long double>& y) {
        const std::size_t frames = x.size() / in;
        for (std::size_t i = 0; i < in; ++i) {
            for (std::size_t o = 0; o < out; ++o) {
                const std::vector<double>& h = paths[i * out + o];
                for (std::size_t n = 0; n < frames; ++n) {
                    const long double v =
                        static_cast<long double>(x[n * in + i]) * static_cast<long double>(gate[n]);
                    if (std::fabs(v) > 0.0L) {
                        const std::size_t reach = std::min(h.size(), frames - n);
                        for (std::size_t k = 0; k < reach; ++k) {
                            y[(n + k) * out + o] += v * static_cast<long double>(h[k]);
                        }
                    }
                }
            }
        }
    }

    template <typename T>
    double worst_db(const std::vector<T>& y, const std::vector<long double>& ref) {
        long double e = 0.0L;
        long double p = 0.0L;
        for (std::size_t n = 0; n < y.size(); ++n) {
            e = std::max(e, std::fabs(static_cast<long double>(y[n]) - ref[n]));
            p = std::max(p, std::fabs(ref[n]));
            if (!sketch2::is_finite(y[n])) {
                return 999.0;
            }
        }
        return db(static_cast<double>(e / p));
    }

    template <typename T>
    std::size_t unlike(const T* a, const T* b, std::size_t n) {
        std::size_t c = 0;
        for (std::size_t k = 0; k < n; ++k) {
            c += std::memcmp(a + k, b + k, sizeof(T)) != 0 ? 1u : 0u;
        }
        return c;
    }


    // 1. The arithmetic.

    paths_t matrix_3x2(std::size_t hop) { // path (i, o) at 2 i + o
        return {decaying(40 * hop + 17, 1), {},
                decaying(hop / 2 - 3, 3),   decaying(2 * hop + hop / 3, 4),
                decaying(hop, 5),           decaying(5 * hop, 6)};
    }

    template <typename S, std::size_t Hop>
    bool arithmetic() {
        const paths_t             paths  = matrix_3x2(Hop);
        const std::size_t         frames = 60 * Hop;
        const std::vector<double> x      = noise_input(frames, 3, 7);
        const std::vector<double> gate(frames, 1.0);
        std::vector<long double>  ref(frames * 2, 0.0L);
        direct(paths, 3, 2, x, gate, ref);
        const std::vector<S> in = typed<S>(x);
        bool                 ok = true;
        std::vector<S>       draft; // P0's output
        std::vector<S>       last;  // and the row before's
        each<S, 3, 2, Hop, change::step>([&](auto t, const char* name) {
            using Stage = typename decltype(t)::type;
            const held_design<Stage> d(paths, paths[0].size());
            const std::vector<S>     whole = through<Stage>(*d.design, in);
            const double             e     = worst_db(whole, ref);
            std::size_t              moved = 0;
            std::size_t              runs  = 0;
            for (const std::size_t call :
                 {std::size_t{1}, std::size_t{7}, std::size_t{64}, Hop, Hop + 1, 3 * Hop,
                  std::size_t{0}, std::size_t{0}, std::size_t{0}}) {
                runner<Stage>  r(*d.design);
                std::vector<S> out;
                noise          sizes(100 + runs++);
                for (std::size_t at = 0; at < frames;) {
                    const std::size_t n =
                        std::min(call != 0 ? call : sizes.bits() % (2 * Hop), frames - at);
                    r.run(in.data() + at * 3, n, out);
                    at += n;
                }
                moved += out.size() == whole.size() ? unlike(out.data(), whole.data(), out.size())
                                                    : out.size();
            }
            if (draft.empty()) {
                draft = whole;
                last  = whole;
            }
            const std::size_t of_draft = unlike(whole.data(), draft.data(), whole.size());
            const std::size_t of_last  = unlike(whole.data(), last.data(), whole.size());
            last                       = whole;
            const bool good = e < (std::is_same<S, float>::value ? -125.0 : -290.0) && moved == 0;
            std::printf(
                "  %-6s Hop %3zu  %-24s %8.1f dB   %zu moved by %zu splits   of %zu, unlike P0's "
                "%5zu, "
                "the row above's %5zu%s\n",
                std::is_same<S, float>::value ? "float" : "double", Hop, name, e, moved, runs,
                whole.size(), of_draft, of_last, good ? "" : "   <- FAIL");
            ok = ok && good;
        });
        return ok;
    }

    void section1() {
        std::printf(
            "1. 3 in, 2 out, paths of 40 Hop + 17 taps, none, Hop/2 - 3, 2 Hop + Hop/3, Hop and 5 "
            "Hop: the\n"
            "   largest error re the peak of the sum made directly in long double; and the same "
            "input in\n"
            "   calls of 1, 7, 64, Hop, Hop + 1 and 3 Hop frames and three random runs of "
            "lengths.\n"
            "   Then the values whose bits are not P0's, and not the row above's.\n\n");
        bool ok = arithmetic<float, 64>();
        ok      = arithmetic<float, 256>() && ok;
        ok      = arithmetic<double, 64>() && ok;
        ok      = arithmetic<double, 256>() && ok;
        verdict(ok,
                "1: each structure is the convolution, and its bits do not depend on the split");
    }


    // 2 and 3. A design set between calls.

    /// Four designs, 2 by 2: they grow, shrink, and one has no path at all.
    std::vector<paths_t> four_designs(std::size_t hop) {
        return {{decaying(8 * hop, 21), decaying(3 * hop, 22), {}, decaying(5 * hop + 9, 23)},
                {decaying(hop + 5, 24), {}, decaying(21 * hop + 3, 25), decaying(hop, 26)},
                {{}, {}, {}, {}},
                {decaying(2 * hop, 27), decaying(26 * hop, 28), decaying(4 * hop, 29), {}}};
    }

    /// When a design is set: `at` frames into the input, design `which`.
    struct set_at {
        std::size_t at;
        std::size_t which;
    };

    /// Exchanges at a hop's first frame and inside a hop, some in successive hops, two within one
    /// hop.
    std::vector<set_at> schedule(std::size_t hop) {
        return {{7 * hop, 1},  {8 * hop, 3},      {9 * hop + 11, 0},       {31 * hop + 1, 2},
                {40 * hop, 1}, {67 * hop - 1, 3}, {70 * hop + 3, 1},       {70 * hop + 9, 0},
                {71 * hop, 3}, {72 * hop, 2},     {73 * hop + hop / 2, 1}, {104 * hop, 0}};
    }

    template <typename Stage, std::size_t Hop>
    bool exchange_of(const char* name) {
        using T                                   = typename Stage::value_type;
        constexpr bool                  fades     = Stage::fades;
        const std::vector<paths_t>      responses = four_designs(Hop);
        const std::vector<set_at>       sets      = schedule(Hop);
        const std::size_t               hops      = 140;
        const std::size_t               frames    = hops * Hop;
        const std::vector<double>       x         = noise_input(frames, 2, 31);
        const std::vector<T>            in        = typed<T>(x);
        std::vector<held_design<Stage>> designs;
        designs.reserve(responses.size());
        for (const paths_t& p : responses) {
            designs.emplace_back(p, 26 * Hop);
        }
        const auto pristine = [&] {
            std::vector<std::vector<typename Stage::bin_type>> t;
            for (const auto& d : designs) {
                t.push_back(d.table);
            }
            return t;
        }();
        std::vector<std::vector<T>> alone;
        for (const auto& d : designs) {
            alone.push_back(through<Stage>(*d.design, in));
        }
        // The run. Where the state says it is settled, every table but the configuration's is
        // filled with NaN; a design set gets its table back first.
        runner<Stage>            r(*designs[0].design);
        std::vector<T>           out;
        std::vector<std::size_t> design_of_hop(hops + 1, 0);
        std::size_t              current = 0;
        std::size_t              next    = 0;
        std::size_t       waited = 0; // the most calls after a set before the state was settled
        std::size_t       since  = 0;
        const std::size_t call   = 1 + Hop / 13;
        std::size_t       begun  = 0; // hops begun
        for (std::size_t at = 0; at < frames;) {
            while (next < sets.size() && sets[next].at == at) {
                current = sets[next].which;
                std::copy(pristine[current].begin(), pristine[current].end(),
                          designs[current].table.begin());
                r.stage.set_design(*designs[current].design);
                ++next;
                since = 0;
            }
            if (r.stage.settled(*r.state)) {
                for (std::size_t d = 0; d < designs.size(); ++d) {
                    if (d != current) {
                        for (auto& v : designs[d].table) {
                            v.re = std::numeric_limits<T>::quiet_NaN();
                            v.im = v.re;
                        }
                    }
                }
            }
            else {
                ++since;
                waited = std::max(waited, since);
            }
            std::size_t n = std::min(call, frames - at);
            if (next < sets.size()) {
                n = std::min(n, sets[next].at - at);
            }
            for (; begun * Hop < at + n; ++begun) { // the hops whose first frame is in this call
                design_of_hop[begun] = current;
            }
            r.run(in.data() + at * 2, n, out);
            at += n;
        }
        bool ok = true;
        if (exact_exchange<Stage>::value) {
            std::vector<T> expect(out.size());
            for (std::size_t h = 0; h < hops; ++h) {
                const std::size_t now = design_of_hop[h];
                const std::size_t was = h == 0 ? now : design_of_hop[h - 1];
                for (std::size_t n = 0; n < Hop; ++n) {
                    const T w = static_cast<T>(n + 1) / static_cast<T>(Hop);
                    for (std::size_t o = 0; o < 2; ++o) {
                        const std::size_t k     = (h * Hop + n) * 2 + o;
                        const T           after = alone[now][k];
                        if (fades && now != was) {
                            const T before = alone[was][k];
                            const T d      = after - before;
                            const T m      = d * w;
                            expect[k]      = before + m;
                        }
                        else {
                            expect[k] = after;
                        }
                    }
                }
            }
            const std::size_t bad = unlike(out.data(), expect.data(), out.size());
            ok                    = bad == 0;
            std::printf("  %-6s %-24s %6zu of %zu values are not %s\n",
                        std::is_same<T, float>::value ? "float" : "double", name, bad, out.size(),
                        fades ? "the two designs' own stages', faded"
                              : "the new design's own stage's");
        }
        else { // each hop of input through the design that hop began with
            std::vector<long double> ref(frames * 2, 0.0L);
            for (std::size_t d = 0; d < responses.size(); ++d) {
                std::vector<double> gate(frames, 0.0);
                for (std::size_t h = 0; h < hops; ++h) {
                    const std::size_t now = design_of_hop[h];
                    const std::size_t was = h == 0 ? now : design_of_hop[h - 1];
                    for (std::size_t n = 0; n < Hop; ++n) {
                        const double w = fades && now != was
                                             ? static_cast<double>(n + 1) / static_cast<double>(Hop)
                                             : 1.0;
                        gate[h * Hop + n] =
                            (now == d ? w : 0.0) + (was == d && now != was ? 1.0 - w : 0.0);
                    }
                }
                direct(responses[d], 2, 2, x, gate, ref);
            }
            const double e = worst_db(out, ref);
            ok             = e < (std::is_same<T, float>::value ? -125.0 : -290.0);
            std::printf(
                "  %-6s %-24s %8.1f dB: each hop of input through the design that hop began "
                "with%s\n",
                std::is_same<T, float>::value ? "float" : "double", name, e,
                fades ? ", ramped" : "");
        }
        std::printf("         %-24s settled() false for at most %zu calls of %zu frames\n", "",
                    waited, call);
        return ok;
    }

    template <typename Stage, std::size_t Hop>
    void until_new(const char* name) {
        using T                          = typename Stage::value_type;
        const paths_t             first  = {decaying(8 * Hop, 41)};
        const paths_t             other  = {decaying(8 * Hop, 42)};
        const std::size_t         frames = 60 * Hop;
        const std::vector<double> x      = noise_input(frames, 1, 43);
        const std::vector<T>      in     = typed<T>(x);
        const held_design<Stage>  a(first, 8 * Hop);
        const held_design<Stage>  b(other, 8 * Hop);
        const std::vector<T>      own = through<Stage>(*b.design, in);
        std::vector<long double>  ref(frames, 0.0L);
        direct(other, 1, 1, x, std::vector<double>(frames, 1.0), ref);
        runner<Stage>     r(*a.design);
        std::vector<T>    out;
        const std::size_t at = 20 * Hop;
        r.run(in.data(), at, out);
        r.stage.set_design(*b.design);
        r.run(in.data() + at, frames - at, out);
        std::size_t bits  = at;
        std::size_t value = at;
        for (std::size_t n = at; n < frames; ++n) {
            bits  = std::memcmp(&out[n], &own[n], sizeof(T)) != 0 ? n + 1 : bits;
            value = std::fabs(static_cast<double>(static_cast<long double>(out[n]) - ref[n])) > 1e-5
                        ? n + 1
                        : value;
        }
        std::printf(
            "  %-24s %s  to 1e-5 from frame %4zu after the exchange's hop begins, in bits from "
            "hop %zu\n",
            name, Stage::fades ? "fade" : "step", value - at, (bits - at + Hop - 1) / Hop);
    }

    template <change C>
    void exchange_section() {
        bool ok = true;
        each<float, 2, 2, 64, C>([&](auto t, const char* name) {
            ok = exchange_of<typename decltype(t)::type, 64>(name) && ok;
        });
        each<double, 2, 2, 64, C>([&](auto t, const char* name) {
            ok = exchange_of<typename decltype(t)::type, 64>(name) && ok;
        });
        std::printf(
            "\n  One path, 512 taps to 512 others at Hop 64, float: when the output is the new "
            "design's own\n");
        until_new<p0<float, 1, 1, 64, C>, 64>("P0");
        until_new<kept<float, 1, 1, 64, C>, 64>("A products kept");
        until_new<padded<float, 1, 1, 64, C>, 64>("B padded, tail samples");
        until_new<joined<float, 1, 1, 64, C>, 64>("B padded, tail bins");
        until_new<strided<float, 1, 1, 64, 3, C>, 64>("C strided, M 3");
        until_new<along<float, 1, 1, 64, 4, C>, 64>("S1 along, M 4");
        verdict(
            ok,
            C == change::step
                ? "2: a step is the new design's own output, bit for bit, in every structure but "
                  "A, whose output "
                  "is its formula's; no other table is read once settled() is true"
                : "3: a fade is between the two designs' own outputs, bit for bit, in every "
                  "structure but A, "
                  "whose fade is its input's; no other table is read once settled() is true");
    }

    void section2() {
        std::printf(
            "2. A design set between calls, 2 by 2, Hop 64, responses of 0 to 26 hops, twelve "
            "sets at hops'\n"
            "   first frames and inside hops: a stage that steps.\n\n");
        exchange_section<change::step>();
    }

    void section3() {
        std::printf("3. The same: a stage that fades.\n\n");
        exchange_section<change::fade>();
    }


    // 4. What an exchange adds to the output, and the output's level through it.

    /// Pink noise near enough: white noise through Kellet's three poles, less what is under 20 Hz.
    std::vector<double> pink_input(std::size_t frames, std::uint64_t seed) {
        noise                 r(seed);
        std::vector<double>   x(frames);
        std::array<double, 3> b{};
        double                low = 0.0;
        for (double& v : x) {
            const double w = r.next();
            b[0]           = 0.99765 * b[0] + 0.0990460 * w;
            b[1]           = 0.96300 * b[1] + 0.2965164 * w;
            b[2]           = 0.57000 * b[2] + 1.0526913 * w;
            const double y = b[0] + b[1] + b[2] + 0.1848 * w;
            low += (y - low) * 0.0026;
            v = (y - low) * 0.1;
        }
        return x;
    }

    /// Sums over exchanges.
    struct added_by {
        double              power = 0.0; // the old output's mean square, summed
        double              first = 0.0; // the square of the change at the exchange's first frame
        std::vector<double> later;       // of the change's step at each later hop's first frame
        double mid   = 0.0; // the output's power in the middle half of the exchange's hop
        double whole = 0.0; // the two responses' own there, their mean
    };

    /// One exchange from a to b over x, added to s.
    template <typename Stage, std::size_t Hop>
    void change_of(const held_design<Stage>& a, const held_design<Stage>& b, const double* x,
                   std::size_t lead, added_by& s) {
        const std::size_t   frames = (2 * lead + 1) * Hop;
        const std::size_t   at     = lead * Hop;
        runner<Stage>       before(*a.design);
        runner<Stage>       after(*b.design);
        runner<Stage>       set(*a.design);
        std::vector<double> y;
        std::vector<double> own;
        std::vector<double> z;
        before.run(x, frames, y);
        after.run(x, at + Hop, own);
        set.run(x, at, z);
        set.stage.set_design(*b.design);
        set.run(x + at, frames - at, z);
        const auto d = [&](std::size_t n) { return z[at + n] - y[at + n]; };
        s.first += d(0) * d(0);
        s.later.resize(lead + 1, 0.0);
        for (std::size_t h = 1; h <= lead; ++h) {
            const double step = d(h * Hop) - d(h * Hop - 1);
            s.later[h] += step * step;
        }
        for (std::size_t n = at; n < frames; ++n) {
            s.power += y[n] * y[n] / static_cast<double>(frames - at);
        }
        for (std::size_t n = at + Hop / 4; n < at + 3 * Hop / 4; ++n) {
            s.mid += z[n] * z[n];
            s.whole += 0.5 * (y[n] * y[n] + own[n] * own[n]);
        }
    }

    template <typename Stage, std::size_t Hop>
    void heard(const char* name) {
        constexpr std::size_t taps  = 24000;
        constexpr std::size_t lead  = (taps + Hop - 1) / Hop;
        constexpr std::size_t draws = 10; // pairs of responses
        constexpr std::size_t each_ = 3;  // exchanges of each
        constexpr std::size_t apart = (2 * lead + 1) * Hop;
        std::printf("  Hop %zu %-16s %s", Hop, name, Stage::fades ? "fade" : "step");
        added_by white;
        for (const bool same_direct : {false, true}) {
            added_by of_tone;
            added_by of_pink;
            for (std::size_t draw = 0; draw < draws; ++draw) {
                paths_t a = {decaying(taps, 100 + 2 * draw)};
                paths_t b = {decaying(taps, 101 + 2 * draw)};
                if (same_direct) {
                    a[0][0] = 6.0;
                    b[0][0] = 6.0;
                }
                const held_design<Stage>  from(a, taps);
                const held_design<Stage>  to(b, taps);
                const std::vector<double> pink = pink_input(each_ * apart, 200 + draw);
                const std::vector<double> flat = noise_input(each_ * apart, 1, 300 + draw);
                std::vector<double>       tone(each_ * apart);
                for (std::size_t n = 0; n < tone.size(); ++n) {
                    const double hertz = 180.0 + 8.0 * static_cast<double>(draw);
                    tone[n]            = 0.5
                              * std::sin(2.0 * 3.14159265358979323846 * hertz / 48000.0
                                         * static_cast<double>(n));
                }
                for (std::size_t e = 0; e < each_; ++e) {
                    change_of<Stage, Hop>(from, to, tone.data() + e * apart, lead, of_tone);
                    change_of<Stage, Hop>(from, to, pink.data() + e * apart, lead, of_pink);
                    if (!same_direct) {
                        change_of<Stage, Hop>(from, to, flat.data() + e * apart, lead, white);
                    }
                }
            }
            const auto ratio = [](double p, double q) {
                return p < 1e-24 * q ? -999.0 : 10.0 * std::log10(p / q);
            };
            std::printf("  | %7.1f %7.1f %7.1f", ratio(of_tone.first, of_tone.power),
                        ratio(of_pink.first, of_pink.power),
                        ratio(*std::max_element(of_tone.later.begin(), of_tone.later.end()),
                              of_tone.power));
        }
        std::printf("  | %6.2f\n", 10.0 * std::log10(white.mid / white.whole));
    }

    template <std::size_t Hop>
    void heard_at() {
        heard<p0<double, 1, 1, Hop>, Hop>("P0");
        heard<kept<double, 1, 1, Hop>, Hop>("A products kept");
        heard<p0<double, 1, 1, Hop, change::fade>, Hop>("P0");
        heard<kept<double, 1, 1, Hop, change::fade>, Hop>("A products kept");
    }

    void section4() {
        std::printf(
            "4. Unlike responses of 24,000 taps, 10 pairs by 3 exchanges, in double: the output "
            "less what the\n"
            "   old response alone gives, RMS over the exchanges, dB re that output's: at the "
            "exchange's first\n"
            "   frame for a tone (180 to 252 Hz) and for pink noise, and, for the tone, its "
            "largest step from\n"
            "   one frame to the next at a later hop's first frame (-999: none); with no direct "
            "sound, and\n"
            "   with the same direct sound in both. Then the level of white noise in the middle "
            "half of the\n"
            "   exchange's hop, re the mean of the two responses' own. B, C and S1 give P0's "
            "output.\n\n"
            "                                 no direct sound          |  the same direct sound\n"
            "                               tone    pink   later       |    tone    pink   later  "
            " |  level\n");
        heard_at<128>();
        heard_at<512>();
        std::printf("\n");
    }


    // 5. Silence, a value that is not finite, a reset.

    template <typename Stage, std::size_t Hop>
    bool rest_of(const char* name) {
        using T                        = typename Stage::value_type;
        const paths_t            paths = {decaying(20 * Hop, 61)};
        const std::size_t        p     = 20;
        const held_design<Stage> d(paths, 40 * Hop);
        const std::size_t        fed = 60 * Hop;
        std::vector<T>           in  = typed<T>(noise_input(fed + 100 * Hop, 1, 62));
        std::fill(in.begin() + static_cast<std::ptrdiff_t>(fed), in.end(), T{});
        const std::vector<T> out  = through<Stage>(*d.design, in);
        std::size_t          last = 0;
        T                    peak = 0;
        T                    left = 0; // past P0's tail
        for (std::size_t n = 0; n < out.size(); ++n) {
            last = !sketch2::is_zero(out[n]) ? n : last;
            peak = std::max(peak, std::fabs(out[n]));
            left = n >= fed + (p + 1) * Hop ? std::max(left, std::fabs(out[n])) : left;
        }
        const std::size_t tail = last + 1 - fed;
        const Stage       stage(*d.design);
        // One NaN in hop 30; then, 12 hops after it, a response of 40 hops.
        std::vector<T> spoiled = typed<T>(noise_input(200 * Hop, 1, 63));
        spoiled[30 * Hop + 5]  = std::numeric_limits<T>::quiet_NaN();
        const auto hops_lost   = [&](std::size_t set_hop, const paths_t& other) {
            const held_design<Stage> to(other, 40 * Hop);
            runner<Stage>            r(*d.design);
            std::vector<T>           y;
            r.run(spoiled.data(), set_hop * Hop, y);
            r.stage.set_design(*to.design);
            r.run(spoiled.data() + set_hop * Hop, spoiled.size() - set_hop * Hop, y);
            std::array<std::size_t, 3> lost = {
                0, 0, 0}; // hops, the last of them after the NaN's, those before it
            for (std::size_t h = 0; h < 200; ++h) {
                bool finite = true;
                for (std::size_t n = 0; n < Hop; ++n) {
                    finite = finite && sketch2::is_finite(y[h * Hop + n]);
                }
                lost[0] += finite ? 0u : 1u;
                lost[1] = finite ? lost[1] : h - 30;
                lost[2] += !finite && h < 30 ? 1u : 0u;
            }
            return lost;
        };
        const auto plain   = hops_lost(150, paths);
        const auto longer  = hops_lost(70, {decaying(40 * Hop, 64)}); // set 40 hops after the NaN
        const auto wider   = hops_lost(52, {decaying(40 * Hop, 64)}); // set 22 hops after it
        const auto shorter = hops_lost(35, {decaying(2 * Hop, 65)});  // set 5 hops after it
        // A reset in the middle of a hop, over whatever the state and the ring hold, a NaN among
        // it.
        runner<Stage>  r(*d.design);
        std::vector<T> y;
        r.run(spoiled.data(), 33 * Hop + 7, y);
        r.reset();
        y.clear();
        r.run(in.data(), in.size(), y);
        const std::size_t moved = unlike(y.data(), out.data(), out.size());
        const bool        ok    = tail <= stage.tail_frames() && moved == 0 && plain[2] == 0;
        std::printf(
            "  %-24s tail %5zu, stated %5zu%s, past P0's %7.1f dB   lost %2zu; longer set 22 hops "
            "on %2zu, 40 on "
            "%2zu; shorter set 5 on %2zu   reset: %zu moved%s\n",
            name, tail, stage.tail_frames(), Stage::fades ? " (fades)" : "",
            db(static_cast<double>(left / peak)), plain[0], wider[0], longer[0], shorter[0], moved,
            ok ? "" : "   <- FAIL");
        return ok;
    }

    /// The tail after a design set where the input ends, from 20 hops to `to`.
    template <typename Stage, std::size_t Hop>
    bool tail_after_exchange(const char* name) {
        using T = typename Stage::value_type;
        std::printf("  %-24s %s  ", name, Stage::fades ? "fade" : "step");
        bool ok = true;
        for (const std::size_t to : {std::size_t{2}, std::size_t{0}}) {
            const held_design<Stage> from({decaying(20 * Hop, 61)}, 40 * Hop);
            const held_design<Stage> next({decaying(to * Hop, 66)}, 40 * Hop);
            const std::size_t        fed = 60 * Hop;
            std::vector<T>           in  = typed<T>(noise_input(fed + 60 * Hop, 1, 62));
            std::fill(in.begin() + static_cast<std::ptrdiff_t>(fed), in.end(), T{});
            runner<Stage>  r(*from.design);
            std::vector<T> y;
            r.run(in.data(), fed, y);
            r.stage.set_design(*next.design);
            r.run(in.data() + fed, in.size() - fed, y);
            std::size_t tail = 0;
            for (std::size_t n = fed; n < y.size(); ++n) {
                tail = !sketch2::is_zero(y[n]) ? n + 1 - fed : tail;
            }
            ok = ok && tail <= r.stage.tail_frames();
            std::printf("  to %zu hops: %5zu, stated %5zu", to, tail, r.stage.tail_frames());
        }
        std::printf("%s\n", ok ? "" : "   <- FAIL");
        return ok;
    }

    void section5() {
        std::printf(
            "5. One path of 20 hops, Hop 64, float, a state bound for 40 hops. The last frame of "
            "output that is\n"
            "   not zero after the input's last, the tail the stage states, and the largest "
            "output past\n"
            "   P0's tail (21 hops) re the peak; the whole hops one NaN spoils, and with another "
            "design set\n"
            "   after it; a reset inside a hop over a spoiled state, the values that then differ "
            "from a\n"
            "   fresh state's.\n\n");
        bool ok = true;
        each<float, 1, 1, 64, change::step>([&](auto t, const char* name) {
            ok = rest_of<typename decltype(t)::type, 64>(name) && ok;
        });
        std::printf("\n  The tail after a design set where the input ends, from 20 hops:\n");
        const auto tails = [&](auto t, const char* name) {
            ok = tail_after_exchange<typename decltype(t)::type, 64>(name) && ok;
        };
        each<float, 1, 1, 64, change::step>(tails);
        each<float, 1, 1, 64, change::fade>(tails);
        verdict(ok,
                "5: no output past the tail a stage states; a reset leaves nothing of what was");
    }


    // 6. Rounding.

    template <typename Stage, typename Golden, std::size_t Hop>
    double off(const paths_t& paths, const std::vector<double>& x, std::size_t from) {
        const held_design<Stage>  d(paths, paths[0].size());
        const held_design<Golden> g(paths, paths[0].size());
        const std::vector<float>  y   = through<Stage>(*d.design, typed<float>(x));
        const std::vector<double> ref = through<Golden>(*g.design, x);
        double                    e   = 0.0;
        double                    s   = 0.0;
        for (std::size_t n = from; n < y.size(); ++n) {
            const double diff = static_cast<double>(y[n]) - ref[n];
            e += diff * diff;
            s += ref[n] * ref[n];
        }
        return 10.0 * std::log10(e / s);
    }

    template <std::size_t Hop>
    void rounding_at() {
        const std::size_t         taps   = 24000;
        const std::size_t         frames = 3 * taps / Hop * Hop;
        const paths_t             room   = {decaying(taps, 71)};
        const std::vector<double> x      = noise_input(frames, 1, 72);
        std::vector<double>       fall   = x;
        for (std::size_t n = taps; n < frames; ++n) {
            fall[n] = static_cast<double>(static_cast<float>(fall[n] * 1e-4));
        }
        const std::vector<double> level(frames, 0.5);
        each<float, 1, 1, Hop, change::step>([&](auto t, const char* name) {
            using Stage  = typename decltype(t)::type;
            using Golden = p0<double, 1, 1, Hop>;
            std::vector<double> dc;
            for (std::uint64_t seed = 0; seed < 9; ++seed) {
                dc.push_back(
                    off<Stage, Golden, Hop>({decaying(taps, 80 + seed)}, level, taps + 2 * Hop));
            }
            std::sort(dc.begin(), dc.end());
            std::printf(
                "  Hop %3zu %-24s noise %7.1f   after a fall of 80 dB %7.1f, later %7.1f   a "
                "constant: median %7.1f, worst %7.1f\n",
                Hop, name, off<Stage, Golden, Hop>(room, x, 0),
                off<Stage, Golden, Hop>(room, fall, 2 * taps),
                off<Stage, Golden, Hop>(room, fall, 2 * taps + 10240), dc[4], dc[8]);
        });
    }

    void section6() {
        std::printf("6. Float against P0 in double, one path, 24,000 taps: the error's RMS re the "
                    "output's, dB. Noise;\n"
                    "   noise that falls 80 dB, a response's length after the fall, and 10,240 "
                    "frames later;\n"
                    "   and a constant through nine responses, whose gain at DC is what chance "
                    "gives.\n\n");
        rounding_at<128>();
        rounding_at<512>();
        std::printf("\n");
    }


    // 7. The bytes.

    template <std::size_t Hop, change C>
    void bytes(std::size_t taps, std::size_t paths) {
        each<float, 2, 2, Hop, C>([&](auto t, const char* name) {
            using Stage  = typename decltype(t)::type;
            using design = typename Stage::design_type;
            const paths_t h =
                paths == 4
                    ? paths_t(4, std::vector<double>(taps, 0.0))
                    : paths_t{
                          std::vector<double>(taps, 0.0), {}, {}, std::vector<double>(taps, 0.0)};
            const held_design<Stage> d(h, taps);
            const Stage              stage(*d.design);
            const std::size_t        table =
                design::table_size_for({h[0].size(), h[1].size(), h[2].size(), h[3].size()}) * 8;
            const std::size_t ring = stage.backing_size() * 8;
            std::printf("  %3zu %6zu %zu %-4s %-24s %9zu %9zu %9zu %9zu %7zu %7zu\n", Hop, taps,
                        paths, C == change::fade ? "fade" : "step", name, ring, table, ring + table,
                        ring + 2 * table, sizeof(typename Stage::state),
                        sizeof(typename Stage::workspace));
        });
    }

    void section7() {
        std::printf(
            "7. Bytes, 2 in and 2 out, float: the ring (the backing), a table, the two, the ring "
            "and two tables\n"
            "   (an exchange's), the state and the workspace, for responses of `taps` in 2 or 4 "
            "paths.\n\n"
            "  Hop   taps paths     structure                     ring     table      both  2 "
            "tables   state    work\n");
        for (const std::size_t taps : {std::size_t{24000}, std::size_t{96000}}) {
            for (const std::size_t paths : {std::size_t{2}, std::size_t{4}}) {
                bytes<128, change::step>(taps, paths);
                bytes<512, change::step>(taps, paths);
            }
        }
        bytes<128, change::fade>(24000, 4);
        bytes<512, change::fade>(24000, 4);
        std::printf("\n");
    }


    // 8. The generic harness.

    template <typename Stage>
    bool harness_over(const char* what, const Stage& stage) {
        const ::testing::AssertionResult results[] = {
            catenae_test::reset_ignores_storage(stage), catenae_test::counts_are_exact(stage),
            catenae_test::arrival_numbers_hold(stage, true),
            catenae_test::splitting_is_bit_exact(stage)};
        bool ok = true;
        std::printf("  %-46s", what);
        for (const auto& result : results) {
            std::printf(" %s", result ? "pass" : "FAIL");
            ok = ok && result;
        }
        std::printf("\n");
        for (const auto& result : results) {
            if (!result) {
                std::printf("      %s\n", result.message());
            }
        }
        return ok;
    }

    template <typename S, std::size_t In, std::size_t Hop, change C>
    bool harness_at() {
        bool ok = true;
        each<S, In, In, Hop, C>([&](auto t, const char* name) {
            using Stage = typename decltype(t)::type;
            const paths_t paths =
                In == 1
                    ? paths_t{decaying(9 * Hop + 9, 81)}
                    : paths_t{
                          decaying(9 * Hop + 9, 81), decaying(Hop, 82), {}, decaying(5 * Hop, 83)};
            const held_design<Stage> d(paths, 9 * Hop + 9);
            char                     what[96];
            std::snprintf(what, sizeof what, "%s, %zu by %zu, Hop %zu, %s, %s",
                          std::is_same<S, float>::value ? "float" : "double", In, In, Hop,
                          C == change::fade ? "fade" : "step", name);
            ok = harness_over(what, Stage(*d.design)) && ok;
            if constexpr (std::is_same<S, float>::value && In == 2 && C == change::step) {
                std::snprintf(what, sizeof what, "  chain: gain | %s", name);
                ok = harness_over(what, catenae::chain(catenae::gain<float, 2>(0.5f, 0u))
                                            | Stage(*d.design))
                     && ok;
                std::snprintf(what, sizeof what, "  chain: gain | steady{%s}", name);
                ok = harness_over(what, catenae::chain(catenae::gain<float, 2>(0.5f, 0u))
                                            | catenae::steady{Stage(*d.design)})
                     && ok;
            }
        });
        return ok;
    }

    void section8() {
        std::printf("8. The generic harness: reset_ignores_storage, counts_are_exact, "
                    "arrival_numbers_hold (exact),\n"
                    "   splitting_is_bit_exact, in that order.\n\n");
        bool ok = harness_at<float, 2, 16, change::step>();
        ok      = harness_at<float, 1, 64, change::step>() && ok;
        ok      = harness_at<double, 2, 64, change::fade>() && ok;
        verdict(
            ok,
            "8: the generic tests pass over each structure, bare, behind a gain and inside steady");
    }

} // namespace


int main(int argc, char** argv) {
    void (*const sections[])() = {section1, section2, section3, section4,
                                  section5, section6, section7, section8};
    const long only            = argc > 1 ? std::strtol(argv[1], nullptr, 10) : 0;
    for (long n = 1; n <= 8; ++n) {
        if (only == 0 || only == n) {
            sections[n - 1]();
        }
    }
    return g_ok ? 0 : 1;
}
