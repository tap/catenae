// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir/third): what the third header (partitioned_fir_sketch3.h,
// a design taken up at a hop's first frame alone) measures on the host, in five sections;
// "measure3 N" runs section N and "measure3" all of them. Each section prints a table and a PASS
// or FAIL line; the program returns the count of FAIL lines. README.md says what each found. The
// second sketch's header is compiled in beside the third, so the two stages are compared bit for
// bit in one program, over the same designs: the design's type is the second sketch's.
//
//    1  the bits: where every design is set before a hop's first frame, the second sketch's
//    2  the rule as built: which hop is stepped or faded, settled(), a reset, a table made not a
//       number the moment settled() says it is read no more
//    3  a table written again in place: the checker's five cases, the second README's sequences
//       (its findings 27 to 29), under the serial this program was built with (SKETCH3_SERIAL)
//    4  the wait: the frame a design's first sample is heard, in both headers
//    5  the bytes, by sizeof
//
// The signals, the rigs and the helpers are measure2.cpp's (../second), copied.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <type_traits>
#include <utility>
#include <vector>

#include "catenae/chain.h"
#include "partitioned_fir_sketch3.h"

namespace {

    using sketch2::exchange;
    using sketch3::change;

    template <typename S, std::size_t In, std::size_t Out, std::size_t Hop, std::size_t Spread = 0,
              exchange X = exchange::step>
    using pfir2 = sketch2::partitioned_fir<S, In, Out, Hop, Spread, X>;

    template <typename S, std::size_t In, std::size_t Out, std::size_t Hop, std::size_t Spread = 0,
              change C = change::step>
    using pfir3 = sketch3::partitioned_fir<S, In, Out, Hop, Spread, C>;

    int g_failures = 0;

    void verdict(bool ok, const char* what) {
        std::printf("%s: %s\n\n", ok ? "PASS" : "FAIL", what);
        if (!ok) {
            ++g_failures;
        }
    }


    // The signals, measure2.cpp's: the same on every host.

    struct rng {
        std::uint32_t s;

        std::uint32_t next() noexcept {
            s ^= s << 13u;
            s ^= s >> 17u;
            s ^= s << 5u;
            return s;
        }

        /// In [-1, 1), a multiple of 2^-23.
        float uniform() noexcept {
            return static_cast<float>(next() >> 8u) / 8388608.0f - 1.0f;
        }
    };

    std::vector<float> noise(std::size_t n, std::uint32_t seed, float level = 1.0f) {
        rng                g{seed};
        std::vector<float> v(n);
        for (float& x : v) {
            x = level * g.uniform();
        }
        return v;
    }

    /// Noise under an exponential that falls 60 dB over its length, its energy about 1.
    std::vector<float> decaying(std::size_t taps, std::uint32_t seed) {
        std::vector<float> v = noise(taps, seed);
        double             e = 0.0;
        for (std::size_t n = 0; n < taps; ++n) {
            v[n] = static_cast<float>(static_cast<double>(v[n])
                                      * std::exp(-6.907755 * static_cast<double>(n) / static_cast<double>(taps)));
            e += static_cast<double>(v[n]) * static_cast<double>(v[n]);
        }
        const double g = e > 0.0 ? 1.0 / std::sqrt(e) : 0.0;
        for (float& x : v) {
            x = static_cast<float>(static_cast<double>(x) * g);
        }
        return v;
    }

    template <typename T>
    std::vector<T> as(const std::vector<float>& v) {
        return std::vector<T>(v.begin(), v.end());
    }

    using paths_t = std::vector<std::vector<float>>; // path (i, o) at i * out + o

    template <typename T>
    bool same_bits(const std::vector<T>& a, const std::vector<T>& b) {
        return a.size() == b.size() && (a.empty() || std::memcmp(a.data(), b.data(), a.size() * sizeof(T)) == 0);
    }

    template <typename T>
    bool same_value(T a, T b) {
        return std::memcmp(&a, &b, sizeof(T)) == 0;
    }

    /// The values whose bits differ, over the shorter of the two, and the lengths' difference.
    template <typename T>
    std::size_t differing(const std::vector<T>& a, const std::vector<T>& b) {
        std::size_t count = a.size() > b.size() ? a.size() - b.size() : b.size() - a.size();
        for (std::size_t n = 0; n < std::min(a.size(), b.size()); ++n) {
            count += same_value(a[n], b[n]) ? 0u : 1u;
        }
        return count;
    }

    template <typename T>
    std::vector<std::vector<T>> typed(const paths_t& paths) {
        std::vector<std::vector<T>> taps;
        for (const std::vector<float>& h : paths) {
            taps.push_back(as<T>(h));
        }
        return taps;
    }

    const char* format_name(float) {
        return "float";
    }

    const char* format_name(double) {
        return "double";
    }

    /// `in` through a configuration and a state in calls of the sizes given, in turn and again:
    /// each call's output in storage of exactly what the stage says it writes.
    template <typename Stage>
    std::vector<typename Stage::value_type> run_calls(const Stage& stage, typename Stage::state& st,
                                                      typename Stage::workspace&                     ws,
                                                      const std::vector<typename Stage::value_type>& in,
                                                      const std::vector<std::size_t>&                sizes) {
        using T                  = typename Stage::value_type;
        const std::size_t frames = in.size() / Stage::inputs;
        std::vector<T>    out;
        std::size_t       at   = 0;
        std::size_t       call = 0;
        while (at < frames) {
            const std::size_t n = std::min(sizes[call++ % sizes.size()], frames - at);
            std::vector<T>    piece(Stage::outputs_for(st, n) * Stage::outputs);
            const std::size_t wrote =
                stage.run(st, ws, catenae::span<const T>(in.data() + at * Stage::inputs, n * Stage::inputs),
                          catenae::span<T>(piece.data(), piece.size()));
            if (wrote * Stage::outputs != piece.size()) {
                std::printf("a call wrote %zu frames where outputs_for said %zu\n", wrote,
                            piece.size() / Stage::outputs);
                std::exit(2);
            }
            out.insert(out.end(), piece.begin(), piece.end());
            at += n;
        }
        return out;
    }

    /// The double designer's design of `taps` into `table`: its table is the first sketch's.
    template <typename Design>
    Design design_of(const std::vector<std::vector<typename Design::value_type>>& taps, std::uint32_t most,
                     std::vector<typename Design::bin_type>& table) {
        typename Design::spec_type             spec{};
        std::array<std::size_t, Design::paths> sizes{};
        for (std::size_t path = 0; path < Design::paths; ++path) {
            spec.responses[path] = catenae::span<const typename Design::value_type>(taps[path].data(), taps[path].size());
            sizes[path]          = taps[path].size();
        }
        spec.most_partitions = most;
        table.assign(Design::table_size_for(sizes), typename Design::bin_type{});
        std::vector<catenae::complex<double>> work(Design::double_workspace_size);
        const auto made = Design::from_spec_double(
            spec, table, catenae::span<catenae::complex<double>, Design::double_workspace_size>(work.data(), work.size()));
        if (!made) {
            std::printf("the designer refused a design the program needs: %s\n", catenae::status_words(made.error()));
            std::exit(2);
        }
        return *made;
    }

    /// A stage of either header with everything it needs.
    template <typename Stage>
    struct rig {
        using T        = typename Stage::value_type;
        using design_t = typename Stage::design_type;

        std::vector<std::vector<T>>                taps;
        std::vector<typename Stage::bin_type>      table;
        Stage                                      stage;
        std::vector<typename Stage::backing_value> ring;
        std::vector<typename Stage::state>         st;
        std::vector<typename Stage::workspace>     ws;

        explicit rig(const paths_t& paths, std::uint32_t most = 0)
        : taps(typed<T>(paths))
        , stage(design_of<design_t>(taps, most, table))
        , st(1)
        , ws(1) {
            reset();
        }

        rig(const rig&)            = delete;
        rig& operator=(const rig&) = delete;

        void reset() {
            ring.assign(stage.backing_size(), typename Stage::backing_value{});
            std::memset(static_cast<void*>(ring.data()), 0xA5, ring.size() * sizeof(ring[0])); // whatever it held
            std::memset(static_cast<void*>(st.data()), 0x5A, sizeof(typename Stage::state));
            stage.reset(st[0], ring);
        }

        std::vector<T> run(const std::vector<T>& in, const std::vector<std::size_t>& sizes) {
            return run_calls(stage, st[0], ws[0], in, sizes);
        }
    };

    /// The second sketch's stage that steps and does not spread, of a stage's shape: what a
    /// design alone writes.
    template <typename Stage>
    using alone_of = pfir2<typename Stage::value_type, Stage::inputs, Stage::outputs, Stage::hop>;

    /// old + (new - old) (n + 1) / hop, in T: the difference, its product and the sum each rounded.
    template <typename T>
    T faded(T was, T now, std::size_t n, std::size_t hop) {
        const T w = static_cast<T>(n + 1) / static_cast<T>(hop);
        const T d = now - was;
        const T m = d * w;
        return was + m;
    }

    struct set_at {
        std::size_t frame;  ///< the frames consumed when the design is set
        std::size_t design; ///< which
    };

    /// Three designs of a shape, each state's ring bound for `most`.
    std::vector<paths_t> three_2x2(std::size_t hop) { // measure2's section E
        return {{decaying(3 * hop + 5, 61), decaying(hop, 62), {}, decaying(2 * hop, 63)},
                {decaying(hop / 2, 64), {}, decaying(9 * hop + 3, 65), decaying(6 * hop, 66)},
                {decaying(2 * hop + 7, 67), decaying(4 * hop, 68), decaying(hop, 69), {}}};
    }

    std::vector<paths_t> three_3x2(std::size_t hop) { // measure2's section A matrix, and two more of its kind
        return {{decaying(12 * hop + 17, 11), {}, decaying(hop / 2 - 3, 12), decaying(2 * hop + hop / 3, 13),
                 decaying(hop, 14), decaying(5 * hop, 15)},
                {decaying(hop, 21), decaying(7 * hop + 1, 22), {}, decaying(3 * hop, 23), decaying(11 * hop + 5, 24),
                 decaying(hop / 2, 25)},
                {{}, decaying(4 * hop + 9, 26), decaying(12 * hop, 27), {}, decaying(2 * hop, 28), decaying(hop + 1, 29)}};
    }

    constexpr std::uint32_t k_most = 13; // the ring's spectra a channel, for either shape

    /// A stage given the designs at the frames `sets` name, in calls of `sizes`, a call ending
    /// where a design is set. Each design's table is its own.
    template <typename Stage>
    std::vector<typename Stage::value_type> run_sets(const std::vector<paths_t>&                    designs,
                                                     const std::vector<typename Stage::value_type>& x,
                                                     const std::vector<set_at>&                     sets,
                                                     const std::vector<std::size_t>&                sizes) {
        using T = typename Stage::value_type;
        rig<Stage> a(designs[0], k_most);
        rig<Stage> held1(designs[1], k_most);
        rig<Stage> held2(designs[2], k_most);
        const typename Stage::design_type all[3] = {a.stage.design(), held1.stage.design(), held2.stage.design()};
        std::vector<T> got;
        std::size_t    at = 0;
        const auto     piece = [&](std::size_t to) {
            const std::vector<T> in(x.begin() + static_cast<std::ptrdiff_t>(at * Stage::inputs),
                                    x.begin() + static_cast<std::ptrdiff_t>(to * Stage::inputs));
            const std::vector<T> out = a.run(in, sizes);
            got.insert(got.end(), out.begin(), out.end());
            at = to;
        };
        for (const set_at& s : sets) {
            piece(s.frame);
            a.stage.set_design(all[s.design]);
        }
        piece(x.size() / Stage::inputs);
        return got;
    }

    /// What each design alone writes over x: the second sketch's stage, step and not spread.
    template <typename Stage>
    std::vector<std::vector<typename Stage::value_type>> alone_runs(const std::vector<paths_t>&                    designs,
                                                                    const std::vector<typename Stage::value_type>& x) {
        std::vector<std::vector<typename Stage::value_type>> y;
        for (const paths_t& d : designs) {
            rig<alone_of<Stage>> ref(d, k_most);
            y.push_back(ref.run(x, {50}));
        }
        return y;
    }


    // 1. The bits.

    /// One row: the third header against the second, no design set and designs set before hops'
    /// first frames. @return the values and splits that differ.
    template <typename Second, typename Third>
    std::size_t bits_row(const char* shape, const std::vector<paths_t>& designs, std::size_t& compared) {
        using T                   = typename Third::value_type;
        constexpr std::size_t hop = Third::hop;
        const std::size_t     frames = 20 * hop + 37;
        const std::vector<T>  x      = as<T>(noise(frames * Third::inputs, 35));
        // No design set: one call, and measure2's ten splits.
        std::vector<std::vector<std::size_t>> splits = {{1}, {7}, {64}, {hop}, {hop + 1}, {3 * hop}};
        for (std::uint32_t seed = 41; seed < 45; ++seed) {
            rng                      g{seed};
            std::vector<std::size_t> sizes(400);
            for (std::size_t& s : sizes) {
                s = g.next() % (seed == 44 ? 9u : 2u * static_cast<std::uint32_t>(hop) + 1u); // 0 among them
            }
            splits.push_back(sizes);
        }
        rig<Second>          second(designs[0], k_most);
        rig<Third>           third(designs[0], k_most);
        const std::vector<T> want  = second.run(x, {frames});
        std::size_t          plain = differing(third.run(x, {frames}), want);
        std::size_t          wrong = 0;
        for (const std::vector<std::size_t>& sizes : splits) {
            third.reset();
            wrong += same_bits(third.run(x, sizes), want) ? 0u : 1u;
        }
        // Designs set with no frame of a hop gathered: one a hop, two before one hop (the first is
        // never read), the same again, and back.
        const std::vector<set_at> sets = {{3 * hop, 1},  {4 * hop, 2},  {7 * hop, 0},  {7 * hop, 1}, {9 * hop, 1},
                                          {12 * hop, 2}, {13 * hop, 0}, {14 * hop, 0}, {17 * hop, 2}};
        const std::vector<std::vector<std::size_t>> cuts = {{hop / 4}, {1}, {7}, {hop}, {3 * hop}, {hop - 1, 0, 2}, {50}};
        const std::vector<T> want_sets = run_sets<Second>(designs, x, sets, {hop / 4});
        std::size_t          set_differ = 0;
        std::size_t          set_wrong  = 0;
        for (const std::vector<std::size_t>& sizes : cuts) {
            const std::size_t d = differing(run_sets<Third>(designs, x, sets, sizes), want_sets);
            set_differ += d;
            set_wrong += d != 0 ? 1u : 0u;
        }
        const std::size_t moved = differing(want_sets, want); // the sets are heard: the comparison has teeth
        compared += want.size() * (1 + splits.size()) + want_sets.size() * cuts.size();
        std::printf("  %-6s %4zu  %-5s %-4s spread %3zu | none set: %6zu values, %zu differ, %2zu of %zu splits differ | "
                    "set at hops' first frames: %zu differ in %zu of %zu splits (the sets move %zu of %zu values)\n",
                    format_name(T{}), hop, shape, Third::fades ? "fade" : "step", Third::spread, want.size(), plain,
                    wrong, splits.size(), set_differ, set_wrong, cuts.size(), moved, want.size());
        return plain + wrong + set_differ + (moved == 0 ? 1u : 0u);
    }

    template <typename S, std::size_t Hop, std::size_t Spread>
    std::size_t bits_at(std::size_t& compared) {
        const std::vector<paths_t> two   = three_2x2(Hop);
        const std::vector<paths_t> three = three_3x2(Hop);
        std::size_t                wrong = 0;
        wrong += bits_row<pfir2<S, 2, 2, Hop, Spread>, pfir3<S, 2, 2, Hop, Spread>>("2 by 2", two, compared);
        wrong += bits_row<pfir2<S, 2, 2, Hop, Spread, exchange::fade>, pfir3<S, 2, 2, Hop, Spread, change::fade>>(
            "2 by 2", two, compared);
        wrong += bits_row<pfir2<S, 3, 2, Hop, Spread>, pfir3<S, 3, 2, Hop, Spread>>("3 by 2", three, compared);
        wrong += bits_row<pfir2<S, 3, 2, Hop, Spread, exchange::fade>, pfir3<S, 3, 2, Hop, Spread, change::fade>>(
            "3 by 2", three, compared);
        return wrong;
    }

    template <typename S, std::size_t Hop>
    std::size_t bits_for(std::size_t& compared) {
        return bits_at<S, Hop, 0>(compared) + bits_at<S, Hop, 1>(compared) + bits_at<S, Hop, Hop - Hop / 4>(compared)
               + bits_at<S, Hop, Hop>(compared);
    }

    void section_1() {
        std::printf("1. The bits. The third header against the second, both compiled here over the same designs:\n"
                    "   no design set (20 Hop + 37 frames in one call and in measure2's ten splits), and nine designs\n"
                    "   set with no frame of a hop gathered (hops 3, 4, 7 twice, 9 again, 12, 13, 14 again, 17) in\n"
                    "   seven splits, the second header's run in calls of Hop/4 what each is compared with. Spread 0,\n"
                    "   1, Hop less a callback of Hop/4, and Hop; step and fade; SKETCH3_SERIAL %d.\n\n",
                    SKETCH3_SERIAL);
        std::size_t compared = 0;
        std::size_t wrong    = bits_for<float, 64>(compared);
        wrong += bits_for<float, 256>(compared);
        wrong += bits_for<double, 64>(compared);
        wrong += bits_for<double, 256>(compared);
        std::printf("\n   %zu values compared in 64 rows.\n\n", compared);
        verdict(wrong == 0, "1: where every design is set before a hop's first frame, every value of the third "
                            "header has the second header's bits, step and fade, spread or not, float and double");
    }


    // 2. The rule as built.

    struct rule_tally {
        std::size_t before = 0; ///< values that differ before the first hop that takes another design up
        std::size_t within = 0; ///< in the hops that take another design up
        std::size_t after  = 0; ///< elsewhere after
        std::size_t hops   = 0; ///< the hops that take another design up
        std::size_t total() const {
            return before + within + after;
        }
    };

    /// What the rule says each value is, from what each design alone writes: hop h is of the
    /// last design set with at most h Hop frames consumed; where that is another design than the
    /// hop before's, the hop is that design's (step) or the fade to it from the hop before's.
    template <typename Stage>
    std::vector<typename Stage::value_type> by_rule(const std::vector<std::vector<typename Stage::value_type>>& y,
                                                    const std::vector<set_at>& sets, std::vector<bool>* taken = nullptr) {
        using T                   = typename Stage::value_type;
        constexpr std::size_t hop = Stage::hop;
        constexpr std::size_t out = Stage::outputs;
        std::vector<T>        want(y[0].size());
        std::size_t           from = 0;
        std::size_t           next = 0;
        for (std::size_t h = 0; (h + 1) * hop * out <= want.size(); ++h) {
            std::size_t to = from;
            while (next < sets.size() && sets[next].frame <= h * hop) {
                to = sets[next++].design;
            }
            if (taken != nullptr) {
                taken->push_back(to != from);
            }
            for (std::size_t n = 0; n < hop; ++n) {
                for (std::size_t ch = 0; ch < out; ++ch) {
                    const std::size_t k = (h * hop + n) * out + ch;
                    want[k] = to != from && Stage::fades ? faded(y[from][k], y[to][k], n, hop) : y[to][k];
                }
            }
            from = to;
        }
        return want;
    }

    template <typename Stage>
    rule_tally rule_run(const std::vector<paths_t>& designs, const std::vector<std::vector<typename Stage::value_type>>& y,
                        const std::vector<typename Stage::value_type>& x, const std::vector<set_at>& sets,
                        const std::vector<std::size_t>& sizes) {
        using T                   = typename Stage::value_type;
        constexpr std::size_t per = Stage::hop * Stage::outputs;
        std::vector<bool>     taken;
        const std::vector<T>  want = by_rule<Stage>(y, sets, &taken);
        const std::vector<T>  got  = run_sets<Stage>(designs, x, sets, sizes);
        rule_tally            t;
        bool                  seen = false;
        for (std::size_t h = 0; h < taken.size(); ++h) {
            std::size_t bad = 0;
            for (std::size_t k = h * per; k < (h + 1) * per && k < got.size(); ++k) {
                bad += same_value(got[k], want[k]) ? 0u : 1u;
            }
            (taken[h] ? t.within : seen ? t.after : t.before) += bad;
            t.hops += taken[h] ? 1u : 0u;
            seen = seen || taken[h];
        }
        t.after += got.size() != want.size() ? 1000000u : 0u;
        return t;
    }

    struct scenario {
        const char*         what;
        std::vector<set_at> sets;
        std::size_t         hops; ///< the hops that take another design up, by the rule
    };

    /// measure2's ten scenarios and two more: hop 10 is frames 10 Hop to 11 Hop - 1.
    std::vector<scenario> scenarios(std::size_t hop) {
        const std::size_t h10 = 10 * hop;
        return {
            {"a  one design, set 15/16 of the way into hop 10: hop 11", {{h10 + hop - hop / 16, 1}}, 1},
            {"b  a second set in the same hop: hop 11 is the second's, the first never read",
             {{h10 + hop / 2, 1}, {h10 + hop - 1, 2}},
             1},
            {"c  a design set with one frame of the hop to come: hop 11", {{h10 + hop - 1, 1}}, 1},
            {"d  a design set with no frame of the hop gathered: hop 10", {{h10, 1}}, 1},
            {"e  one set inside hop 10, another with no frame of hop 11 gathered: hop 11 is the second's",
             {{h10 + hop / 2, 1}, {h10 + hop, 2}},
             1},
            {"f  one set inside hop 10, another inside hop 11: hops 11 and 12", {{h10 + hop / 2, 1}, {h10 + hop + hop / 2, 2}}, 2},
            {"g  the same design set again: none", {{h10 + hop / 2, 0}}, 0},
            {"h  a design set, then the first again in the same hop: none", {{h10 + hop / 4, 1}, {h10 + hop / 2, 0}}, 0},
            {"i  a design set twice in the same hop: hop 11", {{h10 + hop / 4, 1}, {h10 + hop / 2, 1}}, 1},
            {"j  three designs in three hops, and back: hops 11, 12 and 13",
             {{h10 + 1, 1}, {h10 + hop + 2, 2}, {h10 + 2 * hop + 3, 0}},
             3},
            {"k  a design at each of three hops' first frames: hops 10, 11 and 12",
             {{h10, 1}, {h10 + hop, 2}, {h10 + 2 * hop, 0}},
             3},
            {"l  a design at hop 10's first frame and another inside hop 10: hops 10 and 11", {{h10, 1}, {h10 + hop / 2, 2}}, 2},
        };
    }

    template <typename Stage>
    bool rule_rows(const char* what) {
        using T                   = typename Stage::value_type;
        constexpr std::size_t hop = Stage::hop;
        const std::vector<paths_t>                  designs = three_2x2(hop);
        const std::vector<T>                        x       = as<T>(noise(30 * hop * 2, 67));
        const auto                                  y       = alone_runs<Stage>(designs, x);
        const std::vector<std::vector<std::size_t>> splits  = {{50}, {1}, {7}, {hop}, {3 * hop}, {hop - 1, 0, 2}};
        std::printf("  %-34s", what);
        bool ok = true;
        for (const scenario& s : scenarios(hop)) {
            rule_tally sum;
            for (const std::vector<std::size_t>& sizes : splits) {
                const rule_tally t = rule_run<Stage>(designs, y, x, s.sets, sizes);
                sum.before += t.before;
                sum.within += t.within;
                sum.after += t.after;
                ok = ok && t.hops == s.hops;
            }
            std::printf(" %zu/%zu/%zu", sum.before, sum.within, sum.after);
            ok = ok && sum.total() == 0;
        }
        std::printf("\n");
        return ok;
    }

    /// settled(), through the sequence the README words; and a reset with a design waiting.
    template <typename Stage>
    bool settled_rows(const char* what) {
        using T                   = typename Stage::value_type;
        constexpr std::size_t hop = Stage::hop;
        const std::vector<paths_t> designs = three_2x2(hop);
        const std::vector<T>       x       = as<T>(noise(12 * hop * 2, 68));
        rig<Stage>                 a(designs[0], k_most);
        rig<Stage>                 b(designs[1], k_most);
        rig<Stage>                 c(designs[2], k_most);
        rig<alone_of<Stage>>       ref(designs[1], k_most);
        const auto design_a = a.stage.design();
        std::size_t at      = 0;
        const auto  to      = [&](std::size_t frame, std::size_t size) {
            const std::vector<T> in(x.begin() + static_cast<std::ptrdiff_t>(at * 2),
                                    x.begin() + static_cast<std::ptrdiff_t>(frame * 2));
            static_cast<void>(a.run(in, {size}));
            at = frame;
        };
        std::array<bool, 10> s{};
        to(2 * hop + 10, 50);
        s[0] = a.stage.settled(a.st[0]); // at rest in its design, 10 frames into hop 2
        a.stage.set_design(design_a);
        s[1] = a.stage.settled(a.st[0]); // the same design set again
        a.stage.set_design(b.stage.design());
        s[2] = a.stage.settled(a.st[0]); // another set inside the hop, before any call
        to(2 * hop + 40, 7);
        s[3] = a.stage.settled(a.st[0]); // 30 frames on, the hop in progress
        to(3 * hop, 7);
        s[4] = a.stage.settled(a.st[0]); // the hop in progress out, the design not yet taken up
        to(3 * hop + 1, 1);
        s[5] = a.stage.settled(a.st[0]); // one frame of the next hop: the design taken up
        to(4 * hop, 7);
        s[6] = a.stage.settled(a.st[0]); // that hop out
        a.stage.set_design(c.stage.design());
        s[7] = a.stage.settled(a.st[0]); // another set with no frame of a hop gathered
        a.stage.set_design(design_a);
        s[8] = a.stage.settled(a.st[0]); // and another over it: the one before is never read
        to(5 * hop, 7);
        s[9] = a.stage.settled(a.st[0]); // the hop that began with it out
        // A reset with a design waiting: 20 frames into a hop a design is set, and then the reset.
        to(5 * hop + 20, 7);
        a.stage.set_design(b.stage.design());
        const bool waiting = a.stage.settled(a.st[0]);
        a.reset();
        const bool           rested = a.stage.settled(a.st[0]);
        const std::vector<T> got    = a.run(x, {50});
        const std::vector<T> want   = ref.run(x, {50});
        std::printf("  %-22s settled: %d %d %d %d %d %d %d %d %d %d; a design waiting %d, after the reset %d, and %zu "
                    "of %zu values differ from that design's stage from rest\n",
                    what, s[0], s[1], s[2], s[3], s[4], s[5], s[6], s[7], s[8], s[9], waiting, rested,
                    differing(got, want), want.size());
        const std::array<bool, 10> step = {true, true, false, false, true, true, true, true, true, true};
        const std::array<bool, 10> fade = {true, true, false, false, false, false, true, false, false, true};
        return s == (Stage::fades ? fade : step) && !waiting && rested && same_bits(got, want);
    }

    struct poison_tally {
        std::size_t values = 0; ///< values written
        std::size_t differ = 0; ///< of them, those the rule does not give
        std::size_t nans   = 0; ///< of them, those not a number
        std::size_t sets   = 0; ///< designs set
        std::size_t made   = 0; ///< tables made not a number
        std::size_t hops   = 0; ///< hops that took another design up
    };

    /// A random run: designs set at random frames, calls of random sizes with calls of no frame
    /// among them; and after every call and every set, if the stage says it has settled (or, the
    /// control, whether it says so or not), every table but the configuration's is made not a
    /// number. A table is made again before its design is set.
    template <typename Stage>
    poison_tally poison_run(std::uint32_t seed, bool early) {
        using T                   = typename Stage::value_type;
        using bin_t               = typename Stage::bin_type;
        constexpr std::size_t hop = Stage::hop;
        const std::vector<paths_t> designs = three_2x2(hop);
        const std::size_t          frames  = 60 * hop;
        const std::vector<T>       x       = as<T>(noise(frames * 2, 90 + seed));
        const auto                 y       = alone_runs<Stage>(designs, x);
        rig<Stage>                 a(designs[0], k_most);
        rig<Stage>                 held1(designs[1], k_most);
        rig<Stage>                 held2(designs[2], k_most);
        std::vector<bin_t>*        tables[3] = {&a.table, &held1.table, &held2.table};
        const std::vector<bin_t>   master[3] = {a.table, held1.table, held2.table};
        const typename Stage::design_type all[3] = {a.stage.design(), held1.stage.design(), held2.stage.design()};
        bool                       bad[3]    = {false, false, false};
        std::size_t                current   = 0;
        poison_tally               t;
        const T                    nan = std::numeric_limits<T>::quiet_NaN();
        const auto                 poison = [&]() {
            if (!early && !a.stage.settled(a.st[0])) {
                return;
            }
            for (std::size_t d = 0; d < 3; ++d) {
                if (d != current && !bad[d]) {
                    std::fill(tables[d]->begin(), tables[d]->end(), bin_t{nan, nan});
                    bad[d] = true;
                    ++t.made;
                }
            }
        };
        rng                 g{seed * 7919u + 1u};
        std::vector<set_at> sets;
        std::vector<T>      got;
        std::size_t         at = 0;
        while (at < frames) {
            if (g.next() % 5u == 0u) {
                const std::size_t d = g.next() % 3u;
                if (bad[d]) {
                    *tables[d] = master[d];
                    bad[d]     = false;
                }
                a.stage.set_design(all[d]);
                current = d;
                sets.push_back(set_at{at, d});
                ++t.sets;
                poison();
            }
            const std::uint32_t kind = g.next() % 8u;
            const std::size_t   want = kind == 0u ? 0u : kind == 1u ? hop - at % hop : 1u + g.next() % (hop / 2u);
            const std::size_t   n    = std::min(want, frames - at);
            std::vector<T>      piece(Stage::outputs_for(a.st[0], n) * 2);
            static_cast<void>(a.stage.run(a.st[0], a.ws[0], catenae::span<const T>(x.data() + at * 2, n * 2),
                                          catenae::span<T>(piece.data(), piece.size())));
            got.insert(got.end(), piece.begin(), piece.end());
            at += n;
            poison();
        }
        std::vector<bool>    taken;
        const std::vector<T> want = by_rule<Stage>(y, sets, &taken);
        for (const bool b : taken) {
            t.hops += b ? 1u : 0u;
        }
        t.values = got.size();
        for (std::size_t k = 0; k < got.size() && k < want.size(); ++k) {
            t.differ += same_value(got[k], want[k]) ? 0u : 1u;
            t.nans += got[k] != got[k] ? 1u : 0u;
        }
        t.differ += got.size() != want.size() ? 1000000u : 0u;
        return t;
    }

    template <typename Stage>
    bool poison_rows(const char* what) {
        poison_tally sum;
        poison_tally control;
        for (std::uint32_t seed = 1; seed <= 6; ++seed) {
            const poison_tally t = poison_run<Stage>(seed, false);
            const poison_tally c = poison_run<Stage>(seed, true);
            sum.values += t.values;
            sum.differ += t.differ;
            sum.nans += t.nans;
            sum.sets += t.sets;
            sum.made += t.made;
            sum.hops += t.hops;
            control.differ += c.differ;
            control.nans += c.nans;
        }
        std::printf("  %-22s %4zu sets, %4zu hops take another design up, %4zu tables made not a number: %zu of %zu "
                    "values differ from the rule's, %zu not a number; made so without asking: %zu differ, %zu not a "
                    "number\n",
                    what, sum.sets, sum.hops, sum.made, sum.differ, sum.values, sum.nans, control.differ, control.nans);
        return sum.differ == 0 && sum.nans == 0 && control.nans != 0 && sum.made != 0;
    }

    void section_2() {
        std::printf("2. The rule as built. A design set with h Hop frames consumed, no frame of hop h gathered, is\n"
                    "   hop h's; one set later in hop h is hop h + 1's, and of several set before one hop begins the\n"
                    "   last alone is read. Step: that hop is the design's, whole. Fade: that hop is the fade from the\n"
                    "   hop before's design. Every value against what the designs' own stages write (the second\n"
                    "   header's, step and not spread, each design alone), in six splits a scenario; each cell is the\n"
                    "   values that differ before / within / after the hops that take another design up.\n\n");
        std::printf("  %-34s a b c d e f g h i j k l\n", "");
        bool ok = true;
        ok = rule_rows<pfir3<float, 2, 2, 64, 0>>("float 64, step, not spread") && ok;
        ok = rule_rows<pfir3<float, 2, 2, 64, 1>>("float 64, step, spread 1") && ok;
        ok = rule_rows<pfir3<float, 2, 2, 64, 48>>("float 64, step, spread 48") && ok;
        ok = rule_rows<pfir3<float, 2, 2, 64, 64>>("float 64, step, spread 64") && ok;
        ok = rule_rows<pfir3<float, 2, 2, 64, 0, change::fade>>("float 64, fade, not spread") && ok;
        ok = rule_rows<pfir3<float, 2, 2, 64, 1, change::fade>>("float 64, fade, spread 1") && ok;
        ok = rule_rows<pfir3<float, 2, 2, 64, 48, change::fade>>("float 64, fade, spread 48") && ok;
        ok = rule_rows<pfir3<float, 2, 2, 64, 64, change::fade>>("float 64, fade, spread 64") && ok;
        ok = rule_rows<pfir3<float, 2, 2, 256, 192>>("float 256, step, spread 192") && ok;
        ok = rule_rows<pfir3<float, 2, 2, 256, 0, change::fade>>("float 256, fade, not spread") && ok;
        ok = rule_rows<pfir3<float, 2, 2, 256, 192, change::fade>>("float 256, fade, spread 192") && ok;
        ok = rule_rows<pfir3<float, 2, 2, 480, 240, change::fade>>("float 480, fade, spread 240") && ok;
        ok = rule_rows<pfir3<double, 2, 2, 64, 48>>("double 64, step, spread 48") && ok;
        ok = rule_rows<pfir3<double, 2, 2, 64, 0, change::fade>>("double 64, fade, not spread") && ok;
        ok = rule_rows<pfir3<double, 2, 2, 64, 48, change::fade>>("double 64, fade, spread 48") && ok;
        std::printf("\n   The scenarios:\n");
        for (const scenario& s : scenarios(64)) {
            std::printf("     %s\n", s.what);
        }
        std::printf("\n");
        verdict(ok, "2: every value is the rule's, in every split: a design set inside a hop waits for the next "
                    "hop, and the last set before a hop begins is the one read");

        std::printf("   settled(state), asked in turn: at rest; the same design set again; another set 10 frames\n"
                    "   into a hop; 30 frames on; that hop out; one frame of the next; that hop out; another set with\n"
                    "   no frame gathered; another over it; the hop that began with it out. Then a design set 20\n"
                    "   frames into a hop, and a reset.\n\n");
        bool said = true;
        said = settled_rows<pfir3<float, 2, 2, 64, 0>>("step, not spread") && said;
        said = settled_rows<pfir3<float, 2, 2, 64, 48>>("step, spread 48") && said;
        said = settled_rows<pfir3<float, 2, 2, 64, 0, change::fade>>("fade, not spread") && said;
        said = settled_rows<pfir3<float, 2, 2, 64, 48, change::fade>>("fade, spread 48") && said;
        std::printf("\n");
        verdict(said, "2: settled() is false from set_design() of another design while a design the state holds may "
                      "still be read (step: until the hop in progress is out; fade: until the hop faded to it is "
                      "out), and a reset takes a waiting design up, from rest, nothing faded");

        std::printf("   A table made not a number the moment settled() says it is read no more: 6 random runs of 60\n"
                    "   hops a row (Hop 64, 2 by 2, float), a design set before one call in five, calls of no frame,\n"
                    "   of the rest of the hop and of 1 to 32 frames.\n\n");
        bool clean = true;
        clean = poison_rows<pfir3<float, 2, 2, 64, 0>>("step, not spread") && clean;
        clean = poison_rows<pfir3<float, 2, 2, 64, 1>>("step, spread 1") && clean;
        clean = poison_rows<pfir3<float, 2, 2, 64, 48>>("step, spread 48") && clean;
        clean = poison_rows<pfir3<float, 2, 2, 64, 64>>("step, spread 64") && clean;
        clean = poison_rows<pfir3<float, 2, 2, 64, 0, change::fade>>("fade, not spread") && clean;
        clean = poison_rows<pfir3<float, 2, 2, 64, 1, change::fade>>("fade, spread 1") && clean;
        clean = poison_rows<pfir3<float, 2, 2, 64, 48, change::fade>>("fade, spread 48") && clean;
        clean = poison_rows<pfir3<float, 2, 2, 64, 64, change::fade>>("fade, spread 64") && clean;
        std::printf("\n");
        verdict(clean, "2: no table is read once settled() is true: every value is the rule's and none is not a "
                       "number; made so without asking, values are not numbers");
    }


    // 3. A table written again in place.

    constexpr std::size_t k_rewrite_hop = 64;

    struct rewrite_data {
        static constexpr std::size_t hop = k_rewrite_hop;
        paths_t            a1 = {decaying(4 * hop, 74)}; // the checker's A, first values
        paths_t            a2 = {decaying(4 * hop, 76)}; // A's table written again
        paths_t            b  = {decaying(4 * hop, 75)}; // another table
        std::vector<float> x  = noise(9 * hop, 77);
    };

    struct hop_counts {
        std::array<std::size_t, 9> differ{}; ///< the values of each hop that are not the expected
        double                     worst = 0.0; ///< the largest difference
        double                     peak  = 0.0; ///< the expected output's peak
        std::size_t total() const {
            std::size_t sum = 0;
            for (const std::size_t d : differ) {
                sum += d;
            }
            return sum;
        }
    };

    hop_counts against(const std::vector<float>& got, const std::vector<float>& want, std::size_t hop) {
        hop_counts c;
        for (std::size_t k = 0; k < want.size() && k < got.size(); ++k) {
            if (!same_value(got[k], want[k])) {
                ++c.differ[std::min<std::size_t>(k / hop, 8)];
                c.worst = std::max(c.worst, static_cast<double>(std::fabs(got[k] - want[k])));
            }
            c.peak = std::max(c.peak, static_cast<double>(std::fabs(want[k])));
        }
        c.differ[8] += got.size() != want.size() ? 1000000u : 0u;
        return c;
    }

    void print_hops(const hop_counts& c) {
        for (const std::size_t d : c.differ) {
            std::printf(" %zu", d);
        }
        if (c.worst > 0.0) {
            std::printf("; the largest difference %.1f dB re the output's peak", 20.0 * std::log10(c.worst / c.peak));
        }
        std::printf("\n");
    }

    /// The checker's five cases (../check/rewrite.cpp), and a sixth: mono, four partitions, Hop
    /// 64, calls of 8. With `into` frames of hop 5 gathered:
    ///   1  A's table written again in place and A set again
    ///   2  B set, A written again and set again, no call between (the second README's finding 27)
    ///   3  A written again and set again, then B set, no call between
    ///   4  the same with a call of no frame between
    ///   5  B set, A written again and set again, then B set, no call between
    ///   6  B set with no frame of hop 5 gathered; `into` frames in, A's table written again in
    ///      place and nothing set (into 0: before the set)
    /// The expected output is the rule's over the tables' values as they are when each hop is
    /// made: hop h is of the design the configuration holds with h Hop frames consumed, read
    /// from its table as it is when the hop completes.
    template <typename Stage>
    hop_counts rewrite_case(int which, std::size_t into) {
        constexpr std::size_t hop = k_rewrite_hop;
        const rewrite_data    k;
        rig<Stage>            r(k.a1, 4);
        rig<Stage>            other(k.b, 4);
        rig<Stage>            fresh(k.a2, 4); // A's new values, to copy in place
        rig<alone_of<Stage>>  ref_a1(k.a1, 4), ref_a2(k.a2, 4), ref_b(k.b, 4);
        const std::vector<float> y_a1 = ref_a1.run(k.x, {8});
        const std::vector<float> y_a2 = ref_a2.run(k.x, {8});
        const std::vector<float> y_b  = ref_b.run(k.x, {8});
        const auto               design_a = r.stage.design();
        const auto               design_b = other.stage.design();
        const auto               rewrite  = [&]() { std::copy(fresh.table.begin(), fresh.table.end(), r.table.begin()); };
        const std::size_t        when     = 5 * hop + into;
        std::vector<float>       got;
        for (std::size_t at = 0; at < k.x.size(); at += 8) {
            if (which == 6 && at == 5 * hop) {
                if (into == 0) {
                    rewrite();
                }
                r.stage.set_design(design_b);
            }
            if (at == when) {
                switch (which) {
                    case 1:
                        rewrite();
                        r.stage.set_design(design_a);
                        break;
                    case 2:
                        r.stage.set_design(design_b);
                        rewrite();
                        r.stage.set_design(design_a);
                        break;
                    case 3:
                        rewrite();
                        r.stage.set_design(design_a);
                        r.stage.set_design(design_b);
                        break;
                    case 4: {
                        rewrite();
                        r.stage.set_design(design_a);
                        float none = 0.0f;
                        static_cast<void>(r.stage.run(r.st[0], r.ws[0], catenae::span<const float>(&none, std::size_t{0}),
                                                      catenae::span<float>(&none, std::size_t{0})));
                        r.stage.set_design(design_b);
                        break;
                    }
                    case 5:
                        r.stage.set_design(design_b);
                        rewrite();
                        r.stage.set_design(design_a);
                        r.stage.set_design(design_b);
                        break;
                    default:
                        if (into != 0) {
                            rewrite();
                        }
                        break;
                }
            }
            const std::vector<float> in(k.x.begin() + static_cast<std::ptrdiff_t>(at),
                                        k.x.begin() + static_cast<std::ptrdiff_t>(at + 8));
            const std::vector<float> out = r.run(in, {8});
            got.insert(got.end(), out.begin(), out.end());
        }
        // The rule: the hop that takes B up, if any; A's values are the new ones from hop 5 on.
        const bool        to_b  = which >= 3;
        const std::size_t first = which == 6 ? 5 : into == 0 ? 5 : 6; // the first hop of the last design set
        std::vector<float> want(k.x.size());
        for (std::size_t h = 0; h < 9; ++h) {
            for (std::size_t n = 0; n < hop; ++n) {
                const std::size_t i = h * hop + n;
                if (h < 5) {
                    want[i] = y_a1[i];
                }
                else if (!to_b || h < first) {
                    want[i] = y_a2[i];
                }
                else if (h == first && Stage::fades) {
                    want[i] = faded(y_a2[i], y_b[i], n, hop);
                }
                else {
                    want[i] = y_b[i];
                }
            }
        }
        return against(got, want, hop);
    }

    const char* case_name(int which) {
        return which == 1   ? "A written again in place and set again"
               : which == 2 ? "B set, A written again in place and set again, no call between (the second README's 27)"
               : which == 3 ? "A written again in place and set again, then B set, no call between"
               : which == 4 ? "A written again in place and set again, a call of no frame, then B set"
               : which == 5 ? "B set, A written again in place and set again, then B set, no call between"
                            : "B set with no frame of hop 5 gathered; later in the hop A written again in place, "
                              "nothing set";
    }

    struct worst_of {
        std::size_t values = 0;
        double      db     = -999.0;
        std::size_t rows   = 0;
        void take(const hop_counts& c) {
            if (c.total() != 0) {
                ++rows;
                values = std::max(values, c.total());
                db     = std::max(db, 20.0 * std::log10(c.worst / c.peak));
            }
        }
    };

    template <typename Stage>
    void rewrite_row(int which, std::size_t into, worst_of& spread, std::size_t& not_spread, std::size_t& outside) {
        const hop_counts c = rewrite_case<Stage>(which, into);
        std::printf("  case %d, %2zu frames in, Spread %2zu, %s: values of hops 0 to 8 that differ:", which, into,
                    Stage::spread, Stage::fades ? "fade" : "step");
        print_hops(c);
        if (Stage::spread == 0) {
            not_spread += c.total();
        }
        else {
            spread.take(c);
        }
        outside += c.total() - c.differ[5];
    }

    /// The second README's sequences (its section B), 40 frames into hop 5, against the rule:
    /// hop 5 is the design the state took up at its first frame, read from its table as it is
    /// when the hop completes; the hops after are the design the configuration that runs holds.
    struct sequence_counts {
        std::size_t hop5  = 0;
        std::size_t later = 0;
    };

    sequence_counts hop5_and_later(const std::vector<float>& got, const std::vector<float>& hop5,
                                   const std::vector<float>& later, std::size_t hop) {
        sequence_counts c;
        for (std::size_t n = 5 * hop; n < got.size() && n < later.size(); ++n) {
            if (n < 6 * hop) {
                c.hop5 += same_value(got[n], hop5[n]) ? 0u : 1u;
            }
            else {
                c.later += same_value(got[n], later[n]) ? 0u : 1u;
            }
        }
        c.later += got.size() != later.size() ? 1000000u : 0u;
        return c;
    }

    struct sequence_data {
        static constexpr std::size_t hop = k_rewrite_hop;
        paths_t            a = {decaying(4 * hop, 74)};
        paths_t            b = {decaying(2 * hop, 75)};
        paths_t            c = {decaying(4 * hop, 76)};
        std::vector<float> x = noise(10 * hop, 77);
        std::vector<float> head{x.begin(), x.begin() + 5 * hop + 40}; // 40 frames into hop 5
        std::vector<float> rest{x.begin() + 5 * hop + 40, x.end()};
    };

    /// The first sketch's FINDING (the second README's 27): a design of another table set, the
    /// first table written again with a new response and its design set again, no call between.
    template <typename Stage>
    sequence_counts finding() {
        const sequence_data  k;
        rig<Stage>           r(k.a, 4), other(k.b, 4), fresh(k.c, 4);
        rig<alone_of<Stage>> ref(k.c, 4);
        const std::vector<float> want = ref.run(k.x, {8});
        std::vector<float>       y    = r.run(k.head, {8});
        const auto               mine = r.stage.design();
        r.stage.set_design(other.stage.design());
        std::copy(fresh.table.begin(), fresh.table.end(), r.table.begin());
        r.stage.set_design(mine);
        const std::vector<float> more = r.run(k.rest, {8});
        y.insert(y.end(), more.begin(), more.end());
        return hop5_and_later(y, want, want, sequence_data::hop);
    }

#if SKETCH3_SERIAL != 0
    /// The byte of a stage where its serial's lowest byte lies: the first that a set_design() of
    /// the design it holds changes.
    template <typename Stage>
    std::size_t serial_offset(const Stage& stage) {
        Stage twin = stage;
        twin.set_design(stage.design());
        const auto* const a  = reinterpret_cast<const unsigned char*>(&stage);
        const auto* const b  = reinterpret_cast<const unsigned char*>(&twin);
        std::size_t       at = 0;
        while (at < sizeof(Stage) && a[at] == b[at]) {
            ++at;
        }
        return at;
    }

    template <typename Stage>
    void write_serial(Stage& stage, std::uint32_t value) {
        std::memcpy(reinterpret_cast<unsigned char*>(&stage) + serial_offset(stage), &value, sizeof value);
    }
#endif

    struct break_counts {
        sequence_counts copied;      ///< a stage copied, the copy and the original each set once
        sequence_counts constructed; ///< a stage constructed from another design, the state another's
        sequence_counts same_table;  ///< the same, its design over the first table written again in place
        sequence_counts chain;       ///< the FINDING through a chain's apply_design
        sequence_counts wrapped;     ///< the FINDING with the serial at 2^32 - 1 before the two sets
        sequence_counts all_round;   ///< the FINDING after 2^32 sets in all, the serial's bytes written
    };

    template <typename Stage>
    break_counts breaks() {
        constexpr std::size_t hop = sequence_data::hop;
        const sequence_data   k;
        break_counts          out;
        const std::vector<float> next8(k.rest.begin(), k.rest.begin() + 8);
        const std::vector<float> after8(k.rest.begin() + 8, k.rest.end());
        rig<alone_of<Stage>>     ref_a(k.a, 4), ref_c(k.c, 4);
        const std::vector<float> y_a = ref_a.run(k.x, {8});
        const std::vector<float> y_c = ref_c.run(k.x, {8});
        {
            // A stage copied after a set_design: the copy and the original are each set once more,
            // to other designs, and the state is run by one and then the other. Hop 5 was begun
            // with A, whose table stands; the copy, which runs hop 6's first frame, holds C.
            rig<Stage> a(k.a, 4), b(k.b, 4), c(k.c, 4), first(k.b, 4);
            a.stage.set_design(first.stage.design());
            a.stage.set_design(design_of<typename Stage::design_type>(a.taps, 4, a.table));
            std::vector<float> y    = a.run(k.head, {8});
            Stage              copy = a.stage;
            copy.set_design(c.stage.design());
            a.stage.set_design(b.stage.design());
            const std::vector<float> y1 = a.run(next8, {8});
            const std::vector<float> y2 = run_calls(copy, a.st[0], a.ws[0], after8, {8});
            y.insert(y.end(), y1.begin(), y1.end());
            y.insert(y.end(), y2.begin(), y2.end());
            out.copied = hop5_and_later(y, y_a, y_c, hop);
        }
        {
            // A stage constructed from a design, given a state another configuration reset and ran.
            rig<Stage>         a(k.a, 4), c(k.c, 4);
            std::vector<float> y = a.run(k.head, {8});
            const Stage        made(c.stage.design());
            const std::vector<float> y2 = run_calls(made, a.st[0], a.ws[0], k.rest, {8});
            y.insert(y.end(), y2.begin(), y2.end());
            out.constructed = hop5_and_later(y, y_a, y_c, hop);
        }
        {
            // The same, the new stage's design a view of the first stage's table, which was written
            // again in place once the first stage was no longer run: the same address, the same
            // counts (and, where there is a serial, 0 in both).
            rig<Stage>         a(k.a, 4), c(k.c, 4);
            std::vector<float> y = a.run(k.head, {8});
            std::copy(c.table.begin(), c.table.end(), a.table.begin());
            const Stage              made(a.stage.design());
            const std::vector<float> y2 = run_calls(made, a.st[0], a.ws[0], k.rest, {8});
            y.insert(y.end(), y2.begin(), y2.end());
            out.same_table = hop5_and_later(y, y_c, y_c, hop);
        }
        {
            // The FINDING through a chain: apply_design is the stage's set_design.
            rig<Stage> a(k.a, 4), b(k.b, 4), c(k.c, 4);
            auto       ch = catenae::chain(Stage(a.stage.design()));
            using chain_t = decltype(ch);
            std::vector<catenae::memory_of<chain_t>> memory(1);
            std::vector<catenae::complex<float>>     ring(ch.backing_sizes()[0]);
            ch.reset(memory[0].state, catenae::backing<Stage>(ring));
            std::vector<float> y;
            const auto         through = [&](const std::vector<float>& in) {
                for (std::size_t at = 0; at < in.size(); at += 8) {
                    const std::size_t  n = std::min<std::size_t>(8, in.size() - at);
                    std::vector<float> piece(ch.outputs_for(memory[0].state, n));
                    const std::size_t  wrote = ch.process(memory[0], catenae::span<const float>(in.data() + at, n),
                                                          catenae::span<float>(piece));
                    y.insert(y.end(), piece.begin(), piece.begin() + static_cast<std::ptrdiff_t>(wrote));
                }
            };
            through(k.head);
            catenae::apply_design<Stage>(ch, b.stage.design());
            std::copy(c.table.begin(), c.table.end(), a.table.begin());
            catenae::apply_design<Stage>(ch, a.stage.design());
            through(k.rest);
            out.chain = hop5_and_later(y, y_c, y_c, hop);
        }
#if SKETCH3_SERIAL != 0
        for (const bool all_round : {false, true}) {
            // The serial at its last value before the FINDING's two sets, which wrap it to 1; and
            // 2^32 sets in all between two calls, which bring it back to the value the state holds:
            // not looped, the serial's bytes written where the last set leaves it.
            rig<Stage> a(k.a, 4), b(k.b, 4), c(k.c, 4);
            write_serial(a.stage, 0xFFFFFFFFu);
            a.reset();
            std::vector<float> y    = a.run(k.head, {8});
            const auto         mine = a.stage.design();
            a.stage.set_design(b.stage.design());
            std::copy(c.table.begin(), c.table.end(), a.table.begin());
            a.stage.set_design(mine);
            const bool wrapped = a.stage.serial() == 1u;
            if (all_round) {
                write_serial(a.stage, 0xFFFFFFFFu); // where 2^32 - 2 more sets of `mine` leave it
            }
            const std::vector<float> y2 = a.run(k.rest, {8});
            y.insert(y.end(), y2.begin(), y2.end());
            (all_round ? out.all_round : out.wrapped) = hop5_and_later(y, y_c, y_c, hop);
            if (!wrapped) {
                out.wrapped.later += 1000000; // the serial did not wrap as unsigned arithmetic does
            }
        }
#endif
        return out;
    }

    template <typename Stage>
    std::size_t finding_row() {
        const sequence_counts c = finding<Stage>();
        std::printf("  Spread %2zu, %s: hop 5 %2zu, later %zu\n", Stage::spread, Stage::fades ? "fade" : "step", c.hop5,
                    c.later);
        return c.hop5 + c.later;
    }

    void section_3() {
        constexpr std::size_t hop = k_rewrite_hop;
        std::printf("3. A table written again in place, under SKETCH3_SERIAL %d (%s). Mono, four partitions, Hop %zu,\n"
                    "   calls of 8 frames; the event 40 frames into hop 5 and, again, with no frame of hop 5 gathered.\n"
                    "   Expected: the rule's hops (step or fade, a design set inside a hop waiting for the next) over\n"
                    "   each table's values as they are when the hop is made.\n\n",
                    SKETCH3_SERIAL,
                    SKETCH3_SERIAL == 0   ? "no serial: the configuration counts nothing"
                    : SKETCH3_SERIAL == 1 ? "a serial; the hop's sums made again where the configuration's view is one "
                                            "the hop reads"
                                          : "a serial; the hop's sums made again at any set_design() counted",
                    hop);
        worst_of    spread_in[7];
        std::size_t not_spread = 0;
        std::size_t outside    = 0;
        std::size_t at_first   = 0;
        for (int which = 1; which <= 6; ++which) {
            std::printf("Case %d: %s\n", which, case_name(which));
            for (const std::size_t into : {std::size_t{40}, std::size_t{0}}) {
                worst_of    w;
                std::size_t zero = 0;
                rewrite_row<pfir3<float, 1, 1, hop, 0>>(which, into, w, zero, outside);
                rewrite_row<pfir3<float, 1, 1, hop, 32>>(which, into, w, zero, outside);
                rewrite_row<pfir3<float, 1, 1, hop, 64>>(which, into, w, zero, outside);
                rewrite_row<pfir3<float, 1, 1, hop, 0, change::fade>>(which, into, w, zero, outside);
                rewrite_row<pfir3<float, 1, 1, hop, 1, change::fade>>(which, into, w, zero, outside);
                rewrite_row<pfir3<float, 1, 1, hop, 32, change::fade>>(which, into, w, zero, outside);
                rewrite_row<pfir3<float, 1, 1, hop, 63, change::fade>>(which, into, w, zero, outside);
                rewrite_row<pfir3<float, 1, 1, hop, 64, change::fade>>(which, into, w, zero, outside);
                not_spread += zero;
                if (into == 0) {
                    at_first += w.values + zero;
                }
                else {
                    spread_in[which] = w;
                }
            }
        }
        std::printf("\n   In sum, 40 frames into hop 5, the six rows that spread, a case a line: rows that differ,\n"
                    "   the most values of hop 5, the largest difference re the output's peak.\n");
        std::size_t rows_differ = 0;
        for (int which = 1; which <= 6; ++which) {
            const worst_of& w = spread_in[which];
            rows_differ += w.rows;
            if (w.rows != 0) {
                std::printf("     case %d: %zu of 6 rows, %zu values, %.1f dB\n", which, w.rows, w.values, w.db);
            }
            else {
                std::printf("     case %d: 0 of 6 rows\n", which);
            }
        }
        std::printf("   Not spread, both rows of every case: %zu values differ. With no frame of hop 5 gathered, every\n"
                    "   row of every case: %zu values differ. Outside hop 5, every row: %zu values differ.\n\n",
                    not_spread, at_first, outside);

        std::printf("   The first sketch's FINDING (the second README's 27): 40 frames into hop 5 a design of another\n"
                    "   table set, the first table written again and its design set again, no call between. Values\n"
                    "   that differ from the new values' stage, in hop 5 (of %zu) and after it.\n\n",
                    hop);
        std::size_t found = 0;
        found += finding_row<pfir3<float, 1, 1, hop, 0>>();
        found += finding_row<pfir3<float, 1, 1, hop, 1>>();
        found += finding_row<pfir3<float, 1, 1, hop, 32>>();
        found += finding_row<pfir3<float, 1, 1, hop, 63>>();
        found += finding_row<pfir3<float, 1, 1, hop, 64>>();
        found += finding_row<pfir3<float, 1, 1, hop, 0, change::fade>>();
        found += finding_row<pfir3<float, 1, 1, hop, 1, change::fade>>();
        found += finding_row<pfir3<float, 1, 1, hop, 32, change::fade>>();
        found += finding_row<pfir3<float, 1, 1, hop, 63, change::fade>>();
        found += finding_row<pfir3<float, 1, 1, hop, 64, change::fade>>();

        std::printf("\n   The second README's 28 and 29, spread over 32 frames, step: the same state, 40 frames into\n"
                    "   hop 5, then run by what each row says. Hop 5 against the design the state began it with, from\n"
                    "   its table as it stands; the hops after against the design of the configuration that runs.\n\n");
        const break_counts v   = breaks<pfir3<float, 1, 1, hop, 32>>();
        const auto         row = [](const char* what, const sequence_counts& a) {
            std::printf("  %-96s hop 5 %2zu, later %zu\n", what, a.hop5, a.later);
        };
        row("a copy of the stage; the copy and the original each set once; run by one, then the other", v.copied);
        row("a stage constructed from another design, the state another's", v.constructed);
        row("the same, its design a view of the first table, written again once the first stage is not run",
            v.same_table);
        row("the FINDING through a chain, by catenae::apply_design<Stage>(chain, design)", v.chain);
#if SKETCH3_SERIAL != 0
        row("the FINDING with the serial at 2^32 - 1: the two sets wrap it to 1", v.wrapped);
        row("the FINDING and 2^32 sets in all with no call between (the serial's bytes written)", v.all_round);
#else
        std::printf("  (the wrap at 2^32 and 2^32 sets between two calls: there is no serial)\n");
#endif
        std::printf("\n   In sum: the five checker's cases and case 6 differ in %zu rows that spread, 40 frames into the\n"
                    "   hop; the FINDING in %zu values over its ten rows; two configurations over one state in %zu.\n\n",
                    rows_differ, found, v.copied.hop5 + v.copied.later + v.constructed.hop5 + v.constructed.later);
        // What holds whatever the serial: a table written with no frame of a hop gathered is exact,
        // as is a stage that does not spread, and no hop but the one in progress is touched; two
        // configurations over one state are exact by the view alone.
        verdict(at_first == 0 && not_spread == 0 && outside == 0
                    && v.copied.hop5 + v.copied.later + v.constructed.hop5 + v.constructed.later == 0,
                "3: whatever the serial, a table written again with no frame of a hop gathered is exact, a stage "
                "that does not spread is exact, no hop but the one in progress differs, and two configurations "
                "over one state are exact");
    }


    // 4. The wait.

    struct heard {
        std::size_t frame;   ///< the first output frame that is not the old design's
        std::size_t written; ///< the frames consumed when the callback that wrote it returned
    };

    /// A design set `c` callbacks into hop 6 of a mono stage, Hop 512 in callbacks of 64.
    template <typename Stage>
    heard heard_at(std::size_t c) {
        constexpr std::size_t hop  = Stage::hop;
        constexpr std::size_t call = 64;
        const paths_t         a    = {decaying(4 * hop, 74)};
        const paths_t         b    = {decaying(4 * hop, 75)};
        const std::vector<float> x = noise(10 * hop, 78);
        rig<Stage>            r(a, 4), other(b, 4);
        rig<alone_of<Stage>>  ref(a, 4);
        const std::vector<float> old = ref.run(x, {call});
        const std::size_t        set = 6 * hop + c * call;
        heard                    h{x.size(), 0};
        std::vector<float>       got;
        for (std::size_t at = 0; at < x.size(); at += call) {
            if (at == set) {
                r.stage.set_design(other.stage.design());
            }
            const std::vector<float> in(x.begin() + static_cast<std::ptrdiff_t>(at),
                                        x.begin() + static_cast<std::ptrdiff_t>(at + call));
            const std::vector<float> out = r.run(in, {call});
            for (std::size_t n = 0; n < out.size() && h.frame == x.size(); ++n) {
                if (!same_value(out[n], old[got.size() + n])) {
                    h = heard{got.size() + n, at + call};
                }
            }
            got.insert(got.end(), out.begin(), out.end());
        }
        return h;
    }

    template <typename Second, typename Third>
    bool wait_rows(const char* what) {
        constexpr std::size_t hop = Third::hop;
        bool                  ok  = true;
        std::printf("  %s\n", what);
        std::printf("    callbacks into hop 6 | frames gathered | second: output frame, frames from the set to the "
                    "callback's return | third: the same | later by\n");
        for (std::size_t c = 0; c < hop / 64; ++c) {
            const heard       s   = heard_at<Second>(c);
            const heard       t   = heard_at<Third>(c);
            const std::size_t set = 6 * hop + c * 64;
            std::printf("    %20zu | %15zu | %27zu, %5zu | %10zu, %5zu | %zu\n", c, c * 64, s.frame, s.written - set,
                        t.frame, t.written - set, t.frame - s.frame);
            ok = ok && s.frame == 6 * hop && t.frame == (c == 0 ? 6 * hop : 7 * hop);
        }
        return ok;
    }

    void section_4() {
        std::printf("4. The wait. Mono, four partitions, Hop 512 in callbacks of 64 frames; a design set c callbacks\n"
                    "   into hop 6 (frames 3072 to 3583). The first output frame whose value is not the old design's,\n"
                    "   and the frames consumed from the set to the return of the callback that wrote it.\n\n");
        bool ok = true;
        ok = wait_rows<pfir2<float, 1, 1, 512, 0>, pfir3<float, 1, 1, 512, 0>>("step, not spread") && ok;
        ok = wait_rows<pfir2<float, 1, 1, 512, 448>, pfir3<float, 1, 1, 512, 448>>("step, spread 448") && ok;
        ok = wait_rows<pfir2<float, 1, 1, 512, 0, exchange::fade>, pfir3<float, 1, 1, 512, 0, change::fade>>(
                 "fade, not spread")
             && ok;
        ok = wait_rows<pfir2<float, 1, 1, 512, 448, exchange::fade>, pfir3<float, 1, 1, 512, 448, change::fade>>(
                 "fade, spread 448")
             && ok;
        std::printf("\n");
        verdict(ok, "4: the second header's first frame of the new design is hop 6's first wherever in the hop the "
                    "design is set; the third's is hop 6's first for a design set with no frame gathered and hop "
                    "7's first, Hop frames later, for one set inside the hop");
    }


    // 5. The bytes.

    template <std::size_t In, std::size_t Out, std::size_t Hop, std::size_t Spread>
    void bytes_row() {
        std::printf("  %zu by %zu, Hop %3zu, spread %3zu | second: stage %3zu, state step %6zu, fade %6zu | third: stage "
                    "%3zu, state step %6zu, fade %6zu\n",
                    In, Out, Hop, Spread, sizeof(pfir2<float, In, Out, Hop, Spread>),
                    sizeof(typename pfir2<float, In, Out, Hop, Spread>::state),
                    sizeof(typename pfir2<float, In, Out, Hop, Spread, exchange::fade>::state),
                    sizeof(pfir3<float, In, Out, Hop, Spread>), sizeof(typename pfir3<float, In, Out, Hop, Spread>::state),
                    sizeof(typename pfir3<float, In, Out, Hop, Spread, change::fade>::state));
    }

    void section_5() {
        std::printf("5. The bytes, by sizeof on this host, float, SKETCH3_SERIAL %d: the configuration and one state.\n\n",
                    SKETCH3_SERIAL);
        bytes_row<1, 1, 64, 0>();
        bytes_row<1, 1, 64, 48>();
        bytes_row<2, 2, 64, 0>();
        bytes_row<2, 2, 64, 48>();
        bytes_row<2, 2, 512, 0>();
        bytes_row<2, 2, 512, 448>();
        std::printf("\n   The design is %zu bytes at 1 by 1 and %zu at 2 by 2; the third state's latch %zu and %zu.\n\n",
                    sizeof(pfir3<float, 1, 1, 64>::design_type), sizeof(pfir3<float, 2, 2, 64>::design_type),
                    sizeof(sketch3::parts::latch<catenae::complex<float>, 1>),
                    sizeof(sketch3::parts::latch<catenae::complex<float>, 4>));
    }

} // namespace

int main(int argc, char** argv) {
    const int only = argc > 1 ? std::atoi(argv[1]) : 0;
    void (*const sections[])() = {section_1, section_2, section_3, section_4, section_5};
    for (int n = 1; n <= 5; ++n) {
        if (only == 0 || only == n) {
            sections[n - 1]();
        }
    }
    std::printf("%d FAIL\n", g_failures);
    return g_failures;
}
