// Copyright 2026 Timothy Place

/// @file kernel.cpp
/// @brief `kernel run` runs model.py's scenarios, read on standard input, through `kernel.h` and prints
/// each one's digests; `kernel check` holds `walk.h` to `kernel.h` and to catenae's own float kernel.
///
/// Throwaway (docs/sketches/crossover_fixed).

#include <cinttypes>
#include <cstring>
#include <iostream>
#include <memory>
#include <random>
#include <string>

#include "walk.h"

namespace {

    using namespace sketch;

    struct call {
        std::size_t       frames;
        std::uint32_t     ramp;
        std::vector<word> gs;
    };

    struct scenario {
        std::string       name, kind;
        std::size_t       bands, order;
        int               shift;
        std::uint32_t     seed;
        std::vector<call> calls;
    };

    void fold(std::uint64_t& digest, value v) {
        digest = (digest ^ static_cast<std::uint64_t>(v)) * 1099511628211ull;
    }

    template <std::size_t Bands, std::size_t Order>
    void run(const scenario& s) {
        using stage      = moving<1, Bands, Order>;
        using gs         = typename stage::kernel::gs_type;
        const auto to_gs = [](const std::vector<word>& from) -> gs {
            gs g{};
            for (std::size_t i = 0; i < g.size(); ++i) {
                g[i] = from[i];
            }
            return g;
        };
        auto  st     = std::make_unique<typename stage::state>();
        stage filter = stage::of(to_gs(s.calls[0].gs), 0);
        filter.reset(*st);
        std::size_t total = 0;
        for (const call& c : s.calls) {
            total += c.frames;
        }
        std::vector<sample> in(total);
        std::uint32_t       seed = s.seed;
        for (std::size_t n = 0; n < total; ++n) {
            seed           = seed * 1664525u + 1013904223u;
            std::int64_t x = static_cast<std::int32_t>(seed);
            if (s.kind == "square") {
                x = (n / 24) % 2 == 0 ? 2147483647ll : -2147483648ll;
            }
            else if (s.kind == "alternate") {
                x = n % 2 == 0 ? 2147483647ll : -2147483648ll;
            }
            else if (s.kind == "silence" && n >= total / 4) {
                x = 0;
            }
            in[n] = static_cast<sample>(catenae::shift_right(x, s.shift));
        }
        std::vector<sample> out(total * Bands), whole(total);
        std::size_t         at = 0;
        for (const call& c : s.calls) {
            filter = stage::of(to_gs(c.gs), c.ramp);
            filter.run(*st, in.data() + at, out.data() + at * Bands, c.frames);
            at += c.frames;
        }
        sum_bands<1, Bands>(out.data(), whole.data(), total);
        std::uint64_t digests[3] = {14695981039346656037ull, 14695981039346656037ull, 14695981039346656037ull};
        for (const sample y : out) {
            fold(digests[0], y);
        }
        for (const sample y : whole) {
            fold(digests[1], y);
        }
        for (const value v : st->ic[0]) {
            fold(digests[2], v);
        }
        std::printf("%s out %016" PRIx64 " sum %016" PRIx64 " state %016" PRIx64 "\n", s.name.c_str(), digests[0],
                    digests[1], digests[2]);
    }

    /// `f` of the shape's two numbers as template arguments.
    template <typename F, std::size_t... B>
    bool with_bands(std::size_t bands, std::index_sequence<B...>, F&& f) {
        return ((bands == B + 2 && (f(std::integral_constant<std::size_t, B + 2>{}), true)) || ...);
    }

    template <std::size_t Order, typename F>
    bool with(std::size_t bands, F&& f) {
        if constexpr (Order <= 8) {
            return with_bands(bands, std::make_index_sequence<15>{}, f);
        }
        else {
            return (bands == 2 && (f(std::integral_constant<std::size_t, 2>{}), true))
                   || (bands == 3 && (f(std::integral_constant<std::size_t, 3>{}), true))
                   || (bands == 5 && (f(std::integral_constant<std::size_t, 5>{}), true))
                   || (bands == 10 && (f(std::integral_constant<std::size_t, 10>{}), true))
                   || (bands == 16 && (f(std::integral_constant<std::size_t, 16>{}), true));
        }
    }

    int run_all() {
        scenario    s;
        std::size_t calls = 0;
        while (std::cin >> s.name >> s.bands >> s.order >> s.kind >> s.shift >> s.seed >> calls) {
            s.calls.resize(calls);
            for (call& c : s.calls) {
                std::cin >> c.frames >> c.ramp;
                c.gs.resize(s.bands - 1);
                for (word& g : c.gs) {
                    std::cin >> g;
                }
            }
            const bool known = s.order == 4    ? with<4>(s.bands, [&](auto b) { run<decltype(b)::value, 4>(s); })
                               : s.order == 8  ? with<8>(s.bands, [&](auto b) { run<decltype(b)::value, 8>(s); })
                               : s.order == 12 ? with<12>(s.bands, [&](auto b) { run<decltype(b)::value, 12>(s); })
                                               : with<16>(s.bands, [&](auto b) { run<decltype(b)::value, 16>(s); });
            if (!known) {
                return 1;
            }
        }
        return 0;
    }

    /// Frames in which walk.h and the kernels differ, a shape at three layouts.
    template <std::size_t Bands, std::size_t Order>
    std::array<std::size_t, 2> differ() {
        using fixed = tree<Bands, Order>;
        using real  = d::crossover_kernel<double, Bands, Order>;
        const walk                 t(Bands, Order);
        std::array<std::size_t, 2> out{};
        std::mt19937               draw(1);
        for (const auto& f : {spread(Bands, 1.0e-4, 0.49), spread(Bands, 0.002, 0.2), spread(Bands, 0.4, 0.49)}) {
            const std::vector<word>    gs = g_words(f);
            typename fixed::words_type w{};
            typename real::words_type  r{};
            std::vector<double>        rg;
            for (std::size_t s = 0; s + 1 < Bands; ++s) {
                w[s] = fixed::derive(gs[s]);
                rg.push_back(exact_g(f[s]));
                r[s] = real::derive(rg[s]);
            }
            auto                            m = std::make_unique<typename fixed::memory_type>();
            auto                            q = std::make_unique<typename real::memory_type>();
            std::vector<value>              ic(2 * t.sections), v(t.values);
            std::vector<double>             rc(2 * t.sections), u(t.values);
            const std::vector<four<word>>   words = fixed_words(gs, Order);
            const std::vector<four<double>> reals = real_words<double>(rg, Order);
            for (int n = 0; n < 2000; ++n) {
                const auto                x = static_cast<sample>(draw());
                std::array<sample, Bands> a{};
                std::array<value, Bands>  b{};
                std::array<double, Bands> c{}, e{};
                fixed::frame(w, *m, x, a.data(), 1);
                frame(t, words, ic, catenae::shift_left(static_cast<value>(x), k_below), v, b.data());
                real::frame(r, *q, static_cast<double>(x), c.data(), 1);
                frame(t, reals, rc, static_cast<double>(x), u, e.data());
                bool same = true;
                for (std::size_t i = 0; i < Bands; ++i) {
                    same = same && a[i] == as_sample(b[i]);
                }
                out[0] += same && std::equal(ic.begin(), ic.end(), m->begin()) ? 0 : 1;
                out[1] +=
                    std::memcmp(c.data(), e.data(), sizeof c) == 0 && std::memcmp(rc.data(), q->data(), sizeof *q) == 0
                        ? 0
                        : 1;
            }
        }
        return out;
    }

    int check() {
        std::size_t shapes = 0, fixed = 0, real = 0;
        const auto  one = [&](auto b, auto o) {
            const auto r = differ<decltype(b)::value, decltype(o)::value>();
            ++shapes;
            fixed += r[0];
            real += r[1];
        };
        for (std::size_t b = 2; b <= 16; ++b) {
            with<4>(b, [&](auto n) { one(n, std::integral_constant<std::size_t, 4>{}); });
            with<8>(b, [&](auto n) { one(n, std::integral_constant<std::size_t, 8>{}); });
            with<12>(b, [&](auto n) { one(n, std::integral_constant<std::size_t, 12>{}); });
            with<16>(b, [&](auto n) { one(n, std::integral_constant<std::size_t, 16>{}); });
        }
        std::printf("walk.h over %zu shapes, 6,000 frames each: %zu frames differ from kernel.h in a band or in the "
                    "memory,\n%zu from catenae's own crossover_kernel<double, ...>\n",
                    shapes, fixed, real);
        return fixed + real == 0 ? 0 : 1;
    }

} // namespace

int main(int argc, char** argv) {
    const std::string mode = argc == 2 ? argv[1] : "";
    return mode == "run" ? run_all() : (mode == "check" ? check() : 2);
}
