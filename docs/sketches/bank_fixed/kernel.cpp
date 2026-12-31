// Copyright 2026 Timothy Place

/// @file kernel.cpp
/// @brief model.py's scenarios through bank.h over the library's kernel, and what bank.h is held to beside it.
///
/// Throwaway (docs/sketches/bank_fixed). `kernel run` reads the scenarios and prints their digests; `kernel check`
/// holds a band to the library's `svf_frame`, a ramping frame to the static form of its words, a split to the
/// whole, and design.h in float to the library's own float designer.

#include <cstdio>
#include <cstring>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

#include "bank.h"
#include "catenae/bands.h"
#include "design.h"

namespace {

    using catenae::q15;
    using catenae::q31;
    using catenae::q4_27;
    using sketch::fixed_5;
    namespace d = catenae::detail;

    std::uint64_t fold(std::uint64_t digest, std::int64_t value) {
        return (digest ^ static_cast<std::uint64_t>(value)) * 1099511628211ull;
    }

    struct scenario {
        long                        id;
        std::string                 format, kind;
        std::size_t                 sections, bands, channels, frames, spacing;
        std::uint32_t               length, a, seed;
        std::vector<fixed_5>        designs[2];
        std::vector<sketch::direct> straight[2];
    };

    template <typename S>
    std::vector<catenae::storage_t<S>> inputs(const scenario& s) {
        using sample             = catenae::storage_t<S>;
        constexpr int       bits = 8 * static_cast<int>(sizeof(sample));
        const std::int64_t  top  = std::int64_t{1} << (bits - 1);
        std::vector<sample> out;
        std::uint32_t       x      = s.seed;
        const std::size_t   period = s.seed % 97 + 2;
        for (std::size_t i = 0; i < s.frames * s.channels; ++i) {
            x                       = x * 1664525u + 1013904223u;
            const std::int64_t full = static_cast<std::int64_t>(x >> (32 - bits)) - top;
            const std::size_t  f    = i / s.channels;
            std::int64_t       v    = static_cast<std::int64_t>(x >> 29u) - 4;
            if (s.kind == "noise") {
                v = full;
            }
            else if (s.kind == "within") {
                v = full >> 4;
            }
            else if (s.kind == "square") {
                v = (f / period) % 2 == 0 ? top - 1 : -top;
            }
            else if (s.kind == "stops") {
                v = 2 * f < s.frames ? full : 0;
            }
            else if (s.kind == "rings") {
                v = ((static_cast<std::uint64_t>(s.seed) * f) >> 31u & 1u) != 0 ? top - 1 : -top;
            }
            out.push_back(static_cast<sample>(v));
        }
        return out;
    }

    /// The other form over a scenario's input, taken to Q4.27's word: a q31 sample's bits as they are.
    template <typename S, std::size_t Sections, std::size_t Bands, std::size_t Ch>
    std::uint64_t direct_run(const scenario& s, const std::vector<catenae::storage_t<S>>& x) {
        using bank = sketch::direct_bank<Ch, Bands, Sections>;
        std::vector<std::int32_t> in(x.size()), out(s.frames * Ch * Bands);
        for (std::size_t i = 0; i < x.size(); ++i) {
            in[i] = catenae::shift_left(std::int32_t{x[i]}, sizeof(x[i]) == 2 ? 12 : 0);
        }
        bank                 stage{};
        typename bank::state st{};
        for (std::size_t f = 0; f < s.frames; f += s.spacing) {
            for (std::size_t i = 0; i < stage.rows.size(); ++i) {
                stage.rows[i] = s.straight[(f / s.spacing) % 2][i];
            }
            stage.split(st, in.data() + f * Ch, out.data() + f * Ch * Bands, std::min(s.spacing, s.frames - f));
        }
        std::uint64_t others = 14695981039346656037ull;
        for (const std::int32_t v : out) {
            others = fold(others, v);
        }
        for (const auto& band : st.bands) {
            for (const auto& channel : band) {
                for (const sketch::direct_memory& at : channel) {
                    others = fold(fold(fold(fold(others, at.y1), at.y2), at.e1), at.e2);
                }
            }
        }
        return others;
    }

    template <typename S, std::size_t Sections, std::size_t Bands, std::size_t Ch>
    void play(const scenario& s) {
        using bank                           = sketch::moving<S, Ch, Bands, Sections>;
        using meter                          = sketch::meter<S, Ch, Bands, Sections>;
        const auto                         x = inputs<S>(s);
        std::vector<catenae::storage_t<S>> y(s.frames * Ch * Bands);
        bank                               stage{};
        meter                              hears{};
        typename bank::state               st{};
        typename meter::state              held{};
        stage.length         = s.length;
        hears.a              = s.a;
        std::uint64_t meters = 14695981039346656037ull;
        for (std::size_t f = 0; f < s.frames;) {
            for (std::size_t i = 0; i < stage.rows.size(); ++i) {
                stage.rows[i] = s.designs[(f / s.spacing) % 2][i];
            }
            hears.rows = stage.rows;
            if (f == 0) {
                stage.reset(st);
            }
            const std::size_t n = std::min(s.spacing, s.frames - f);
            stage.run(st, x.data() + f * Ch, y.data() + f * Ch * Bands, n);
            for (std::size_t g = 0; g < n; ++g) {
                hears.analyze(held, x.data() + (f + g) * Ch, 1);
                if ((f + g + 1) % 480 == 0) {
                    for (const std::int64_t m : held.latest) {
                        meters = fold(meters, m);
                    }
                }
            }
            f += n;
        }
        std::uint64_t outs = 14695981039346656037ull;
        for (const auto v : y) {
            outs = fold(outs, v);
        }
        for (const auto& band : st.ic) {
            for (const auto& channel : band) {
                for (const auto& ic : channel) {
                    outs = fold(fold(outs, ic[0]), ic[1]);
                }
            }
        }
        for (const sketch::level& m : held.levels) {
            meters = fold(fold(meters, m.high), m.low);
        }
        std::printf("%ld %s %016llx %016llx %016llx\n", s.id, s.format.c_str(), static_cast<unsigned long long>(outs),
                    static_cast<unsigned long long>(meters),
                    static_cast<unsigned long long>(direct_run<S, Sections, Bands, Ch>(s, x)));
    }

    template <typename S, std::size_t Sections>
    void shaped(const scenario& s) {
        s.bands == 1 ? play<S, Sections, 1, 1>(s)
                     : (s.bands == 2 ? play<S, Sections, 2, 2>(s) : play<S, Sections, 3, 1>(s));
    }

    template <typename S>
    void counted(const scenario& s) {
        s.sections == 1   ? shaped<S, 1>(s)
        : s.sections == 2 ? shaped<S, 2>(s)
        : s.sections == 3 ? shaped<S, 3>(s)
                          : shaped<S, 4>(s);
    }

    void run() {
        for (std::string line; std::getline(std::cin, line);) {
            std::istringstream in(line);
            scenario           s{};
            in >> s.id >> s.format >> s.sections >> s.bands >> s.channels >> s.frames >> s.length >> s.spacing >> s.a
                >> s.kind >> s.seed;
            for (std::size_t design = 0; design < 2; ++design) {
                for (std::size_t i = 0; i < s.bands * s.sections; ++i) {
                    std::int32_t   g{}, k{}, m1{};
                    sketch::direct w{};
                    in >> g >> k >> m1 >> w.b >> w.c1 >> w.c2 >> w.z;
                    s.designs[design].push_back(sketch::derived(g, k, m1));
                    s.straight[design].push_back(w);
                }
            }
            s.format == "q15" ? counted<q15>(s) : (s.format == "q31" ? counted<q31>(s) : counted<q4_27>(s));
        }
    }

    // --- What bank.h is held to ----------------------------------------------------------------

    std::uint32_t s_x = 1;
    std::uint32_t next() {
        return s_x = s_x * 1664525u + 1013904223u;
    }

    template <typename S, std::size_t Sections>
    void hold(const char* name) {
        using sample                   = catenae::storage_t<S>;
        using value                    = d::svf_state_t<S>;
        using bank                     = sketch::moving<S, 1, 1, Sections>;
        constexpr std::size_t k_frames = 3000;
        long                  as_svf = 0, ramped = 0, split = 0, frames = 0;
        for (int design = 0; design < 40; ++design) {
            bank       stage{};
            const auto draw = [&] {
                std::array<fixed_5, Sections> rows{};
                const float                   centre = 0.0002f + 0.47f * static_cast<float>(next() >> 8u) / 16777216.0f;
                const float                   q      = 0.0625f + 20.0f * static_cast<float>(next() >> 8u) / 16777216.0f;
                const auto                    made   = sketch::words_of(sketch::design<float>(
                    centre, q, catenae::band_fit::centre, static_cast<int>(Sections), sketch::split::even));
                for (std::size_t s = 0; s < Sections; ++s) {
                    rows[s] = made[s];
                }
                return rows;
            };
            stage.rows   = draw();
            stage.length = 1000;
            typename bank::state whole{}, parts{};
            stage.reset(whole);
            stage.reset(parts);
            sketch::memory<S, Sections> svf{}, still{};
            stage.rows = draw();
            std::vector<sample> x(k_frames), y(k_frames), z(k_frames);
            for (sample& v : x) {
                v = static_cast<sample>(next() >> 16u);
                v = static_cast<sample>(sizeof(sample) == 4 ? static_cast<std::int32_t>(next()) : v);
            }
            const auto ran = whole; // the words a ramp starts from
            stage.run(whole, x.data(), y.data(), k_frames);
            for (std::size_t f = 0; f < k_frames;) {
                const std::size_t n = std::min<std::size_t>(1 + next() % 90, k_frames - f);
                stage.run(parts, x.data() + f, z.data() + f, n);
                f += n;
            }
            for (std::size_t f = 0; f < k_frames; ++f) {
                // The words of the frame, from the ramp's law over the two designs.
                std::array<fixed_5, Sections> w{};
                const auto                    left = f < 1000 ? 999 - static_cast<std::int64_t>(f) : 0;
                for (std::size_t s = 0; s < Sections; ++s) {
                    const auto                  to = bank::moves(stage.rows[s]);
                    std::array<std::int32_t, 3> now{};
                    for (std::size_t j = 0; j < 3; ++j) {
                        now[j] = static_cast<std::int32_t>(
                            to[j]
                            - catenae::shift_right(d::svf_ramp_step(ran.ramp[s].goal[j], to[j], 1000) * left, 30));
                    }
                    w[s] = sketch::derived(now[0], now[1], now[2]);
                }
                const value v0 = sketch::taken_up<S, S>(x[f]);
                ramped += sketch::band_frame<S, Sections>(w, still, v0) != y[f];
                value        v = v0;
                std::int64_t out{};
                for (std::size_t s = 0; s < Sections; ++s) {
                    const auto sum = d::svf_frame(d::svf_row<std::int32_t>{w[s].g, w[s].k, 0, w[s].m1, 0},
                                                  d::svf_pair<std::int32_t>{w[s].a1, w[s].a2}, svf[s], v);
                    out            = sum.rounded(26 + d::k_svf_below<S>, std::numeric_limits<sample>::min(),
                                                 std::numeric_limits<sample>::max());
                    v = static_cast<value>(sum.rounded(26, -d::k_svf_joint_limit<value>, d::k_svf_joint_limit<value>));
                }
                as_svf += out != y[f];
                split += y[f] != z[f];
                ++frames;
            }
        }
        std::printf(
            "%-6s %zu sections: of %ld frames %ld differ from svf_frame, %ld from the static form of their words, "
            "%ld under a split\n",
            name, Sections, frames, as_svf, ramped, split);
    }

    template <std::size_t Sections>
    void designer(float rate, catenae::band_fit fit) {
        const auto list  = catenae::at_rate<float>(*catenae::standard_bands<30>(25.0f, 20000.0f), rate);
        const auto made  = catenae::filter_bank_table<float, 30, Sections>::from_spec({*list, fit});
        double     off_g = 0.0, off_k = 0.0, off_m = 0.0;
        for (std::size_t b = 0; b < 30; ++b) {
            const auto mine = sketch::design<float>(list->centre[b], list->q[b], fit, static_cast<int>(Sections),
                                                    sketch::split::corners);
            for (std::size_t s = 0; s < Sections; ++s) {
                const auto& w = made->sections[b * Sections + s];
                off_g         = std::max(off_g, std::fabs(static_cast<double>(w.g) / mine[s].g - 1.0));
                off_k         = std::max(off_k, std::fabs(static_cast<double>(w.k) / mine[s].k - 1.0));
                off_m         = std::max(off_m, std::fabs(static_cast<double>(w.m1) / mine[s].m1 - 1.0));
            }
        }
        std::printf(
            "design.h in float beside the library's, 30 third-octaves, %6.0f Hz, %s, %zu sections: g, k and m1 within "
            "%.1e, %.1e, %.1e\n",
            static_cast<double>(rate), fit == catenae::band_fit::edges ? "edges " : "centre", Sections, off_g, off_k,
            off_m);
    }

    template <typename S, std::size_t Bands, std::size_t Sections>
    void size(const char* name) {
        std::printf(
            "%-6s %2zu bands of %zu sections, mono, bytes of state: the static form %zu, the moving one %zu, the meter %zu\n",
            name, Bands, Sections, sizeof(std::array<sketch::memory<S, Sections>, Bands>),
            sizeof(typename sketch::moving<S, 1, Bands, Sections>::state),
            sizeof(typename sketch::meter<S, 1, Bands, Sections>::state));
    }

} // namespace

int main(int argc, char** argv) {
    if (argc == 2 && std::strcmp(argv[1], "run") == 0) {
        run();
        return 0;
    }
    hold<q15, 1>("q15"), hold<q15, 2>("q15"), hold<q15, 3>("q15"), hold<q15, 4>("q15");
    hold<q31, 1>("q31"), hold<q31, 2>("q31"), hold<q31, 3>("q31"), hold<q31, 4>("q31");
    hold<q4_27, 1>("q4_27"), hold<q4_27, 2>("q4_27"), hold<q4_27, 3>("q4_27"), hold<q4_27, 4>("q4_27");
    for (const catenae::band_fit fit : {catenae::band_fit::edges, catenae::band_fit::centre}) {
        designer<1>(48000.0f, fit), designer<2>(48000.0f, fit), designer<3>(48000.0f, fit), designer<4>(48000.0f, fit);
    }
    std::printf("a design of 24 bands of one section in these words: %zu bytes\n",
                sizeof(fixed_5) * 24 + sizeof(catenae::filter_bank_numbers));
    size<q4_27, 10, 1>("q4_27"), size<q4_27, 31, 3>("q4_27"), size<q15, 10, 1>("q15"), size<q15, 31, 3>("q15");
    return 0;
}
