// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir/second): what the revised partitioned convolution
// (partitioned_fir_sketch2.h) measures on the host, in eight sections; "measure2 N" (or its letter)
// runs section N and "measure2" all of them. Each section prints a small table and a PASS or FAIL
// line, some a FINDING line besides; the program returns the count of FAIL lines. README.md says
// what each section found. The first sketch's header is compiled in beside the revised one, so the
// revised stage is compared with the first bit for bit in one program.
//
//    1  A  the one order of the sum: the first header's bits
//    2  B  a serial in place of the latch by address, and how to break it
//    3  C  the share with no division where it runs; the proportional rule
//    4  D  the packed table, and the design's bytes
//    5  E  the fade inside the stage
//    6  F  a designer in the stage's own type
//    7  G  the zero-latency composition
//    8  H  housekeeping: sizes that saturate, the checked tables, the generic harness

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "catenae/fft_fir.h"
#include "catenae/fir.h"
#include "catenae/gain.h"
#include "catenae/mix.h"
#include "catenae/parallel.h"
#include "catenae/steady.h"
#include "catenae_test/harness.h"
#include "partitioned_fir_sketch.h"
#include "partitioned_fir_sketch2.h"

namespace {

    using sketch2::exchange;
    using sketch2::latch_by;

    template <typename S, std::size_t In, std::size_t Out, std::size_t Hop, std::size_t Spread = 0>
    using pfir1 = sketch::partitioned_fir<S, In, Out, Hop, sketch::variant<Spread>>;

    template <typename S, std::size_t In, std::size_t Out, std::size_t Hop, std::size_t Spread = 0,
              exchange X = exchange::step, latch_by L = latch_by::serial_and_view>
    using pfir2 = sketch2::partitioned_fir<S, In, Out, Hop, Spread, X, L>;

    int g_failures = 0;

    void verdict(bool ok, const char* what) {
        std::printf("%s: %s\n\n", ok ? "PASS" : "FAIL", what);
        if (!ok) {
            ++g_failures;
        }
    }


    // The signals, the first sketch's: the same on every host.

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

    /// Noise that falls about 3 dB an octave: white through three one-pole sections, summed.
    std::vector<float> pinkish(std::size_t n, std::uint32_t seed) {
        rng                g{seed};
        std::vector<float> v(n);
        double             b0 = 0.0;
        double             b1 = 0.0;
        double             b2 = 0.0;
        for (float& x : v) {
            const double w = static_cast<double>(g.uniform());
            b0             = 0.99765 * b0 + w * 0.0990460;
            b1             = 0.96300 * b1 + w * 0.2965164;
            b2             = 0.57000 * b2 + w * 1.0526913;
            x              = static_cast<float>(0.25 * (b0 + b1 + b2 + w * 0.1848));
        }
        return v;
    }

    template <typename T>
    std::vector<T> as(const std::vector<float>& v) {
        return std::vector<T>(v.begin(), v.end());
    }

    using paths_t = std::vector<std::vector<float>>; // path (i, o) at i * out + o

    /// The linear convolution, directly, at the frames asked: y_o[n] = sum over i and j of
    /// h_io[j] x_i[n - j], each product exact in long double and each sum compensated (Neumaier).
    std::vector<long double> direct_at(const std::vector<float>& x, std::size_t in, std::size_t out,
                                       const paths_t& paths, const std::vector<std::size_t>& frames) {
        const std::size_t                     total = x.size() / in;
        std::vector<std::vector<long double>> xs(in, std::vector<long double>(total));
        for (std::size_t n = 0; n < total; ++n) {
            for (std::size_t i = 0; i < in; ++i) {
                xs[i][n] = static_cast<long double>(x[n * in + i]);
            }
        }
        std::vector<long double> y(frames.size() * out);
        for (std::size_t o = 0; o < out; ++o) {
            for (std::size_t f = 0; f < frames.size(); ++f) {
                const std::size_t n   = frames[f];
                long double       sum = 0.0L;
                long double       c   = 0.0L;
                for (std::size_t i = 0; i < in; ++i) {
                    const std::vector<float>& h    = paths[i * out + o];
                    const std::size_t         most = std::min(h.size(), n + 1);
                    const long double* const  at   = xs[i].data() + n;
                    for (std::size_t j = 0; j < most; ++j) {
                        const long double v = static_cast<long double>(h[j]) * *(at - j);
                        const long double t = sum + v;
                        c += std::fabs(sum) >= std::fabs(v) ? (sum - t) + v : (v - t) + sum;
                        sum = t;
                    }
                }
                y[f * out + o] = sum + c;
            }
        }
        return y;
    }

    /// The same at every frame.
    std::vector<long double> direct(const std::vector<float>& x, std::size_t in, std::size_t out, const paths_t& paths,
                                    std::size_t frames) {
        std::vector<std::size_t> all(frames);
        for (std::size_t n = 0; n < frames; ++n) {
            all[n] = n;
        }
        return direct_at(x, in, out, paths, all);
    }

    /// The largest error of `y` against `ref` over the values `y` holds, re `ref`'s peak there, in dB.
    template <typename T>
    double worst_db(const std::vector<T>& y, const std::vector<long double>& ref) {
        long double peak = 0.0L;
        long double err  = 0.0L;
        for (std::size_t n = 0; n < y.size(); ++n) {
            peak = std::max(peak, std::fabs(ref[n]));
            err  = std::max(err, std::fabs(static_cast<long double>(y[n]) - ref[n]));
        }
        return err > 0.0L ? static_cast<double>(20.0L * std::log10(err / peak)) : -999.0;
    }

    template <typename T>
    bool same_bits(const std::vector<T>& a, const std::vector<T>& b) {
        return a.size() == b.size() && (a.empty() || std::memcmp(a.data(), b.data(), a.size() * sizeof(T)) == 0);
    }

    /// The values whose bits differ, over the shorter of the two, and the lengths' difference.
    template <typename T>
    std::size_t differing(const std::vector<T>& a, const std::vector<T>& b) {
        std::size_t count = a.size() > b.size() ? a.size() - b.size() : b.size() - a.size();
        for (std::size_t n = 0; n < std::min(a.size(), b.size()); ++n) {
            count += std::memcmp(&a[n], &b[n], sizeof(T)) != 0 ? 1u : 0u;
        }
        return count;
    }

    /// The representable values between a and b: 0 where their bits are the same, or both are zeros.
    template <typename T>
    std::uint64_t ulps_apart(T a, T b) {
        using fields = catenae::ieee_fields<T>;
        typename fields::bits ba{};
        typename fields::bits bb{};
        std::memcpy(&ba, &a, sizeof a);
        std::memcpy(&bb, &b, sizeof b);
        const auto place = [](typename fields::bits v) {
            const auto magnitude = static_cast<std::int64_t>(v & fields::magnitude);
            return (v & ~fields::magnitude) != 0 ? -magnitude : magnitude;
        };
        const std::int64_t d = place(ba) - place(bb);
        return static_cast<std::uint64_t>(d < 0 ? -d : d);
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

    double db(double v, double re) {
        return v > 0.0 && re > 0.0 ? 20.0 * std::log10(v / re) : -999.0;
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


    // The first sketch's stage with everything it needs (its measure.cpp's rig).

    template <typename Design>
    Design design1_of(const std::vector<std::vector<typename Design::value_type>>& taps, std::uint32_t most,
                      std::vector<typename Design::bin_type>& table) {
        typename Design::spec_type spec{};
        std::size_t                longest = 0;
        for (std::size_t path = 0; path < Design::paths; ++path) {
            spec.responses[path] = catenae::span<const typename Design::value_type>(taps[path].data(), taps[path].size());
            longest              = std::max(longest, taps[path].size());
        }
        spec.most_partitions = most != 0 ? most : static_cast<std::uint32_t>(Design::partitions_for(longest));
        table.assign(Design::table_size_for(longest), typename Design::bin_type{});
        std::vector<catenae::complex<double>> work(Design::workspace_size);
        const auto made = Design::from_spec(
            spec, table, catenae::span<catenae::complex<double>, Design::workspace_size>(work.data(), work.size()));
        if (!made) {
            std::printf("the first designer refused a design the program needs: %s\n",
                        catenae::status_words(made.error()));
            std::exit(2);
        }
        return *made;
    }

    template <typename Stage>
    struct rig1 {
        using T        = typename Stage::value_type;
        using design_t = typename Stage::design_type;

        std::vector<std::vector<T>>                taps;
        std::vector<typename Stage::bin_type>      table;
        Stage                                      stage;
        std::vector<typename Stage::backing_value> ring;
        std::vector<typename Stage::state>         st;
        std::vector<typename Stage::workspace>     ws;

        explicit rig1(const paths_t& paths, std::uint32_t most = 0)
        : taps(typed<T>(paths))
        , stage(design1_of<design_t>(taps, most, table))
        , st(1)
        , ws(1) {
            reset();
        }

        rig1(const rig1&)            = delete;
        rig1& operator=(const rig1&) = delete;

        void reset() {
            ring.assign(stage.backing_size(), typename Stage::backing_value{});
            std::memset(ring.data(), 0xA5, ring.size() * sizeof(ring[0]));
            stage.reset(st[0], ring);
        }

        std::vector<T> run(const std::vector<T>& in, const std::vector<std::size_t>& sizes) {
            return run_calls(stage, st[0], ws[0], in, sizes);
        }
    };


    // The revised stage with everything it needs.

    enum class by { own, in_double };

    template <typename Design>
    Design design2_of(const std::vector<std::vector<typename Design::value_type>>& taps, std::uint32_t most,
                      std::vector<typename Design::bin_type>& table, by how) {
        typename Design::spec_type             spec{};
        std::array<std::size_t, Design::paths> sizes{};
        for (std::size_t path = 0; path < Design::paths; ++path) {
            spec.responses[path] = catenae::span<const typename Design::value_type>(taps[path].data(), taps[path].size());
            sizes[path]          = taps[path].size();
        }
        spec.most_partitions = most;
        table.assign(Design::table_size_for(sizes), typename Design::bin_type{});
        catenae::expected<Design, catenae::status> made = catenae::unexpected(catenae::status::invalid_argument);
        if (how == by::own) {
            std::vector<typename Design::scratch_type> scratch(Design::scratch_size);
            made = Design::from_spec(
                spec, table,
                catenae::span<typename Design::scratch_type, Design::scratch_size>(scratch.data(), scratch.size()));
        }
        else {
            std::vector<catenae::complex<double>> work(Design::double_workspace_size);
            made = Design::from_spec_double(
                spec, table,
                catenae::span<catenae::complex<double>, Design::double_workspace_size>(work.data(), work.size()));
        }
        if (!made) {
            std::printf("the designer refused a design the program needs: %s\n", catenae::status_words(made.error()));
            std::exit(2);
        }
        return *made;
    }

    template <typename Stage>
    struct rig2 {
        using T        = typename Stage::value_type;
        using design_t = typename Stage::design_type;

        std::vector<std::vector<T>>                taps;
        std::vector<typename Stage::bin_type>      table;
        Stage                                      stage;
        std::vector<typename Stage::backing_value> ring;
        std::vector<typename Stage::state>         st;
        std::vector<typename Stage::workspace>     ws;

        /// The double designer unless told: its table is the first sketch's, bit for bit.
        explicit rig2(const paths_t& paths, std::uint32_t most = 0, by how = by::in_double)
        : taps(typed<T>(paths))
        , stage(design2_of<design_t>(taps, most, table, how))
        , st(1)
        , ws(1) {
            reset();
        }

        rig2(const rig2&)            = delete;
        rig2& operator=(const rig2&) = delete;

        void reset() {
            ring.assign(stage.backing_size(), typename Stage::backing_value{});
            std::memset(ring.data(), 0xA5, ring.size() * sizeof(ring[0])); // whatever it held
            std::memset(static_cast<void*>(st.data()), 0x5A, sizeof(typename Stage::state));
            stage.reset(st[0], ring);
        }

        std::vector<T> run(const std::vector<T>& in, const std::vector<std::size_t>& sizes) {
            return run_calls(stage, st[0], ws[0], in, sizes);
        }
    };


    paths_t paths_2x2(std::size_t hop) {
        return {decaying(5 * hop + 9, 31), decaying(3 * hop, 32), decaying(hop / 2, 33), decaying(7 * hop + 1, 34)};
    }

    /// The first sketch's section 1 matrix: 3 in by 2 out, a path of many partitions, one absent,
    /// one shorter than a hop, one not a multiple of the hop, one of exactly a hop and one of five.
    paths_t paths_3x2(std::size_t hop) {
        return {decaying(12 * hop + 17, 11), {},  decaying(hop / 2 - 3, 12),
                decaying(2 * hop + hop / 3, 13), decaying(hop, 14), decaying(5 * hop, 15)};
    }

    std::vector<std::vector<std::size_t>> splits_for(std::size_t hop) {
        std::vector<std::vector<std::size_t>> all = {{1}, {7}, {64}, {hop}, {hop + 1}, {3 * hop}};
        for (std::uint32_t seed = 41; seed < 45; ++seed) {
            rng                      g{seed};
            std::vector<std::size_t> sizes(400);
            for (std::size_t& s : sizes) {
                s = g.next() % (seed == 44 ? 9u : 2u * static_cast<std::uint32_t>(hop) + 1u); // 0 among them
            }
            all.push_back(sizes);
        }
        return all;
    }


    // A. The one order of the sum.

    /// The revised stage's output in one call and in every split, against the first header's in
    /// one call. @return the values and splits that differ.
    template <typename First, typename Second>
    std::size_t against_first(const char* what, const paths_t& paths, const std::vector<float>& x, std::size_t hop) {
        using T = typename First::value_type;
        rig1<First>          first(paths);
        rig2<Second>         second(paths);
        const std::vector<T> in     = as<T>(x);
        const std::size_t    frames = in.size() / First::inputs;
        const std::vector<T> want   = first.run(in, {frames});
        const std::vector<T> got    = second.run(in, {frames});
        std::size_t          wrong  = 0;
        const auto           splits = splits_for(hop);
        for (const std::vector<std::size_t>& sizes : splits) {
            second.reset();
            wrong += same_bits(second.run(in, sizes), want) ? 0u : 1u;
        }
        // The packed table against the first's: each path's partitions, bit for bit.
        const std::size_t bins    = hop + 1;
        const std::size_t longest = first.stage.design().longest_partitions();
        std::size_t       moved   = 0;
        std::size_t       held    = 0;
        for (std::size_t i = 0; i < First::inputs; ++i) {
            for (std::size_t o = 0; o < First::outputs; ++o) {
                for (std::size_t p = 0; p < second.stage.design().partitions(i, o); ++p) {
                    const auto* const a = first.stage.design().data() + ((i * First::outputs + o) * longest + p) * bins;
                    const auto* const b = second.stage.design().partition(i, o, p);
                    moved += std::memcmp(a, b, bins * sizeof(*a)) != 0 ? 1u : 0u;
                    ++held;
                }
            }
        }
        const std::size_t differ = differing(got, want);
        std::printf("  %-6s %4zu  %-36s %6zu values, %zu differ; %2zu of %zu splits differ; %zu of %zu partitions' "
                    "bins differ\n",
                    format_name(T{}), hop, what, want.size(), differ, wrong, splits.size(), moved, held);
        return differ + wrong + moved;
    }

    template <typename S, std::size_t Hop>
    std::size_t order_at() {
        const paths_t            paths  = paths_2x2(Hop);
        const std::size_t        frames = 20 * Hop + 37;
        const std::vector<float> x      = noise(frames * 2, 35);
        std::size_t              wrong  = 0;
        wrong += against_first<pfir1<S, 2, 2, Hop>, pfir2<S, 2, 2, Hop>>("on the completing call", paths, x, Hop);
        wrong += against_first<pfir1<S, 2, 2, Hop, Hop / 2>, pfir2<S, 2, 2, Hop, Hop / 2>>("spread over Hop/2", paths,
                                                                                           x, Hop);
        wrong += against_first<pfir1<S, 2, 2, Hop, Hop - 1>, pfir2<S, 2, 2, Hop, Hop - 1>>("spread over Hop - 1",
                                                                                           paths, x, Hop);
        wrong += against_first<pfir1<S, 2, 2, Hop>, pfir2<S, 2, 2, Hop, Hop>>("spread over Hop (first: not spread)",
                                                                              paths, x, Hop);
        wrong += against_first<pfir1<S, 2, 2, Hop>, pfir2<S, 2, 2, Hop, 0, exchange::fade>>(
            "fade, no design set", paths, x, Hop);
        wrong += against_first<pfir1<S, 2, 2, Hop, Hop / 2>, pfir2<S, 2, 2, Hop, Hop / 2, exchange::fade>>(
            "fade, spread over Hop/2, none set", paths, x, Hop);
        const paths_t            wide = paths_3x2(Hop);
        const std::vector<float> x3   = noise((24 * Hop + 13) * 3, 16);
        wrong += against_first<pfir1<S, 3, 2, Hop>, pfir2<S, 3, 2, Hop>>("3 by 2, section 1's matrix", wide, x3, Hop);
        wrong += against_first<pfir1<S, 3, 2, Hop, Hop / 2>, pfir2<S, 3, 2, Hop, Hop / 2>>(
            "3 by 2, spread over Hop/2", wide, x3, Hop);
        return wrong;
    }

    void section_a() {
        std::printf("A. One order of the sum (the first sketch's sum_order::older_first, first_term::overwrites,\n"
                    "   a ring of bins) and nothing else offered: the revised header against the first header,\n"
                    "   both compiled here, over the first sketch's section 3 case (2 by 2, paths of 5 Hop + 9,\n"
                    "   3 Hop, Hop/2 and 7 Hop + 1 taps, 20 Hop + 37 frames, in one call and in its ten splits)\n"
                    "   and section 1's 3 by 2. Each table is the double designer's.\n\n");
        std::size_t wrong = order_at<float, 64>();
        wrong += order_at<float, 256>();
        wrong += order_at<double, 64>();
        wrong += order_at<double, 256>();
        std::printf("\n");
        verdict(wrong == 0, "A: every value of the revised stage has the first header's bits in that variant, in "
                            "every split, spread or not, with the table packed");
    }


    // B. A serial in place of the latch by address.

    struct rewrite_counts {
        std::size_t hop5  = 0; ///< the values of hop 5 that differ from the new response's stage
        std::size_t later = 0; ///< those after it
    };

    template <typename T>
    rewrite_counts from_hop5(const std::vector<T>& got, const std::vector<T>& ref, std::size_t hop) {
        rewrite_counts c;
        for (std::size_t n = 5 * hop; n < std::min(got.size(), ref.size()); ++n) {
            (n < 6 * hop ? c.hop5 : c.later) += std::memcmp(&got[n], &ref[n], sizeof(T)) != 0 ? 1u : 0u;
        }
        c.later += got.size() > ref.size() ? got.size() - ref.size() : ref.size() - got.size();
        return c;
    }

    struct rewrite_case {
        static constexpr std::size_t hop = 64;
        paths_t                  a = {decaying(4 * hop, 74)};
        paths_t                  b = {decaying(2 * hop, 75)};
        paths_t                  c = {decaying(4 * hop, 76)};
        std::vector<float>       x = noise(10 * hop, 77);
        std::vector<float>       head{x.begin(), x.begin() + 5 * hop + 40}; // 40 frames into hop 5
        std::vector<float>       rest{x.begin() + 5 * hop + 40, x.end()};
    };

    /// The first sketch's FINDING: 40 frames into hop 5 a design of another table set, the first
    /// table rewritten with a new response and its design set again, no call between.
    template <template <typename> class Rig, typename Stage>
    rewrite_counts rewritten_in_place() {
        const rewrite_case k;
        Rig<Stage>         r(k.a, 4);
        Rig<Stage>         other(k.b, 4);
        Rig<Stage>         want(k.c, 4);
        const std::vector<float> ref  = want.run(k.x, {8});
        std::vector<float>       y    = r.run(k.head, {8});
        const auto               mine = r.stage.design();
        r.stage.set_design(other.stage.design());
        std::copy(want.table.begin(), want.table.end(), r.table.begin()); // the new response, in place
        r.stage.set_design(mine);
        const std::vector<float> more = r.run(k.rest, {8});
        y.insert(y.end(), more.begin(), more.end());
        return from_hop5(y, ref, rewrite_case::hop);
    }

    /// The byte of a stage where its serial's lowest byte lies: the first that a set_design() of
    /// the design it holds changes.
    template <typename Stage>
    std::size_t serial_offset(const Stage& stage) {
        Stage twin = stage;
        twin.set_design(stage.design());
        const auto* const a = reinterpret_cast<const unsigned char*>(&stage);
        const auto* const b = reinterpret_cast<const unsigned char*>(&twin);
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

    struct break_counts {
        rewrite_counts copied;      ///< a stage copied, the copy and the original each set once
        rewrite_counts constructed; ///< a stage constructed from another design, the state another's
        rewrite_counts same_table;  ///< the same, its design over the first table rewritten in place
        rewrite_counts chain;       ///< the FINDING through a chain's apply_design
        rewrite_counts wrapped;     ///< the FINDING with the serial at 2^32 - 1 before the two sets
        rewrite_counts all_round;   ///< the FINDING after 2^32 sets in all, the serial's bytes written
    };

    template <std::size_t Spread, latch_by Latch>
    break_counts breaks() {
        constexpr std::size_t hop = rewrite_case::hop;
        using stage_t             = pfir2<float, 1, 1, hop, Spread, exchange::step, Latch>;
        const rewrite_case k;
        break_counts       out;
        const std::vector<float> next8(k.rest.begin(), k.rest.begin() + 8);
        const std::vector<float> after8(k.rest.begin() + 8, k.rest.end());
        {
            // A stage copied after a set_design: the copy and the original are each set once more,
            // to other designs, and the state is run by one and then the other.
            rig2<stage_t> a(k.a, 4), b(k.b, 4), c(k.c, 4), ref(k.c, 4), first(k.b, 4);
            const std::vector<float> want = ref.run(k.x, {8});
            a.stage.set_design(first.stage.design());
            a.stage.set_design(design2_of<typename stage_t::design_type>(a.taps, 4, a.table, by::in_double));
            std::vector<float> y    = a.run(k.head, {8});
            stage_t            copy = a.stage;
            copy.set_design(c.stage.design());
            a.stage.set_design(b.stage.design());
            const std::vector<float> y1 = a.run(next8, {8}); // the state takes b up, 48 frames into hop 5
            const std::vector<float> y2 = run_calls(copy, a.st[0], a.ws[0], after8, {8});
            y.insert(y.end(), y1.begin(), y1.end());
            y.insert(y.end(), y2.begin(), y2.end());
            out.copied = from_hop5(y, want, hop);
        }
        {
            // A stage constructed from a design, given a state another configuration reset and ran.
            rig2<stage_t> a(k.a, 4), c(k.c, 4), ref(k.c, 4);
            const std::vector<float> want = ref.run(k.x, {8});
            std::vector<float>       y    = a.run(k.head, {8});
            const stage_t            made(c.stage.design());
            const std::vector<float> y2 = run_calls(made, a.st[0], a.ws[0], k.rest, {8});
            y.insert(y.end(), y2.begin(), y2.end());
            out.constructed = from_hop5(y, want, hop);
        }
        {
            // The same, the new stage's design a view of the first stage's table, which was
            // rewritten in place once the first stage was no longer run: the same address, the
            // same counts, and a serial of 0 in both.
            rig2<stage_t> a(k.a, 4), c(k.c, 4), ref(k.c, 4);
            const std::vector<float> want = ref.run(k.x, {8});
            std::vector<float>       y    = a.run(k.head, {8});
            std::copy(c.table.begin(), c.table.end(), a.table.begin());
            const stage_t            made(a.stage.design());
            const std::vector<float> y2 = run_calls(made, a.st[0], a.ws[0], k.rest, {8});
            y.insert(y.end(), y2.begin(), y2.end());
            out.same_table = from_hop5(y, want, hop);
        }
        {
            // The FINDING through a chain: apply_design is the stage's set_design.
            rig2<stage_t> a(k.a, 4), b(k.b, 4), c(k.c, 4), ref(k.c, 4);
            const std::vector<float> want = ref.run(k.x, {8});
            auto                     ch   = catenae::chain(stage_t(a.stage.design()));
            using chain_t                 = decltype(ch);
            std::vector<catenae::memory_of<chain_t>> memory(1);
            std::vector<catenae::complex<float>>     ring(ch.backing_sizes()[0]);
            ch.reset(memory[0].state, catenae::backing<stage_t>(ring));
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
            catenae::apply_design<stage_t>(ch, b.stage.design());
            std::copy(c.table.begin(), c.table.end(), a.table.begin());
            catenae::apply_design<stage_t>(ch, a.stage.design());
            through(k.rest);
            out.chain = from_hop5(y, want, hop);
        }
        for (const bool all_round : {false, true}) {
            // The serial at its last value before the FINDING's two sets, which wrap it to 1; and
            // 2^32 sets in all between two calls, which bring it back to the value the state holds:
            // not looped, the serial's bytes written where the last set leaves it.
            rig2<stage_t> a(k.a, 4), b(k.b, 4), c(k.c, 4), ref(k.c, 4);
            const std::vector<float> want = ref.run(k.x, {8});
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
            (all_round ? out.all_round : out.wrapped) = from_hop5(y, want, hop);
            if (!wrapped) {
                out.wrapped.later += 1000000; // the serial did not wrap as unsigned arithmetic does
            }
        }
        return out;
    }

    template <std::size_t P>
    struct design_with_generation { // the revised design and a generation the caller writes
        const void*                  table;
        std::array<std::uint32_t, P> counts;
        std::uint32_t                most;
        std::uint32_t                longest;
        std::uint32_t                generation;
    };

    void section_b() {
        constexpr std::size_t hop = rewrite_case::hop;
        std::printf("B. A serial in place of the latch by address. set_design() counts in the configuration; a\n"
                    "   state latches the count, and the design's view beside it; a call that finds another\n"
                    "   discards the spread partial sums and makes again the terms due.\n\n"
                    "   The first sketch's FINDING: mono, 4 partitions, Hop 64, calls of 8; 40 frames into hop 5\n"
                    "   a design of another table set, the first table rewritten with a new response and its\n"
                    "   design set again, no call between. Values that differ from the new response's stage,\n"
                    "   in hop 5 (of 64) and after it.\n\n");
        std::printf("  spread   first header   serial and view   serial only   fade, serial and view\n");
        const rewrite_counts f1 = rewritten_in_place<rig1, pfir1<float, 1, 1, hop, 1>>();
        const rewrite_counts f2 = rewritten_in_place<rig1, pfir1<float, 1, 1, hop, hop / 2>>();
        const rewrite_counts f3 = rewritten_in_place<rig1, pfir1<float, 1, 1, hop, hop - 1>>();
        const rewrite_counts s0 = rewritten_in_place<rig2, pfir2<float, 1, 1, hop, 0>>();
        const rewrite_counts s1 = rewritten_in_place<rig2, pfir2<float, 1, 1, hop, 1>>();
        const rewrite_counts s2 = rewritten_in_place<rig2, pfir2<float, 1, 1, hop, hop / 2>>();
        const rewrite_counts s3 = rewritten_in_place<rig2, pfir2<float, 1, 1, hop, hop - 1>>();
        const rewrite_counts s4 = rewritten_in_place<rig2, pfir2<float, 1, 1, hop, hop>>();
        const rewrite_counts d0 = rewritten_in_place<rig2, pfir2<float, 1, 1, hop, 0, exchange::fade>>();
        const rewrite_counts d1 = rewritten_in_place<rig2, pfir2<float, 1, 1, hop, 1, exchange::fade>>();
        const rewrite_counts d2 = rewritten_in_place<rig2, pfir2<float, 1, 1, hop, hop / 2, exchange::fade>>();
        const rewrite_counts d3 = rewritten_in_place<rig2, pfir2<float, 1, 1, hop, hop - 1, exchange::fade>>();
        const rewrite_counts d4 = rewritten_in_place<rig2, pfir2<float, 1, 1, hop, hop, exchange::fade>>();
        const rewrite_counts o1 =
            rewritten_in_place<rig2, pfir2<float, 1, 1, hop, 1, exchange::step, latch_by::serial_only>>();
        const rewrite_counts o2 =
            rewritten_in_place<rig2, pfir2<float, 1, 1, hop, hop / 2, exchange::step, latch_by::serial_only>>();
        const rewrite_counts o3 =
            rewritten_in_place<rig2, pfir2<float, 1, 1, hop, hop - 1, exchange::step, latch_by::serial_only>>();
        std::printf("  %6d   %12s   %6zu, %6zu   %11s   %12zu, %6zu\n", 0, "(no sums)", s0.hop5, s0.later,
                    "(no latch)", d0.hop5, d0.later);
        std::printf("  %6d   %6zu, %4zu   %6zu, %6zu   %5zu, %4zu   %12zu, %6zu\n", 1, f1.hop5, f1.later, s1.hop5,
                    s1.later, o1.hop5, o1.later, d1.hop5, d1.later);
        std::printf("  %6zu   %6zu, %4zu   %6zu, %6zu   %5zu, %4zu   %12zu, %6zu\n", hop / 2, f2.hop5, f2.later, s2.hop5,
                    s2.later, o2.hop5, o2.later, d2.hop5, d2.later);
        std::printf("  %6zu   %6zu, %4zu   %6zu, %6zu   %5zu, %4zu   %12zu, %6zu\n", hop - 1, f3.hop5, f3.later, s3.hop5,
                    s3.later, o3.hop5, o3.later, d3.hop5, d3.later);
        std::printf("  %6zu   %12s   %6zu, %6zu   %11s   %12zu, %6zu\n", hop, "(refused)", s4.hop5, s4.later, "", d4.hop5,
                    d4.later);
        const bool exact = s0.hop5 + s0.later + s1.hop5 + s1.later + s2.hop5 + s2.later + s3.hop5 + s3.later + s4.hop5
                               + s4.later + o1.hop5 + o1.later + o2.hop5 + o2.later + o3.hop5 + o3.later + d0.hop5
                               + d0.later + d1.hop5 + d1.later + d2.hop5 + d2.later + d3.hop5 + d3.later + d4.hop5
                               + d4.later
                           == 0;
        const bool first_seen = f1.hop5 != 0 && f2.hop5 != 0 && f3.hop5 != 0;

        std::printf("\n   Breaking it, spread over 32 frames: the same state, 40 frames into hop 5, then run by\n"
                    "   what each row says; against the stage of the design the last configuration holds.\n\n");
        std::printf("  %-94s serial and view   serial only\n", "");
        const break_counts v = breaks<32, latch_by::serial_and_view>();
        const break_counts s = breaks<32, latch_by::serial_only>();
        const auto row = [](const char* what, const rewrite_counts& a, const rewrite_counts& b) {
            std::printf("  %-94s %6zu, %6zu   %5zu, %4zu\n", what, a.hop5, a.later, b.hop5, b.later);
        };
        row("a copy of the stage; the copy and the original each set once; run by one, then the other", v.copied,
            s.copied);
        row("a stage constructed from another design (serial 0), the state another's (serial 0)", v.constructed,
            s.constructed);
        row("the same, its design a view of the first table, rewritten once the first stage is not run", v.same_table,
            s.same_table);
        row("the FINDING through a chain, by catenae::apply_design<Stage>(chain, design)", v.chain, s.chain);
        row("the FINDING with the serial at 2^32 - 1: the two sets wrap it to 1", v.wrapped, s.wrapped);
        row("the FINDING and 2^32 sets in all with no call between (the serial's bytes written)", v.all_round,
            s.all_round);
        const bool view_holds = v.copied.hop5 + v.copied.later + v.constructed.hop5 + v.constructed.later + v.chain.hop5
                                    + v.chain.later + v.wrapped.hop5 + v.wrapped.later + s.chain.hop5 + s.chain.later
                                    + s.wrapped.hop5 + s.wrapped.later
                                == 0;
        const bool alone_breaks = s.copied.hop5 != 0 && s.constructed.hop5 != 0;
        const bool unseen       = v.same_table.hop5 != 0 && v.all_round.hop5 != 0;
        std::printf("\n   What it costs, by sizeof on this host: the configuration %zu B where its design is %zu "
                    "(1 by 1) and %zu where\n   it is %zu (2 by 2); the spread state's latch %zu B (1 by 1) and %zu "
                    "(2 by 2); a compare of the serial and\n   of In x Out + 1 words a call. A generation the caller "
                    "writes in the design, in the serial's place: a design\n   of %zu B where it is %zu (1 by 1) and "
                    "%zu where it is %zu (2 by 2), the configuration its design alone.\n\n",
                    sizeof(pfir2<float, 1, 1, hop, 32>), sizeof(pfir2<float, 1, 1, hop, 32>::design_type),
                    sizeof(pfir2<float, 2, 2, hop, 32>), sizeof(pfir2<float, 2, 2, hop, 32>::design_type),
                    sizeof(sketch2::parts::latch<catenae::complex<float>, 1>),
                    sizeof(sketch2::parts::latch<catenae::complex<float>, 4>), sizeof(design_with_generation<1>),
                    sizeof(pfir2<float, 1, 1, hop>::design_type), sizeof(design_with_generation<4>),
                    sizeof(pfir2<float, 2, 2, hop>::design_type));
        verdict(exact && first_seen && view_holds && alone_breaks,
                "B: a table written again in place and set again with no call between is exact, spread over 1, "
                "Hop/2, Hop - 1 and Hop frames; the serial with the view survives a copied stage, a constructed "
                "stage, a chain and the wrap; the serial alone does not survive two configurations");
        std::printf("%s: B: neither latch sees a second configuration whose serial and view are the first's over a "
                    "table rewritten between them (%zu values of one hop), nor 2^32 sets between two calls (%zu)\n\n",
                    unseen ? "FINDING" : "NOT SEEN", v.same_table.hop5, v.all_round.hop5);
    }


    // C. The share.

    /// The first sketch's count, in 64 bits.
    std::uint32_t share_reference(std::uint64_t terms, std::uint64_t count, std::uint64_t spread) {
        return static_cast<std::uint32_t>(count >= spread ? terms
                                                          : std::min(terms, (terms * count + spread - 1) / spread));
    }

    struct share_tally {
        std::uint64_t checked = 0;
        std::uint64_t closed  = 0; ///< where the closed form is another count
        std::uint64_t stepped = 0; ///< where the stepped form is
    };

    /// Every count below `counts` for every T to `most_terms`, at one Spread.
    template <std::uint32_t Spread>
    void share_exhaust(share_tally& t, std::uint32_t most_terms, std::uint32_t counts) {
        for (std::uint32_t terms = 0; terms <= most_terms; ++terms) {
            const sketch2::share s     = sketch2::share_of<Spread>(terms);
            sketch2::share_steps steps = sketch2::share_steps_start<Spread>();
            for (std::uint32_t count = 0; count < counts; ++count) {
                const std::uint32_t want = share_reference(terms, count, Spread);
                sketch2::share_step_to<Spread>(steps, terms, count);
                t.closed += sketch2::share_due<Spread>(s, terms, count) != want ? 1u : 0u;
                t.stepped += steps.due != want ? 1u : 0u;
                ++t.checked;
            }
        }
    }

    template <std::size_t... I>
    void share_exhaust_all(share_tally& t, std::uint32_t most_terms, std::uint32_t counts, std::index_sequence<I...>) {
        using entry       = void (*)(share_tally&, std::uint32_t, std::uint32_t);
        const entry all[] = {&share_exhaust<static_cast<std::uint32_t>(I + 1)>...}; // a fold of 512 passes Clang's nesting
        for (const entry each : all) {
            each(t, most_terms, counts);
        }
    }

    /// Beyond: a Spread to 32,768, T to 2^31 - 1 and any count below the largest hop for the
    /// closed form; T to 2^20, stepped through every count, for the stepped.
    template <std::uint32_t Spread>
    void share_sample(share_tally& t, std::uint32_t seed) {
        rng g{seed};
        for (std::uint32_t n = 0; n < 1000000; ++n) {
            const std::uint32_t terms = g.next() & 0x7FFFFFFFu;
            const std::uint32_t count = g.next() % 32768u;
            t.closed += sketch2::share_due<Spread>(sketch2::share_of<Spread>(terms), terms, count)
                                != share_reference(terms, count, Spread)
                            ? 1u
                            : 0u;
            ++t.checked;
        }
        for (std::uint32_t n = 0; n < 40; ++n) {
            const std::uint32_t  terms = n < 2 ? (n == 0 ? 0x7FFFFFFFu : 0x7FFFFFFEu) >> (n == 0 ? 0u : 11u)
                                               : g.next() & 0xFFFFFu;
            sketch2::share_steps steps = sketch2::share_steps_start<Spread>();
            const std::uint32_t  upto  = n == 0 ? 3u : Spread + 3u; // T = 2^31 - 1 steps its whole T in one frame
            for (std::uint32_t count = 0; count < upto && count < 32768u; ++count) {
                sketch2::share_step_to<Spread>(steps, terms, count);
                t.stepped += steps.due != share_reference(terms, count, Spread) ? 1u : 0u;
                ++t.checked;
            }
        }
    }

    /// Where the spread work falls: the older terms summed on each call of 64 frames of one hop.
    template <std::size_t Spread>
    bool share_row() {
        constexpr std::size_t hop = 256;
        using stage_t             = pfir2<float, 2, 2, hop, Spread>;
        rig2<stage_t>            r(paths_2x2(hop));
        const std::vector<float> x      = noise(64 * 2, 36);
        std::size_t              before = 0;
        std::printf("  %6zu  %5u ", Spread, r.stage.older_terms());
        bool ok = true;
        for (std::size_t call = 1; call <= 4; ++call) {
            std::vector<float> out(stage_t::outputs_for(r.st[0], 64) * 2);
            static_cast<void>(r.stage.run(r.st[0], r.ws[0], x, out));
            if (call < 4) {
                const std::size_t done = r.st[0].spread.at.done;
                ok = ok && done == r.stage.terms_due(call * 64)
                     && done == share_reference(r.stage.older_terms(), call * 64, Spread);
                std::printf("  %9zu", done - before);
                before = done;
            }
            else {
                std::printf("  %9zu + %zu\n", r.stage.older_terms() - before,
                            r.stage.design().terms() - r.stage.older_terms());
            }
        }
        return ok;
    }

    void section_c() {
        std::printf("C. The share with no division where it runs: the older terms due once `count` frames of the\n"
                    "   hop are gathered, min(T, ceil(T count / Spread)). The closed form is whole count +\n"
                    "   (part count + Spread - 1) / Spread in 32 bits, whole and part T / Spread and T %% Spread,\n"
                    "   made where a design is taken up, the divisions by Spread, a constant of the type. The\n"
                    "   stepped form adds T a frame and subtracts Spread a term. Against the first sketch's\n"
                    "   count in 64 bits.\n\n");
        share_tally all;
        share_exhaust_all(all, 3000, 512, std::make_index_sequence<512>{});
        std::printf("  every Spread 1 to 512, T 0 to 3,000, count 0 to 511: %llu triples; the closed form differs in "
                    "%llu, the stepped in %llu\n",
                    static_cast<unsigned long long>(all.checked), static_cast<unsigned long long>(all.closed),
                    static_cast<unsigned long long>(all.stepped));
        share_tally far;
        share_sample<513>(far, 301);
        share_sample<1000>(far, 302);
        share_sample<1023>(far, 303);
        share_sample<1024>(far, 304);
        share_sample<4095>(far, 305);
        share_sample<4096>(far, 306);
        share_sample<12345>(far, 307);
        share_sample<16384>(far, 308);
        share_sample<32767>(far, 309);
        share_sample<32768>(far, 310);
        std::printf("  ten Spreads from 513 to 32,768, T to 2^31 - 1, count to 32,767, sampled: %llu triples; the "
                    "closed form differs in %llu, the stepped in %llu\n",
                    static_cast<unsigned long long>(far.checked), static_cast<unsigned long long>(far.closed),
                    static_cast<unsigned long long>(far.stepped));

        std::printf("\n   Where the work falls, the first sketch's section 3 example: 2 by 2, Hop 256 in calls of 64,\n"
                    "   14 older terms and 4 of partition 0; the terms each call sums. Spread 256 is the\n"
                    "   proportional rule, T count / Hop rounded up, which no one chooses a number for.\n\n");
        std::printf("  spread  older     call 1     call 2     call 3     call 4 (older + partition 0)\n");
        bool ok = share_row<64>();
        ok      = share_row<128>() && ok;
        ok      = share_row<192>() && ok;
        ok      = share_row<255>() && ok;
        ok      = share_row<256>() && ok;

        std::printf("\n   The proportional rule's completing call, by the callback: the older terms it holds, of T,\n"
                    "   beside partition 0's terms and the transforms (T - ceil(T (Hop - call) / Hop)).\n\n");
        std::printf("    Hop      T   call 16   call 32   call 64  call 128  call 256\n");
        const struct {
            std::uint32_t hop;
            std::uint32_t terms;
        } rows[] = {{256, 14}, {256, 372}, {512, 748}, {128, 2996}, {512, 1496}};
        for (const auto& r : rows) {
            std::printf("  %5u  %5u", r.hop, r.terms);
            for (const std::uint32_t call : {16u, 32u, 64u, 128u, 256u}) {
                if (call < r.hop) {
                    std::printf("  %8u", r.terms - share_reference(r.terms, r.hop - call, r.hop));
                }
                else {
                    std::printf("  %8u", r.terms);
                }
            }
            std::printf("\n");
        }
        std::printf("\n");
        verdict(all.closed + all.stepped + far.closed + far.stepped == 0 && ok,
                "C: the closed form in 32 bits and the stepped form give the first sketch's count at every triple "
                "tried; the stage's shares are terms_due(count); the proportional rule leaves the completing call "
                "the last callback's share of the older terms");
    }


    // D. The packed table.

    template <std::size_t P>
    struct design_with_offsets { // the revised design with each path's place held
        const void*                  table;
        std::array<std::uint32_t, P> counts;
        std::array<std::uint32_t, P> offsets;
        std::uint32_t                most;
        std::uint32_t                longest;
    };

    template <std::size_t P>
    struct stage_with_offsets {
        design_with_offsets<P> design;
        std::uint32_t          serial;
    };

    template <std::size_t In, std::size_t Out>
    void bytes_row(const char* note) {
        using stage_t = pfir2<float, In, Out, 64>;
        std::printf("  %2zu by %-3zu  %3zu paths   %5zu B  %5zu B     %5zu B  %5zu B   %s\n", In, Out, In * Out,
                    sizeof(typename stage_t::design_type), sizeof(stage_t), sizeof(design_with_offsets<In * Out>),
                    sizeof(stage_with_offsets<In * Out>), note);
    }

    template <typename S, std::size_t In, std::size_t Out, std::size_t Hop>
    void saved_row(const char* what, const std::array<std::size_t, In * Out>& taps) {
        using design_t = sketch2::partitioned_fir_design<S, In, Out, Hop>;
        typename design_t::counts_type counts{};
        for (std::size_t path = 0; path < In * Out; ++path) {
            counts[path] = static_cast<std::uint32_t>(design_t::partitions_for(taps[path]));
        }
        const std::size_t bin      = sizeof(typename design_t::bin_type);
        const std::size_t packed   = design_t::table_size(counts) * bin;
        const std::size_t unpacked = design_t::unpacked_table_size(counts) * bin;
        std::printf("  %-58s %11zu B  %11zu B  %10zu B\n", what, unpacked, packed, unpacked - packed);
    }

    void section_d() {
        std::printf("D. The packed table: each path's partitions contiguous and ascending, the paths in the order\n"
                    "   a hop's sum reads them, output after output and an output's inputs ascending; the table\n"
                    "   the sum of the counts times Hop + 1 bins. A path's place is the counts ahead of it, which\n"
                    "   the sum accumulates as it walks the paths, an addition a path: the design holds none.\n"
                    "   Section A compares its bits and the output's with the first layout's.\n\n");
        // The bits again, where the layouts differ most: one long path and short ones.
        constexpr std::size_t    hop    = 64;
        const paths_t            paths  = paths_3x2(hop);
        const std::size_t        frames = 24 * hop + 13;
        const std::vector<float> x      = noise(frames * 3, 16);
        rig1<pfir1<float, 3, 2, hop>> first(paths);
        rig2<pfir2<float, 3, 2, hop>> second(paths);
        const std::size_t differ = differing(second.run(x, {50}), first.run(x, {50}));
        std::printf("  3 by 2, Hop 64, paths of 13, 0, 1, 3, 1 and 5 partitions: the first table %zu bins, the packed "
                    "%zu;\n  the place of each path in the packed table, in partitions:",
                    first.stage.design().table().size(), second.stage.design().table().size());
        for (std::size_t o = 0; o < 2; ++o) {
            for (std::size_t i = 0; i < 3; ++i) {
                std::printf(" (%zu, %zu) %zu", i, o, second.stage.design().offset(i, o));
            }
        }
        std::printf("; %zu output values differ\n\n", differ);

        std::printf("   The design's and the stage's bytes, the offsets accumulated as the sum walks (as built) or\n"
                    "   held in the design, against a configuration's 512:\n\n");
        std::printf("                          design    stage      design    stage\n");
        std::printf("                          accumulated          held in the design\n");
        bytes_row<1, 1>("");
        bytes_row<2, 2>("");
        bytes_row<4, 4>("");
        bytes_row<7, 7>("");
        bytes_row<1, 61>("the most paths with the offsets held");
        bytes_row<1, 62>("");
        bytes_row<8, 8>("");
        bytes_row<11, 11>("the largest square as built");
        bytes_row<1, 122>("the most paths as built");
        bytes_row<1, 123>("");
        const bool sizes = sizeof(pfir2<float, 1, 122, 64>) <= 512 && sizeof(pfir2<float, 1, 123, 64>) > 512
                           && sizeof(stage_with_offsets<61>) <= 512 && sizeof(stage_with_offsets<62>) > 512
                           && sizeof(pfir2<float, 11, 11, 64>) <= 512 && sizeof(stage_with_offsets<49>) <= 512
                           && sizeof(stage_with_offsets<64>) > 512;

        std::printf("\n   The table's bytes, the first layout (In Out P_longest (Hop + 1) bins) and packed:\n\n");
        std::printf("  %-58s %13s  %13s  %12s\n", "", "first", "packed", "saved");
        saved_row<float, 1, 1, 128>("2 s at 48 kHz, one path, float, Hop 128", {96000});
        saved_row<float, 1, 1, 512>("2 s, one path, float, Hop 512", {96000});
        saved_row<float, 2, 2, 512>("2 s, true stereo, float, Hop 512", {96000, 96000, 96000, 96000});
        saved_row<double, 2, 2, 512>("10 s, true stereo, double, Hop 512", {480000, 480000, 480000, 480000});
        saved_row<float, 2, 2, 512>("2 s direct, 0.2 s cross paths, float, Hop 512", {96000, 9600, 9600, 96000});
        saved_row<float, 2, 2, 128>("2 s direct, 0.2 s cross paths, float, Hop 128", {96000, 9600, 9600, 96000});
        saved_row<float, 2, 2, 512>("2 s direct, no cross path, float, Hop 512", {96000, 0, 0, 96000});
        saved_row<float, 3, 2, 64>("section 1's 3 by 2 (13, 0, 1, 3, 1, 5 partitions), Hop 64",
                                   {12 * 64 + 17, 0, 64 / 2 - 3, 2 * 64 + 64 / 3, 64, 5 * 64});
        saved_row<float, 4, 4, 512>("4 by 4, 2 s on the diagonal, 0.2 s elsewhere, float, Hop 512",
                                    {96000, 9600, 9600, 9600, 9600, 96000, 9600, 9600, 9600, 9600, 96000, 9600, 9600,
                                     9600, 9600, 96000});
        std::printf("\n");
        verdict(differ == 0 && sizes,
                "D: the packed table gives the first layout's output bits; the design holds no offsets, and "
                "the stage fits 512 bytes to 122 paths on this host, 61 with the offsets held");
    }


    // E. The fade.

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

    struct fade_tally {
        std::size_t before = 0; ///< values that differ before the first hop a design is exchanged in
        std::size_t within = 0; ///< in the hops an exchange is made in
        std::size_t after  = 0; ///< elsewhere after
        std::size_t hops   = 0; ///< the hops an exchange was made in
        std::size_t total() const {
            return before + within + after;
        }
    };

    /// 2 by 2: three designs, each state's ring bound for 10.
    std::vector<paths_t> three_designs(std::size_t hop) {
        return {{decaying(3 * hop + 5, 61), decaying(hop, 62), {}, decaying(2 * hop, 63)},
                {decaying(hop / 2, 64), {}, decaying(9 * hop + 3, 65), decaying(6 * hop, 66)},
                {decaying(2 * hop + 7, 67), decaying(4 * hop, 68), decaying(hop, 69), {}}};
    }

    /// A stage given the designs at the frames `sets` name, in calls of `sizes`, against what the
    /// three designs' own stages wrote: before, within and after the hops an exchange is made in.
    template <typename Stage>
    fade_tally exchange_run(const std::vector<set_at>& sets, const std::vector<std::size_t>& sizes, by how) {
        constexpr std::size_t hop = Stage::hop;
        using T                   = typename Stage::value_type;
        using ref_t               = pfir2<typename std::conditional<std::is_same<T, float>::value, float, double>::type,
                                          2, 2, hop>;
        const std::vector<paths_t> designs = three_designs(hop);
        const std::size_t          frames  = 30 * hop;
        const std::vector<T>       x       = as<T>(noise(frames * 2, 67));
        std::vector<std::vector<T>> y;
        for (const paths_t& d : designs) {
            rig2<ref_t> ref(d, 10, how);
            y.push_back(ref.run(x, {50}));
        }
        rig2<Stage> held1(designs[1], 10, how);
        rig2<Stage> held2(designs[2], 10, how);
        rig2<Stage> a(designs[0], 10, how);
        const typename Stage::design_type all[3] = {a.stage.design(), held1.stage.design(), held2.stage.design()};
        std::vector<T> got;
        std::size_t    at = 0;
        for (const set_at& s : sets) {
            const std::vector<T> piece(x.begin() + static_cast<std::ptrdiff_t>(at * 2),
                                       x.begin() + static_cast<std::ptrdiff_t>(s.frame * 2));
            const std::vector<T> out = a.run(piece, sizes);
            got.insert(got.end(), out.begin(), out.end());
            a.stage.set_design(all[s.design]);
            at = s.frame;
        }
        const std::vector<T> rest(x.begin() + static_cast<std::ptrdiff_t>(at * 2), x.end());
        const std::vector<T> out = a.run(rest, sizes);
        got.insert(got.end(), out.begin(), out.end());

        fade_tally  t;
        std::size_t from = 0;
        std::size_t next = 0;
        bool        seen = false;
        for (std::size_t h = 0; (h + 1) * hop * 2 <= got.size(); ++h) {
            std::size_t to = from;
            while (next < sets.size() && sets[next].frame / hop <= h) {
                to = sets[next++].design;
            }
            const bool exchanged = to != from;
            t.hops += exchanged ? 1u : 0u;
            for (std::size_t n = 0; n < hop; ++n) {
                for (std::size_t ch = 0; ch < 2; ++ch) {
                    const std::size_t k    = (h * hop + n) * 2 + ch;
                    const T           want = !exchanged       ? y[from][k]
                                             : Stage::fades   ? faded(y[from][k], y[to][k], n, hop)
                                                              : y[to][k];
                    const bool        bad  = std::memcmp(&got[k], &want, sizeof(T)) != 0;
                    (exchanged ? t.within : seen ? t.after : t.before) += bad ? 1u : 0u;
                }
            }
            seen = seen || exchanged;
            from = to;
        }
        t.after += got.size() != y[0].size() ? 1000000u : 0u;
        return t;
    }

    struct scenario {
        const char*         what;
        std::vector<set_at> sets;
        std::size_t         hops; ///< the hops an exchange is made in
    };

    /// Hop 64: hop 10 is frames 640 to 703.
    std::vector<scenario> scenarios(std::size_t hop) {
        const std::size_t h10 = 10 * hop;
        return {
            {"one design, set 60/64 of the way into hop 10", {{h10 + hop - hop / 16, 1}}, 1},
            {"a second design set before the faded hop completes", {{h10 + hop / 2, 1}, {h10 + hop - 1, 2}}, 1},
            {"a design set with one frame of the hop to come", {{h10 + hop - 1, 1}}, 1},
            {"a design set with no frame of the hop gathered", {{h10, 1}}, 1},
            {"a second set at the faded hop's end: two faded hops", {{h10 + hop / 2, 1}, {h10 + hop, 2}}, 2},
            {"a second set in the hop after: two faded hops", {{h10 + hop / 2, 1}, {h10 + hop + hop / 2, 2}}, 2},
            {"the same design set again", {{h10 + hop / 2, 0}}, 0},
            {"a design set, then the first again in the same hop", {{h10 + hop / 4, 1}, {h10 + hop / 2, 0}}, 0},
            {"a design set twice in the same hop", {{h10 + hop / 4, 1}, {h10 + hop / 2, 1}}, 1},
            {"three designs in three hops, and back", {{h10 + 1, 1}, {h10 + hop + 2, 2}, {h10 + 2 * hop + 3, 0}}, 3},
        };
    }

    template <typename Stage>
    bool fade_rows(const char* what, by how = by::in_double) {
        constexpr std::size_t hop = Stage::hop;
        const std::vector<std::vector<std::size_t>> splits = {{50}, {1}, {7}, {hop}, {3 * hop}, {hop - 1, 0, 2}};
        std::printf("  %-44s", what);
        bool ok = true;
        for (const scenario& s : scenarios(hop)) {
            fade_tally sum;
            for (const std::vector<std::size_t>& sizes : splits) {
                const fade_tally t = exchange_run<Stage>(s.sets, sizes, how);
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

    /// settled(), through one exchange; and a reset during a fade.
    template <typename Stage>
    bool settled_and_reset(const char* what) {
        constexpr std::size_t hop = Stage::hop;
        using T                   = typename Stage::value_type;
        const std::vector<paths_t> designs = three_designs(hop);
        const std::vector<T>       x       = as<T>(noise(12 * hop * 2, 68));
        rig2<Stage>                a(designs[0], 10);
        rig2<Stage>                b(designs[1], 10);
        rig2<pfir2<float, 2, 2, hop>> ref(designs[1], 10);
        const auto piece = [&](std::size_t from, std::size_t to) {
            return std::vector<T>(x.begin() + static_cast<std::ptrdiff_t>(from * 2),
                                  x.begin() + static_cast<std::ptrdiff_t>(to * 2));
        };
        static_cast<void>(a.run(piece(0, 2 * hop + 10), {50}));
        const bool s0 = a.stage.settled(a.st[0]);
        a.stage.set_design(a.stage.design()); // the same design again
        const bool s1 = a.stage.settled(a.st[0]);
        a.stage.set_design(b.stage.design());
        const bool s2 = a.stage.settled(a.st[0]);
        static_cast<void>(a.run(piece(2 * hop + 10, 2 * hop + 40), {7}));
        const bool s3 = a.stage.settled(a.st[0]);
        static_cast<void>(a.run(piece(2 * hop + 40, 3 * hop), {7})); // the faded hop is out
        const bool s4 = a.stage.settled(a.st[0]);
        // A reset during a fade: another design set, part of the hop gathered, then the reset.
        a.stage.set_design(a.taps.empty() ? b.stage.design()
                                          : design2_of<typename Stage::design_type>(a.taps, 10, a.table, by::in_double));
        static_cast<void>(a.run(piece(3 * hop, 3 * hop + 20), {7}));
        const bool s5 = a.stage.settled(a.st[0]);
        a.stage.set_design(b.stage.design());
        a.reset();
        const bool           s6   = a.stage.settled(a.st[0]);
        const std::vector<T> got  = a.run(x, {50});
        const std::vector<T> want = ref.run(x, {50});
        std::printf("  %-28s settled: at rest %d, the same design set %d, another set %d, 30 frames on %d, the "
                    "faded hop out %d, the first set again %d, reset %d; after the reset %zu of %zu values differ "
                    "from the new design's stage\n",
                    what, s0, s1, s2, s3, s4, s5, s6, differing(got, want), want.size());
        const bool fades = Stage::fades;
        return s0 && s1 && s2 == !fades && s3 == !fades && s4 && s5 == !fades && s6 && same_bits(got, want);
    }

    /// The design the work example fades to.
    paths_t paths_next(std::size_t hop) {
        return {decaying(3 * hop, 81), decaying(7 * hop + 5, 82), decaying(2 * hop, 83), decaying(hop, 84)};
    }

    struct fade_terms {
        std::size_t old_older = 0; ///< the old design's older terms
        std::size_t old_zero  = 0; ///< its partition 0's
        std::size_t new_older = 0; ///< the new design's
        std::size_t new_zero  = 0;
    };

    /// The work example's counts of terms, from the designs.
    fade_terms fade_terms_of() {
        constexpr std::size_t hop = 256;
        using stage_t             = pfir2<float, 2, 2, hop>;
        rig2<stage_t> a(paths_2x2(hop), 8);
        rig2<stage_t> b(paths_next(hop), 8);
        return {a.stage.older_terms(), a.stage.design().terms() - a.stage.older_terms(), b.stage.older_terms(),
                b.stage.design().terms() - b.stage.older_terms()};
    }

    /// The terms each call of 64 frames sums, Hop 256, a design set after `after` calls.
    template <std::size_t Spread>
    std::size_t fade_work(std::size_t after) {
        constexpr std::size_t hop = 256;
        using stage_t             = pfir2<float, 2, 2, hop, Spread, exchange::fade>;
        rig2<stage_t>            r(paths_2x2(hop), 8);
        rig2<stage_t>            other(paths_next(hop), 8);
        const std::vector<float> x     = noise(64 * 2, 36);
        const std::uint32_t      t_old = r.stage.older_terms();
        const std::uint32_t      t_new = other.stage.older_terms();
        const std::size_t        zero_old = r.stage.design().terms() - t_old;
        const std::size_t        zero_new = other.stage.design().terms() - t_new;
        std::size_t              worst    = 0;
        std::printf("  %6zu  after call %zu ", Spread, after);
        for (std::size_t call = 1; call <= 4; ++call) {
            const std::size_t done_old = r.st[0].spread.at.done;
            const std::size_t done_new = r.st[0].fade.active != 0 ? r.st[0].fade.at.done : 0u;
            std::vector<float> out(stage_t::outputs_for(r.st[0], 64) * 2);
            static_cast<void>(r.stage.run(r.st[0], r.ws[0], x, out));
            const bool   fading = after < call;
            std::size_t  made_old = 0;
            std::size_t  made_new = 0;
            if (call < 4) {
                made_old = r.st[0].spread.at.done - done_old;
                made_new = fading ? r.st[0].fade.at.done - done_new : 0u;
                std::printf("  %3zu + %-3zu", made_old, made_new);
            }
            else {
                made_old = t_old - done_old + zero_old;
                made_new = fading ? t_new - done_new + zero_new : 0u;
                std::printf("  %3zu + %-3zu (%zu + %zu older)\n", made_old, made_new, t_old - done_old,
                            fading ? t_new - done_new : 0u);
            }
            worst = std::max(worst, made_old + made_new);
            if (call == after) {
                r.stage.set_design(other.stage.design());
            }
        }
        return worst;
    }

    struct pair_stats {
        double mid_linear = 0.0; ///< the linear fade's middle quarter, dB re the mean of the two outputs' powers there
        double mid_equal  = 0.0; ///< the equal-power fade's
    };

    /// The first sketch's finding 9 measured again, with the stage's weights: two responses under
    /// noise falling 3 dB an octave, an exchange at each hop boundary once both tails are full.
    pair_stats fade_statistics(const char* what, const std::vector<float>& h_old, const std::vector<float>& h_new,
                               bool* stage_exact) {
        constexpr std::size_t hop = 256;
        using stage_t             = pfir2<float, 1, 1, hop>;
        const std::size_t taps    = h_old.size();
        const std::size_t frames  = 4 * 48000 / hop * hop;
        rig2<stage_t>            was(paths_t{h_old});
        rig2<stage_t>            now(paths_t{h_new});
        const std::vector<float> x  = pinkish(frames, 73);
        const std::vector<float> yo = was.run(x, {frames});
        const std::vector<float> yn = now.run(x, {frames});
        const std::size_t        from = (taps / hop + 2) * hop; // both tails full
        double so = 0.0, sn = 0.0, inc = 0.0, inc_max = 0.0;
        for (std::size_t n = from; n < frames; ++n) {
            so += static_cast<double>(yo[n]) * static_cast<double>(yo[n]);
            sn += static_cast<double>(yn[n]) * static_cast<double>(yn[n]);
            const double d = static_cast<double>(yo[n]) - static_cast<double>(yo[n - 1]);
            inc += d * d;
            inc_max = std::max(inc_max, std::fabs(d));
        }
        const double count   = static_cast<double>(frames - from);
        const double rms_old = std::sqrt(so / count);
        const double rms_new = std::sqrt(sn / count);
        const double rms_inc = std::sqrt(inc / count);

        struct fade_sum {
            double      inc = 0.0, inc_max = 0.0, mid = 0.0;
            std::size_t incs = 0, mids = 0;
            double      before = 0.0;
            void        frame(double z, bool middle) {
                const double i = z - before;
                inc += i * i;
                inc_max = std::max(inc_max, std::fabs(i));
                ++incs;
                before = z;
                if (middle) {
                    mid += z * z;
                    ++mids;
                }
            }
        };
        fade_sum      linear;
        fade_sum      equal;
        double        step = 0.0, step_max = 0.0, seam = 0.0, seam_max = 0.0, mid_old = 0.0, mid_new = 0.0;
        std::size_t   seams = 0, mids = 0;
        std::size_t   last_differs = 0;
        std::uint64_t last_ulps    = 0;
        std::size_t   two_inexact  = 0; // old (1 - w) + old w that is not old, over the old output alone
        std::size_t   two_tried    = 0;
        const double  quarter      = 1.5707963267948966;
        for (std::size_t n0 = from; n0 + hop < frames; n0 += hop) {
            const double d = static_cast<double>(yn[n0]) - static_cast<double>(yo[n0]);
            const double j = static_cast<double>(yn[n0]) - static_cast<double>(yo[n0 - 1]);
            step += d * d;
            step_max = std::max(step_max, std::fabs(d));
            seam += j * j;
            seam_max = std::max(seam_max, std::fabs(j));
            ++seams;
            linear.before = static_cast<double>(yo[n0 - 1]);
            equal.before  = static_cast<double>(yo[n0 - 1]);
            for (std::size_t n = 0; n <= hop; ++n) { // the faded hop, and the first frame after it
                const bool   middle = n >= 3 * hop / 8 && n < 5 * hop / 8;
                const float  o      = yo[n0 + n];
                const float  w      = yn[n0 + n];
                if (n < hop) {
                    const double angle = quarter * static_cast<double>(n + 1) / static_cast<double>(hop);
                    linear.frame(static_cast<double>(faded(o, w, n, hop)), middle);
                    equal.frame(std::cos(angle) * static_cast<double>(o) + std::sin(angle) * static_cast<double>(w),
                                middle);
                    const float wt  = static_cast<float>(n + 1) / static_cast<float>(hop);
                    const float two = o * (1.0f - wt) + o * wt;
                    two_inexact += std::memcmp(&two, &o, 4) != 0 ? 1u : 0u;
                    ++two_tried;
                }
                else {
                    linear.frame(static_cast<double>(w), false);
                    equal.frame(static_cast<double>(w), false);
                }
                if (middle) {
                    mid_old += static_cast<double>(o) * static_cast<double>(o);
                    mid_new += static_cast<double>(w) * static_cast<double>(w);
                    ++mids;
                }
            }
            const float last = faded(yo[n0 + hop - 1], yn[n0 + hop - 1], hop - 1, hop);
            if (std::memcmp(&last, &yn[n0 + hop - 1], 4) != 0) {
                ++last_differs;
                last_ulps = std::max(last_ulps, ulps_apart(last, yn[n0 + hop - 1]));
            }
        }
        // The stage itself: a design set at every hop boundary, the two in turn, so every hop from
        // `from` on is a fade, to the new and back.
        using fade_t = pfir2<float, 1, 1, hop, 0, exchange::fade>;
        rig2<fade_t> f(paths_t{h_old});
        rig2<fade_t> g(paths_t{h_new});
        std::size_t  wrong = 0;
        {
            const std::vector<float> head(x.begin(), x.begin() + static_cast<std::ptrdiff_t>(from));
            static_cast<void>(f.run(head, {from}));
            const auto first  = f.stage.design();
            const auto second = g.stage.design();
            bool       to_new = true;
            for (std::size_t n0 = from; n0 + hop <= frames; n0 += hop) {
                f.stage.set_design(to_new ? second : first);
                const std::vector<float> in(x.begin() + static_cast<std::ptrdiff_t>(n0),
                                            x.begin() + static_cast<std::ptrdiff_t>(n0 + hop));
                const std::vector<float> out = f.run(in, {64});
                const std::vector<float>& a  = to_new ? yo : yn;
                const std::vector<float>& b  = to_new ? yn : yo;
                for (std::size_t n = 0; n < hop; ++n) {
                    const float want = faded(a[n0 + n], b[n0 + n], n, hop);
                    wrong += out.size() != hop || std::memcmp(&out[n], &want, 4) != 0 ? 1u : 0u;
                }
                to_new = !to_new;
            }
        }
        *stage_exact = *stage_exact && wrong == 0;

        const double mean_mid = std::sqrt(0.5 * (mid_old + mid_new) / static_cast<double>(mids));
        const double lin_mid  = std::sqrt(linear.mid / static_cast<double>(linear.mids));
        const double eq_mid   = std::sqrt(equal.mid / static_cast<double>(equal.mids));
        std::printf("   %s: %zu taps, %zu exchanges, dB re the old output's RMS\n", what, taps, seams);
        std::printf("     the new output's RMS                                       %7.2f dB\n", db(rms_new, rms_old));
        std::printf("     the old output's change from one frame to the next         %7.2f dB RMS, %7.2f dB at most\n",
                    db(rms_inc, rms_old), db(inc_max, rms_old));
        std::printf("     step: the new output less the old at the first frame       %7.2f dB RMS, %7.2f dB at most\n",
                    db(std::sqrt(step / static_cast<double>(seams)), rms_old), db(step_max, rms_old));
        std::printf("     step: the change across the seam                           %7.2f dB RMS, %7.2f dB at most\n",
                    db(std::sqrt(seam / static_cast<double>(seams)), rms_old), db(seam_max, rms_old));
        std::printf("     linear fade: a frame's change over the faded hop           %7.2f dB RMS, %7.2f dB at most\n",
                    db(std::sqrt(linear.inc / static_cast<double>(linear.incs)), rms_old), db(linear.inc_max, rms_old));
        std::printf("     equal-power fade: a frame's change over the faded hop      %7.2f dB RMS, %7.2f dB at most\n",
                    db(std::sqrt(equal.inc / static_cast<double>(equal.incs)), rms_old), db(equal.inc_max, rms_old));
        std::printf("     the hop's middle quarter, re the mean of the two outputs' powers there: linear %6.2f dB, "
                    "equal-power %6.2f dB\n",
                    db(lin_mid, mean_mid), db(eq_mid, mean_mid));
        std::printf("     the same re the old output there %6.2f and %6.2f dB, re the new %6.2f and %6.2f dB\n",
                    db(lin_mid, std::sqrt(mid_old / static_cast<double>(mids))),
                    db(eq_mid, std::sqrt(mid_old / static_cast<double>(mids))),
                    db(lin_mid, std::sqrt(mid_new / static_cast<double>(mids))),
                    db(eq_mid, std::sqrt(mid_new / static_cast<double>(mids))));
        std::printf("     the stage, a design set at every hop boundary: %zu of %zu faded values differ from the "
                    "formula over the two stages' outputs\n",
                    wrong, (frames - from) / hop * hop);
        std::printf("     the faded hop's last frame, weight 1: %zu of %zu are not the new output's bits, by %llu "
                    "ulp at most; as old (1 - w) + new w, a\n     fade of the old output to itself is not the old "
                    "output in %zu of %zu values\n\n",
                    last_differs, seams, static_cast<unsigned long long>(last_ulps), two_inexact, two_tried);
        return pair_stats{db(lin_mid, mean_mid), db(eq_mid, mean_mid)};
    }

    void section_e() {
        std::printf("E. The fade, inside the stage: exchange::fade writes the hop that completes after a design is\n"
                    "   set as old[n] + (new[n] - old[n]) (n + 1) / Hop, old the sum of the design that made the\n"
                    "   last completed hop over the same ring, new the newest design's; from the hop after, the\n"
                    "   new design alone. The state keeps the old design's view and its serial.\n\n"
                    "   Exactness, 2 by 2, three designs (of 4, 1, 0, 2; 1, 0, 10, 6; and 3, 4, 1, 0 partitions),\n"
                    "   each ring bound for 10, 30 hops of noise, in calls of 50, 1, 7, Hop, 3 Hop and of\n"
                    "   Hop - 1, 0 and 2 frames: values that differ before / within / after the hops a design is\n"
                    "   exchanged in. Before and after, against the bits of the stage that ran that design from\n"
                    "   its reset; within, against the formula over those two stages' values (step: against the\n"
                    "   new design's stage). The ten scenarios, in the columns' order:\n\n");
        for (const scenario& s : scenarios(64)) {
            std::printf("     %s\n", s.what);
        }
        std::printf("\n");
        bool ok = fade_rows<pfir2<float, 2, 2, 64, 0, exchange::step>>("float, step");
        ok      = fade_rows<pfir2<float, 2, 2, 64, 32, exchange::step>>("float, step, spread over 32") && ok;
        ok      = fade_rows<pfir2<float, 2, 2, 64, 0, exchange::fade>>("float, fade") && ok;
        ok      = fade_rows<pfir2<float, 2, 2, 64, 1, exchange::fade>>("float, fade, spread over 1") && ok;
        ok      = fade_rows<pfir2<float, 2, 2, 64, 32, exchange::fade>>("float, fade, spread over 32") && ok;
        ok      = fade_rows<pfir2<float, 2, 2, 64, 63, exchange::fade>>("float, fade, spread over 63") && ok;
        ok      = fade_rows<pfir2<float, 2, 2, 64, 64, exchange::fade>>("float, fade, spread over 64 (the hop)") && ok;
        ok      = fade_rows<pfir2<double, 2, 2, 64, 0, exchange::fade>>("double, fade") && ok;
        ok      = fade_rows<pfir2<double, 2, 2, 64, 32, exchange::fade>>("double, fade, spread over 32") && ok;
        ok      = fade_rows<pfir2<double, 2, 2, 64, 64, exchange::fade>>("double, fade, spread over 64") && ok;
        ok      = fade_rows<pfir2<float, 2, 2, 256, 0, exchange::fade>>("float, fade, Hop 256") && ok;
        ok      = fade_rows<pfir2<float, 2, 2, 256, 192, exchange::fade>>("float, fade, Hop 256, spread over 192") && ok;
        ok      = fade_rows<pfir2<float, 2, 2, 480, 0, exchange::fade>>("float, fade, Hop 480") && ok;
        ok      = fade_rows<pfir2<double, 2, 2, 480, 240, exchange::fade>>("double, fade, Hop 480, spread over 240") && ok;
        ok      = fade_rows<pfir2<float, 2, 2, 64, 32, exchange::fade>>("float, fade, spread 32, own-type tables",
                                                                         by::own)
                  && ok;

        std::printf("\n   settled(state), and a reset during a fade (Hop 64, calls of 7):\n\n");
        ok = settled_and_reset<pfir2<float, 2, 2, 64, 0, exchange::fade>>("fade") && ok;
        ok = settled_and_reset<pfir2<float, 2, 2, 64, 32, exchange::fade>>("fade, spread over 32") && ok;
        ok = settled_and_reset<pfir2<float, 2, 2, 64, 0, exchange::step>>("step") && ok;
        ok = settled_and_reset<pfir2<float, 2, 2, 64, 32, exchange::step>>("step, spread over 32") && ok;

        std::printf("\n   The fade's bytes, by sizeof, float at Hop 512 (2 by 2) and Hop 64 (2 by 2):\n\n");
        std::printf("  %-28s   state, Hop 512   state, Hop 64   configuration\n", "");
        const auto sizes = [](const char* what, std::size_t a, std::size_t b, std::size_t c) {
            std::printf("  %-28s   %12zu B   %11zu B   %11zu B\n", what, a, b, c);
        };
        sizes("step", sizeof(pfir2<float, 2, 2, 512>::state), sizeof(pfir2<float, 2, 2, 64>::state),
              sizeof(pfir2<float, 2, 2, 64>));
        sizes("fade", sizeof(pfir2<float, 2, 2, 512, 0, exchange::fade>::state),
              sizeof(pfir2<float, 2, 2, 64, 0, exchange::fade>::state), sizeof(pfir2<float, 2, 2, 64, 0, exchange::fade>));
        sizes("step, spread", sizeof(pfir2<float, 2, 2, 512, 256>::state), sizeof(pfir2<float, 2, 2, 64, 32>::state),
              sizeof(pfir2<float, 2, 2, 64, 32>));
        sizes("fade, spread", sizeof(pfir2<float, 2, 2, 512, 256, exchange::fade>::state),
              sizeof(pfir2<float, 2, 2, 64, 32, exchange::fade>::state),
              sizeof(pfir2<float, 2, 2, 64, 32, exchange::fade>));

        const fade_terms  ft             = fade_terms_of();
        const std::size_t unspread_plain = ft.old_older + ft.old_zero;
        const std::size_t unspread_fade  = unspread_plain + ft.new_older + ft.new_zero;
        std::printf("\n   Fade with Spread: 2 by 2, Hop 256 in calls of 64; the old design %zu older terms and %zu of\n"
                    "   partition 0, the new one %zu and %zu, set after the call named. The terms each call sums,\n"
                    "   old + new; the fourth call also makes 2 forward and 4 inverse transforms and the fade.\n"
                    "   Not spread, the fourth call sums %zu + %zu.\n\n",
                    ft.old_older, ft.old_zero, ft.new_older, ft.new_zero, unspread_plain,
                    ft.new_older + ft.new_zero);
        std::printf("  spread  set            call 1     call 2     call 3     call 4\n");
        std::size_t worst = 0;
        for (const std::size_t after : {std::size_t{1}, std::size_t{2}, std::size_t{3}}) {
            worst = std::max(worst, fade_work<128>(after));
        }
        std::size_t worst192 = 0;
        for (const std::size_t after : {std::size_t{1}, std::size_t{2}, std::size_t{3}}) {
            worst192 = std::max(worst192, fade_work<192>(after));
        }
        std::size_t worst256 = 0;
        for (const std::size_t after : {std::size_t{1}, std::size_t{2}, std::size_t{3}}) {
            worst256 = std::max(worst256, fade_work<256>(after));
        }
        std::printf("\n  the worst call's terms: spread over 128 frames %zu, over 192 %zu, over 256 %zu; not spread %zu; "
                    "a hop with no exchange, not spread, %zu\n",
                    worst, worst192, worst256, unspread_fade, unspread_plain);

        std::printf("\n   The step and the fade on the first sketch's finding 9 signal: mono, Hop 256, float,\n"
                    "   responses of 0.5 s at 48 kHz (noise falling 60 dB) under noise falling 3 dB an octave, an\n"
                    "   exchange at each hop boundary once both tails are full. The linear fade is the stage's\n"
                    "   formula in float; the equal-power pair, cos and sin of a quarter turn times (n + 1) / Hop,\n"
                    "   is computed here in double, a comparison only.\n\n");
        bool                     exact = true;
        const std::vector<float> h1    = decaying(24000, 71);
        const std::vector<float> h2    = decaying(24000, 72);
        std::vector<float>       near  = h1;
        const std::vector<float> extra = decaying(24000, 79);
        for (std::size_t n = 0; n < near.size(); ++n) {
            near[n] = h1[n] + 0.01f * extra[n];
        }
        std::vector<float> scaled = h1;
        for (float& v : scaled) {
            v *= 1.1f;
        }
        const pair_stats apart  = fade_statistics("two uncorrelated responses", h1, h2, &exact);
        const pair_stats close  = fade_statistics("the second the first with 1 % of noise added", h1, near, &exact);
        const pair_stats louder = fade_statistics("the second the first times 1.1", h1, scaled, &exact);
        const pair_stats same   = fade_statistics("the second the first's own taps in another table", h1, h1, &exact);
        verdict(ok && exact && worst < unspread_fade && worst256 < unspread_fade && apart.mid_linear < -2.5 && apart.mid_linear > -3.5
                    && std::fabs(apart.mid_equal) < 0.5 && std::fabs(close.mid_linear) < 0.1 && close.mid_equal > 2.5
                    && std::fabs(louder.mid_linear) < 0.1 && louder.mid_equal > 2.5 && std::fabs(same.mid_linear) < 0.01,
                "E: before a faded hop every value is the old design's stage's, after it the new design's, and "
                "within it the formula over the two, bit for bit, in float and double, any split, spread or not; "
                "a linear fade dips 3 dB between uncorrelated responses and is level between like ones, an "
                "equal-power one the reverse");
    }


    // F. A designer in the stage's own type.

    template <typename T>
    struct table_gap {
        std::size_t   values  = 0;
        std::size_t   differ  = 0;
        std::uint64_t most    = 0;
        double        largest = 0.0; ///< the largest difference, re the table's largest magnitude
    };

    template <typename T>
    table_gap<T> gap_of(const std::vector<catenae::complex<T>>& a, const std::vector<catenae::complex<T>>& b) {
        table_gap<T> g;
        double       peak = 0.0;
        double       diff = 0.0;
        for (std::size_t n = 0; n < a.size(); ++n) {
            for (const auto part : {std::make_pair(a[n].re, b[n].re), std::make_pair(a[n].im, b[n].im)}) {
                ++g.values;
                const std::uint64_t u = ulps_apart(part.first, part.second);
                g.differ += u != 0 ? 1u : 0u;
                g.most = std::max(g.most, u);
                peak   = std::max(peak, std::fabs(static_cast<double>(part.second)));
                diff   = std::max(diff, std::fabs(static_cast<double>(part.first) - static_cast<double>(part.second)));
            }
        }
        g.largest = db(diff, peak);
        return g;
    }

    /// Section 1's matrix with each designer's table: the tables' difference, and each output
    /// against the linear convolution.
    template <typename S, std::size_t Hop>
    bool designers_matrix() {
        using T                        = catenae::storage_t<S>;
        const paths_t            paths = paths_3x2(Hop);
        const std::size_t        frames = 24 * Hop + 13;
        const std::vector<float> x      = noise(frames * 3, 16);
        const std::vector<long double> ref = direct(x, 3, 2, paths, frames);
        rig2<pfir2<S, 3, 2, Hop>> own(paths, 0, by::own);
        rig2<pfir2<S, 3, 2, Hop>> dbl(paths, 0, by::in_double);
        const table_gap<T>   g  = gap_of(own.table, dbl.table);
        const std::vector<T> yo = own.run(as<T>(x), {frames});
        const std::vector<T> yd = dbl.run(as<T>(x), {frames});
        const double         eo = worst_db(yo, ref);
        const double         ed = worst_db(yd, ref);
        std::printf("  %-6s %4zu  3 by 2, section 1's      %7zu table values, %7zu differ, %3llu ulp at most (%7.1f dB "
                    "re the largest);  output %7.1f dB own, %7.1f dB double\n",
                    format_name(T{}), Hop, g.values, g.differ, static_cast<unsigned long long>(g.most), g.largest, eo,
                    ed);
        const double bound = std::is_same<T, float>::value ? -120.0 : -290.0;
        return eo < bound && ed < bound && (std::is_same<T, float>::value || g.differ == 0);
    }

    /// One path of 2 s at 48 kHz, against the linear convolution at 1,500 frames.
    template <std::size_t Hop>
    bool designers_long(const std::vector<float>& h, const std::vector<float>& x,
                        const std::vector<std::size_t>& frames, const std::vector<long double>& ref,
                        const char* what) {
        rig2<pfir2<float, 1, 1, Hop>> own(paths_t{h}, 0, by::own);
        rig2<pfir2<float, 1, 1, Hop>> dbl(paths_t{h}, 0, by::in_double);
        const table_gap<float>   g  = gap_of(own.table, dbl.table);
        const std::vector<float> yo = own.run(x, {4096});
        const std::vector<float> yd = dbl.run(x, {4096});
        std::vector<float>       so(frames.size());
        std::vector<float>       sd(frames.size());
        for (std::size_t f = 0; f < frames.size(); ++f) {
            so[f] = yo[frames[f]];
            sd[f] = yd[frames[f]];
        }
        const double eo = worst_db(so, ref);
        const double ed = worst_db(sd, ref);
        std::printf("  float  %4zu  %-22s %7zu table values, %7zu differ, %3llu ulp at most (%7.1f dB re the "
                    "largest);  output %7.1f dB own, %7.1f dB double\n",
                    Hop, what, g.values, g.differ, static_cast<unsigned long long>(g.most), g.largest, eo, ed);
        return eo < -115.0 && ed < -115.0;
    }

    /// At one partition, against catenae::fft_fir with each table.
    template <typename S, std::size_t Hop>
    bool designers_fft_fir() {
        using T                    = catenae::storage_t<S>;
        constexpr std::size_t taps = Hop;
        using fir_t                = catenae::fir_design<S, taps, catenae::fir_phase::any>;
        using fd_t                 = catenae::fft_fir_design<S, taps, Hop, catenae::fir_phase::any>;
        using ref_t                = catenae::fft_fir<S, 2, taps, Hop, catenae::fir_phase::any>;
        const std::vector<float>                                          h = decaying(taps, 21);
        static typename fir_t::table_type                                 held;
        static typename fd_t::table_type                                  spectrum;
        static std::array<catenae::complex<double>, fd_t::workspace_size> work;
        for (std::size_t n = 0; n < taps; ++n) {
            held[n] = static_cast<T>(h[n]);
        }
        const fir_t fir  = fir_t::from_table(held, catenae::stage_latency{0.0f, 0.0f});
        const auto  made = fd_t::from_taps(fir, spectrum, work);
        if (!made) {
            return false;
        }
        const ref_t          ref(*made);
        const paths_t        paths  = {h, {}, {}, h};
        const std::size_t    frames = 12 * Hop;
        const std::vector<T> x      = as<T>(noise(frames * 2, 23));
        std::vector<typename ref_t::state>     st(1);
        std::vector<typename ref_t::workspace> ws(1);
        std::vector<T>                         want(frames * 2);
        static_cast<void>(ref.run(st[0], ws[0], x, want));
        const std::vector<catenae::complex<T>> theirs(spectrum.begin(), spectrum.end());
        bool                                   ok = true;
        for (const by how : {by::in_double, by::own}) {
            rig2<pfir2<S, 2, 2, Hop>> r(paths, 0, how);
            const std::vector<catenae::complex<T>> mine(r.table.begin(),
                                                        r.table.begin() + static_cast<std::ptrdiff_t>(Hop + 1));
            const table_gap<T>   g = gap_of(mine, theirs);
            const std::vector<T> y = r.run(x, {frames});
            long double          peak = 0.0L;
            long double          err  = 0.0L;
            for (std::size_t n = 0; n < want.size(); ++n) {
                peak = std::max(peak, std::fabs(static_cast<long double>(want[n])));
                err  = std::max(err, std::fabs(static_cast<long double>(y[n]) - static_cast<long double>(want[n])));
            }
            const std::size_t differ = differing(y, want);
            std::printf("  %-6s %4zu  the %-6s designer's table: %4zu of %4zu values differ from fft_fir_design's, "
                        "%2llu ulp at most; %5zu of %5zu output values differ from fft_fir's, %7.1f dB re the peak "
                        "at most\n",
                        format_name(T{}), Hop, how == by::own ? "own" : "double", g.differ, g.values,
                        static_cast<unsigned long long>(g.most), differ, want.size(),
                        err > 0.0L ? static_cast<double>(20.0L * std::log10(err / peak)) : -999.0);
            ok = ok && (how == by::own && std::is_same<T, float>::value ? true : differ == 0 && g.differ == 0);
        }
        return ok;
    }

    void section_f() {
        std::printf("F. A designer in the stage's own type: from_spec() writes each partition's Hop taps into its\n"
                    "   place in the table, transforms them there with fft_plan<S> and divides by Hop in S: no\n"
                    "   workspace, and in float no double. Beside it from_spec_double(), the first sketch's. The\n"
                    "   table values that differ between the two, and the stage's output with each against the\n"
                    "   linear convolution in long double, compensated: largest error re the reference's peak.\n\n");
        bool ok = designers_matrix<float, 64>();
        ok      = designers_matrix<float, 256>() && ok;
        ok      = designers_matrix<float, 480>() && ok;
        ok      = designers_matrix<double, 64>() && ok;
        ok      = designers_matrix<double, 256>() && ok;
        {
            const std::size_t        taps   = 96000;
            const std::size_t        frames = taps + 24000;
            const std::vector<float> x      = noise(frames, 121);
            std::vector<std::size_t> at;
            rng                      g{122};
            for (std::size_t n = 0; n < 1000; ++n) {
                at.push_back(g.next() % (frames / 1024 * 1024));
            }
            for (std::size_t n = 0; n < 500; ++n) {
                at.push_back(100000 + n); // a run of adjacent frames, the tail full
            }
            const std::vector<float>       decayed = decaying(taps, 123);
            const std::vector<float>       uniform = noise(taps, 124, 0.01f);
            const std::vector<long double> ref_d   = direct_at(x, 1, 1, paths_t{decayed}, at);
            const std::vector<long double> ref_u   = direct_at(x, 1, 1, paths_t{uniform}, at);
            ok = designers_long<64>(decayed, x, at, ref_d, "2 s, falling 60 dB") && ok;
            ok = designers_long<256>(decayed, x, at, ref_d, "2 s, falling 60 dB") && ok;
            ok = designers_long<1024>(decayed, x, at, ref_d, "2 s, falling 60 dB") && ok;
            ok = designers_long<64>(uniform, x, at, ref_u, "2 s, uniform taps") && ok;
            ok = designers_long<256>(uniform, x, at, ref_u, "2 s, uniform taps") && ok;
        }
        std::printf("\n   At one partition, 2 by 2 with the cross paths absent, against catenae::fft_fir, whose table\n"
                    "   fft_fir_design::from_taps makes in double:\n\n");
        ok = designers_fft_fir<float, 64>() && ok;
        ok = designers_fft_fir<float, 256>() && ok;
        ok = designers_fft_fir<double, 64>() && ok;
        ok = designers_fft_fir<double, 256>() && ok;

        // What the own-type designer refuses that the double one makes.
        {
            constexpr std::size_t hop = 64;
            using design_t            = sketch2::partitioned_fir_design<float, 1, 1, hop>;
            std::vector<float>                  huge(hop, std::numeric_limits<float>::max());
            std::vector<float>                  large(hop, std::numeric_limits<float>::max() / 64.0f);
            std::vector<design_t::bin_type>     table(design_t::table_size_for({hop}));
            std::vector<catenae::complex<double>> work(design_t::double_workspace_size);
            const catenae::span<catenae::complex<double>, design_t::double_workspace_size> ws(work.data(), work.size());
            const catenae::span<design_t::scratch_type, design_t::scratch_size>            none(nullptr, std::size_t{0});
            const auto spec_huge  = design_t::spec_type{}.with_response(0, 0, huge);
            const auto spec_large = design_t::spec_type{}.with_response(0, 0, large);
            const auto a          = design_t::from_spec(spec_huge, table, none);
            const auto b          = design_t::from_spec_double(spec_huge, table, ws);
            const auto c          = design_t::from_spec(spec_large, table, none);
            const auto words      = [](const catenae::expected<design_t, catenae::status>& made) {
                return made ? "made" : catenae::status_words(made.error());
            };
            std::printf("\n   64 taps of float's largest value: the own-type designer, %s; the double designer, "
                        "%s.\n   64 taps of a 64th of it: the own-type designer, %s.\n\n",
                        words(a), words(b), words(c));
            ok = ok && !a && static_cast<bool>(b) && static_cast<bool>(c);
        }
        verdict(ok, "F: the own-type table costs no accuracy the output shows; in double it is the double "
                    "designer's table, bit for bit; in float it is not fft_fir_design's, so one partition is "
                    "fft_fir bit for bit only with the double designer's table");
    }


    // G. The zero-latency composition.

    template <typename S, std::size_t Hop>
    bool compose_at(std::size_t taps, std::uint32_t seed, const char* what) {
        using T          = catenae::storage_t<S>;
        using fir_t      = catenae::fir<S, 1, Hop - 1, catenae::fir_phase::any>;
        using fir_design = typename fir_t::design_type;
        using tail_t     = pfir2<S, 1, 1, Hop>;
        using steady_t   = catenae::steady<tail_t>;
        using both_t     = catenae::parallel<fir_t, steady_t, catenae::align::by_caller>;

        const std::vector<float> h      = decaying(taps, seed);
        const std::size_t        frames = 24 * Hop + 13;
        const std::vector<float> x      = noise(frames, seed + 1);
        const std::vector<long double> ref = direct(x, 1, 1, paths_t{h}, frames);

        // The first Hop - 1 taps, direct; the rest, from tap Hop - 1 on, partitioned.
        static typename fir_design::table_type head;
        for (std::size_t n = 0; n < Hop - 1; ++n) {
            head[n] = n < h.size() ? static_cast<T>(h[n]) : T{};
        }
        const fir_design   fd = fir_design::from_table(head, catenae::stage_latency{0.0f, 0.0f});
        std::vector<float> rest(h.size() > Hop - 1 ? h.begin() + static_cast<std::ptrdiff_t>(Hop - 1) : h.end(),
                                h.end());
        rig2<tail_t> tail(paths_t{rest}, 0, by::own);

        // In one chain, where the library forms it: a parallel is a configuration, and holds its
        // arms by value.
        const std::vector<T> in = as<T>(x);
        std::vector<T>       y;
        bool                 counts = true;
        double               nominal = -1.0;
        double               deviation = -1.0;
        const bool           chained = sizeof(both_t) <= catenae::max_configuration_bytes;
        if constexpr (sizeof(both_t) <= catenae::max_configuration_bytes) {
            const catenae::mix_design<S, 1, 2> apart{{T{1}, T{1}}, 0};
            const catenae::mix_design<S, 2, 1> summed{{T{1}, T{1}}, 0};
            const auto c = catenae::chain(catenae::mix<S, 1, 2>(apart))
                           | both_t(fir_t(fd), catenae::steady{tail.stage}) | catenae::mix<S, 2, 1>(summed);
            using chain_t = std::remove_const_t<decltype(c)>;
            std::vector<catenae::memory_of<chain_t>> memory(1);
            std::vector<catenae::complex<T>>         ring(c.backing_sizes()[0]);
            c.reset(memory[0].state, catenae::backing<tail_t>(ring));
            for (std::size_t at = 0; at < frames; at += 37) {
                const std::size_t n = std::min<std::size_t>(37, frames - at);
                std::vector<T>    piece(n);
                const std::size_t wrote =
                    c.process(memory[0], catenae::span<const T>(in.data() + at, n), catenae::span<T>(piece));
                counts = counts && wrote == n;
                y.insert(y.end(), piece.begin(), piece.end());
            }
            nominal   = static_cast<double>(c.latency().nominal);
            deviation = static_cast<double>(c.latency().deviation);
        }

        // By hand: the two run by the caller over the same input and added.
        std::vector<typename fir_t::state> fir_state(1);
        typename fir_t::workspace          fir_work{};
        std::vector<T>                     direct_part(frames);
        static_cast<void>(fir_t(fd).run(fir_state[0], fir_work, in, direct_part));
        const auto s  = catenae::chain(catenae::steady{tail.stage});
        using schain_t = std::remove_const_t<decltype(s)>;
        std::vector<catenae::memory_of<schain_t>> smemory(1);
        std::vector<catenae::complex<T>>          sring(s.backing_sizes()[0]);
        s.reset(smemory[0].state, catenae::backing<tail_t>(sring));
        std::vector<T> late(frames);
        static_cast<void>(s.process(smemory[0], in, late));
        std::vector<T> by_hand(frames);
        for (std::size_t n = 0; n < frames; ++n) {
            by_hand[n] = direct_part[n] + late[n];
        }

        const double eh    = worst_db(by_hand, ref);
        const double bound = std::is_same<T, float>::value ? -115.0 : -290.0;
        std::printf("  %-6s %4zu  %-22s %6zu taps: %zu direct, %u partitions behind %zu frames; sizeof fir %zu, "
                    "steady %zu, parallel %zu; ",
                    format_name(T{}), Hop, what, h.size(), Hop - 1, tail.stage.design().longest_partitions(), Hop - 1,
                    sizeof(fir_t), sizeof(steady_t), sizeof(both_t));
        if (!chained) {
            std::printf("the chain REFUSED (a configuration is at most 512 bytes); %7.1f dB by hand\n", eh);
            return eh < bound;
        }
        const double e = worst_db(y, ref);
        std::printf("latency the chain states {%g, %g}; %7.1f dB in the chain, %7.1f dB by hand, %zu of %zu values "
                    "differ between them\n",
                    nominal, deviation, e, eh, differing(y, by_hand), y.size());
        return counts && y.size() == frames && e < bound && eh < bound;
    }

    void section_g() {
        std::printf("G. The zero-latency composition: the response's first Hop - 1 taps in catenae::fir_any<S, 1,\n"
                    "   Hop - 1> (a table of run-time taps, fir_design::from_table(taps, {0, 0})), the rest, from\n"
                    "   tap Hop - 1 on, in steady{partitioned stage}, whose Hop - 1 frames of latency place it;\n"
                    "   the two summed in one chain, mix<S, 1, 2> | parallel<fir, steady, align::by_caller> |\n"
                    "   mix<S, 2, 1>, in calls of 37 frames, and by hand, two runs added by the caller. Against\n"
                    "   the linear convolution of the whole response at latency 0, in long double: the largest\n"
                    "   error re the reference's peak, over 24 Hop + 13 frames of noise. A parallel aligned by\n"
                    "   the caller states the later arm's nominal latency and a deviation that reaches the\n"
                    "   earlier one: Hop - 1 and Hop - 1, where the composition's response is the whole response\n"
                    "   at latency 0.\n\n");
        bool ok = compose_at<float, 64>(12 * 64 + 17, 131, "12 Hop + 17 taps");
        ok      = compose_at<float, 256>(12 * 256 + 17, 131, "12 Hop + 17 taps") && ok;
        ok      = compose_at<double, 64>(12 * 64 + 17, 131, "12 Hop + 17 taps") && ok;
        ok      = compose_at<double, 256>(12 * 256 + 17, 131, "12 Hop + 17 taps") && ok;
        ok      = compose_at<float, 64>(24000, 133, "0.5 s at 48 kHz") && ok;
        ok      = compose_at<float, 256>(24000, 133, "0.5 s at 48 kHz") && ok;
        ok      = compose_at<double, 64>(24000, 133, "0.5 s at 48 kHz") && ok;
        ok      = compose_at<double, 256>(24000, 133, "0.5 s at 48 kHz") && ok;
        ok      = compose_at<float, 64>(40, 135, "40 taps: no tail") && ok;
        ok      = compose_at<float, 64>(63, 137, "Hop - 1 taps: no tail") && ok;
        ok      = compose_at<float, 64>(64, 139, "Hop taps: a tail of 1") && ok;
        std::printf("\n");
        verdict(ok, "G: the public surface composes it, in one chain where the chain is formed and by hand, within "
                    "the stage's own floor of the linear convolution at latency 0");
        using fir64     = catenae::fir<double, 1, 63, catenae::fir_phase::any>;
        using steady64  = catenae::steady<pfir2<double, 1, 1, 64>>;
        using both64    = catenae::parallel<fir64, steady64, catenae::align::by_caller>;
        const bool over = sizeof(both64) > catenae::max_configuration_bytes;
        std::printf("%s: G: in double at Hop 64 the chain is refused: fir_any<double, 1, 63> holds its taps by value, "
                    "%zu bytes, and the parallel that holds it and steady{stage} is %zu, past a configuration's "
                    "%zu\n\n",
                    over ? "FINDING" : "NOT SEEN", sizeof(fir64), sizeof(both64), catenae::max_configuration_bytes);
    }


    // H. Housekeeping.

    template <typename Stage>
    bool harness_over(const char* what, const Stage& stage, bool exact = true) {
        const ::testing::AssertionResult results[] = {
            catenae_test::reset_ignores_storage(stage), catenae_test::counts_are_exact(stage),
            catenae_test::arrival_numbers_hold(stage, exact), catenae_test::splitting_is_bit_exact(stage)};
        const char* const names[] = {"reset_ignores_storage", "counts_are_exact", "arrival_numbers_hold",
                                     "splitting_is_bit_exact"};
        bool ok = true;
        std::printf("  %-52s", what);
        for (std::size_t k = 0; k < 4; ++k) {
            std::printf(" %s", results[k] ? "pass" : "FAIL");
            ok = ok && results[k];
        }
        std::printf("\n");
        for (std::size_t k = 0; k < 4; ++k) {
            if (!results[k]) {
                std::printf("      %s: %s\n", names[k], results[k].message());
            }
        }
        return ok;
    }

    template <typename Stage>
    bool harness_at(const char* what, by how = by::own) {
        using design_t      = typename Stage::design_type;
        const paths_t paths = Stage::inputs == 1 ? paths_t{decaying(5 * Stage::hop + 9, 31)} : paths_2x2(Stage::hop);
        const auto    taps  = typed<typename Stage::value_type>(paths);
        std::vector<typename Stage::bin_type> table;
        const design_t design = design2_of<design_t>(taps, 0, table, how);
        return harness_over(what, Stage(design));
    }

    // A table in ROM, its design a constant: one path of one partition at Hop 2, whose three bins
    // are its taps {1, 0.5} over the transform of 4, times 1/2.
    constexpr std::array<catenae::complex<float>, 3> k_rom = {{{0.75f, 0.0f}, {0.5f, -0.25f}, {0.25f, 0.0f}}};
    constexpr auto k_rom_design = sketch2::partitioned_fir_design<float, 1, 1, 2>::from_constant_table(
        k_rom, std::array<std::uint32_t, 1>{{1u}}, 0u);
    static_assert(k_rom_design.longest_partitions() == 1 && k_rom_design.most_partitions() == 1
                      && k_rom_design.table().size() == 3,
                  "a design from a constant table is a constant");

    void section_h() {
        std::printf("H. Housekeeping. Sizes that cannot wrap: the table's and the ring's bins saturate in the\n"
                    "   size's type, here computed in 32 bits as a Cortex-M's size_t is, beside the product that\n"
                    "   wraps; from_spec() refuses a size that saturates (on this host a 64-bit size_t holds\n"
                    "   every count a 32-bit most_partitions can ask, so the refusal is run on the Cortex-M4F:\n"
                    "   arm.sh).\n\n");
        using d64 = sketch2::partitioned_fir_design<float, 2, 2, 64>;
        using d512 = sketch2::partitioned_fir_design<float, 2, 2, 512>;
        bool ok = true;
        {
            const d64::counts_type  small{{6, 0, 1, 8}};
            const d512::counts_type large{{2100000, 2100000, 2100000, 2100000}};
            const d64::counts_type  edge{{16519105, 16519105, 16519105, 16519105}}; // 66,076,420 x 65 = 2^32 + 4
            const auto wrapped = [](std::uint64_t partitions, std::uint64_t bins) {
                return static_cast<std::uint32_t>(partitions * bins);
            };
            std::printf("  table, 2 by 2, Hop 64, counts 6, 0, 1, 8:                 in 32 bits %10u, wrapping %10u, "
                        "in 64 bits %llu\n",
                        d64::table_size<std::uint32_t>(small), wrapped(15, 65),
                        static_cast<unsigned long long>(d64::table_size<std::uint64_t>(small)));
            std::printf("  table, 2 by 2, Hop 512, four paths of 2,100,000:          in 32 bits %10u, wrapping %10u, "
                        "in 64 bits %llu\n",
                        d512::table_size<std::uint32_t>(large), wrapped(8400000, 513),
                        static_cast<unsigned long long>(d512::table_size<std::uint64_t>(large)));
            std::printf("  table, 2 by 2, Hop 64, 66,076,420 partitions:             in 32 bits %10u, wrapping %10u, "
                        "in 64 bits %llu\n",
                        d64::table_size<std::uint32_t>(edge), wrapped(66076420, 65),
                        static_cast<unsigned long long>(d64::table_size<std::uint64_t>(edge)));
            std::printf("  ring, 2 channels, Hop 64, most_partitions 33,038,210:     in 32 bits %10u, wrapping %10u, "
                        "in 64 bits %llu\n",
                        d64::ring_size_for<std::uint32_t>(33038210u), wrapped(2ull * 33038210ull, 65),
                        static_cast<unsigned long long>(d64::ring_size_for<std::uint64_t>(33038210u)));
            ok = ok && d64::table_size<std::uint32_t>(small) == 975u
                 && d512::table_size<std::uint32_t>(large) == 0xFFFFFFFFu
                 && d64::table_size<std::uint32_t>(edge) == 0xFFFFFFFFu && wrapped(66076420, 65) == 4u
                 && d64::ring_size_for<std::uint32_t>(33038210u) == 0xFFFFFFFFu;
        }

        // The checked tables, by bits and as a constant.
        {
            constexpr std::size_t hop = 64;
            using design_t            = sketch2::partitioned_fir_design<float, 2, 2, hop>;
            const auto                taps = typed<float>(paths_2x2(hop));
            std::vector<design_t::bin_type> table;
            const design_t made   = design2_of<design_t>(taps, 0, table, by::own);
            const design_t viewed = design_t::from_table(
                sketch2::sized_table_view<design_t::bin_type>(catenae::span<design_t::bin_type>(table)), made.counts(),
                made.most_partitions());
            const design_t constant = design_t::from_constant_table(
                sketch2::sized_table_view<design_t::bin_type>(catenae::span<design_t::bin_type>(table)), made.counts(),
                0u);
            std::printf("\n  from_table() over the table from_spec() wrote, by the values' bits: %s; "
                        "from_constant_table(), by comparisons, most_partitions 0: %s\n",
                        viewed.same_as(made) ? "the same design" : "ANOTHER DESIGN",
                        constant.same_as(made) ? "the same design" : "ANOTHER DESIGN");
            std::printf("  a constant design from a table in ROM (from_constant_table): %u partition, a table of "
                        "%zu bins, most_partitions %u\n",
                        k_rom_design.longest_partitions(), k_rom_design.table().size(), k_rom_design.most_partitions());
            ok = ok && viewed.same_as(made) && constant.same_as(made);

            // The spec: {} is made, and so is one that names no most_partitions.
            std::vector<design_t::bin_type> none;
            const catenae::span<design_t::scratch_type, design_t::scratch_size> scratch(nullptr, std::size_t{0});
            const auto empty = design_t::from_spec(design_t::spec_type{}, none, scratch);
            const auto short_ring =
                design_t::from_spec(design_t::spec_type{}.with_response(0, 0, taps[0]).with_most_partitions(5), table,
                                    scratch);
            std::vector<design_t::bin_type> shorter(design_t::table_size_for({taps[0].size(), 0, 0, 0}) - 1);
            const auto short_table = design_t::from_spec(design_t::spec_type{}.with_response(0, 0, taps[0]), shorter,
                                                         scratch);
            std::vector<float> bad = taps[0];
            bad[70]                = std::numeric_limits<float>::quiet_NaN();
            const auto nan = design_t::from_spec(design_t::spec_type{}.with_response(0, 0, bad), table, scratch);
            const auto words = [](const catenae::expected<design_t, catenae::status>& d) {
                return d ? "made" : catenae::status_words(d.error());
            };
            std::printf("  partitioned_fir_spec{}: %s", words(empty));
            if (empty) {
                std::printf(" (%u partitions, a ring of %zu bins)", empty->longest_partitions(),
                            pfir2<float, 2, 2, hop>(*empty).backing_size());
            }
            std::printf("; most_partitions 5 under a path of 6: %s; a table one bin short: %s; a tap that is NaN: "
                        "%s\n",
                        words(short_ring), words(short_table), words(nan));
            ok = ok && empty && !short_ring && short_ring.error() == catenae::status::out_of_range && !short_table
                 && short_table.error() == catenae::status::out_of_range && !nan
                 && nan.error() == catenae::status::invalid_argument;
        }

        // What the types are.
        {
            using stage_t = pfir2<float, 2, 2, 64, 32, exchange::fade>;
            std::printf("\n  the stage trivially copyable %d, the design %d; the state an aggregate %d, trivial %d, "
                        "standard layout %d (fade, spread over 32)\n",
                        std::is_trivially_copyable<stage_t>::value,
                        std::is_trivially_copyable<stage_t::design_type>::value,
                        std::is_aggregate<stage_t::state>::value, std::is_trivial<stage_t::state>::value,
                        std::is_standard_layout<stage_t::state>::value);
            ok = ok && std::is_trivially_copyable<stage_t>::value && std::is_aggregate<stage_t::state>::value
                 && std::is_trivial<stage_t::state>::value && std::is_standard_layout<stage_t::state>::value;
        }

        std::printf("\n   The generic harness (tests/support/catenae_test/harness.h) over the revised stage, the\n"
                    "   first sketch's section 5 paths: reset_ignores_storage, counts_are_exact,\n"
                    "   arrival_numbers_hold (exact), splitting_is_bit_exact, in that order.\n\n");
        ok = harness_at<pfir2<float, 2, 2, 16>>("float, 2 by 2, Hop 16") && ok;
        ok = harness_at<pfir2<float, 2, 2, 64>>("float, 2 by 2, Hop 64") && ok;
        ok = harness_at<pfir2<double, 2, 2, 64>>("double, 2 by 2, Hop 64") && ok;
        ok = harness_at<pfir2<float, 1, 1, 64>>("float, mono, Hop 64") && ok;
        ok = harness_at<pfir2<float, 2, 2, 64, 32>>("float, 2 by 2, Hop 64, spread over 32") && ok;
        ok = harness_at<pfir2<float, 2, 2, 64, 64>>("float, 2 by 2, Hop 64, spread over 64") && ok;
        ok = harness_at<pfir2<float, 2, 2, 64, 0, exchange::fade>>("float, 2 by 2, Hop 64, fade") && ok;
        ok = harness_at<pfir2<float, 2, 2, 64, 63, exchange::fade>>("float, 2 by 2, Hop 64, fade, spread over 63") && ok;
        ok = harness_at<pfir2<double, 2, 2, 60, 30, exchange::fade>>("double, 2 by 2, Hop 60, fade, spread over 30")
             && ok;
        ok = harness_at<pfir2<float, 2, 2, 12>>("float, 2 by 2, Hop 12 (2 Hop = 8 x 3)") && ok;
        {
            using stage_t  = pfir2<float, 2, 2, 16, 8, exchange::fade>;
            using design_t = stage_t::design_type;
            const auto     taps = typed<float>(paths_2x2(16));
            std::vector<design_t::bin_type> table;
            const design_t design = design2_of<design_t>(taps, 0, table, by::own);
            ok = harness_over("chain: gain | stage (fade, spread 8), Hop 16",
                              catenae::chain(catenae::gain<float, 2>(0.5f, 0u)) | stage_t(design))
                 && ok;
            ok = harness_over("chain: gain | steady{stage}, Hop 16",
                              catenae::chain(catenae::gain<float, 2>(0.5f, 0u)) | catenae::steady{stage_t(design)})
                 && ok;
        }
        std::printf("\n");
        verdict(ok, "H: the sizes saturate where a product in 32 bits wraps; a table is checked by its bits or, "
                    "for a constant, by comparisons; the generic harness passes over the revised stage");
    }

} // namespace


int main(int argc, char** argv) {
    int only = 0;
    if (argc > 1) {
        const char c = argv[1][0];
        only         = c >= 'A' && c <= 'H' ? c - 'A' + 1 : c >= 'a' && c <= 'h' ? c - 'a' + 1 : std::atoi(argv[1]);
    }
    void (*const sections[])() = {section_a, section_b, section_c, section_d,
                                  section_e, section_f, section_g, section_h};
    for (int n = 1; n <= 8; ++n) {
        if (only == 0 || only == n) {
            sections[n - 1]();
        }
    }
    std::printf("%d section%s failed\n", g_failures, g_failures == 1 ? "" : "s");
    return g_failures;
}
