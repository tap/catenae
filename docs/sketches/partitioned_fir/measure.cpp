// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir): what a design of the partitioned convolution would
// quote from the host, in ten sections; "measure N" runs section N and "measure" all of them.
// Each section prints a small table and a PASS or FAIL line; the program returns the count of
// FAIL lines. README.md says what each section found.
//
//    1  against the linear convolution, computed directly in long double with compensated sums
//    2  against the library's fft_fir at one partition and one path a channel
//    3  the same bits however the input is split into calls; where the spread work falls
//    4  through a chain, with the ring bound at its reset; inside steady<>
//    5  the generic harness over the stage
//    6  set_design between calls: the exchange, its step, and a crossfade of one hop
//    7  memory: the state, the workspace, the backing and the table
//    8  the FFT's lengths past the powers of two: hops of 96, 160 and 480
//    9  the designer: its refusals, its table's bits, its cost
//   10  a value that is not finite in the input

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <type_traits>
#include <vector>

#include "catenae/fft_fir.h"
#include "catenae/gain.h"
#include "catenae/named.h"
#include "catenae/steady.h"
#include "catenae_test/harness.h"
#include "partitioned_fir_sketch.h"

namespace {

    using sketch::first_term;
    using sketch::ring_form;
    using sketch::sum_order;
    using sketch::variant;

    template <typename S, std::size_t In, std::size_t Out, std::size_t Hop, typename V = variant<>>
    using pfir = sketch::partitioned_fir<S, In, Out, Hop, V>;

    using by_input_v  = variant<0, sum_order::by_input>;
    using scalars_v   = variant<0, sum_order::older_first, ring_form::scalars>;
    using from_zero_v = variant<0, sum_order::older_first, ring_form::bins, first_term::from_zero>;

    int g_failures = 0;

    void verdict(bool ok, const char* what) {
        std::printf("%s: %s\n\n", ok ? "PASS" : "FAIL", what);
        if (!ok) {
            ++g_failures;
        }
    }


    // The signals: the same on every host.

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


    /// The linear convolution, directly: y_o[n] = sum over i and j of h_io[j] x_i[n - j], each
    /// product exact in long double and each sum compensated (Neumaier).
    std::vector<long double> direct(const std::vector<float>& x, std::size_t in, std::size_t out, const paths_t& paths,
                                    std::size_t frames) {
        std::vector<std::vector<long double>> xs(in, std::vector<long double>(frames));
        for (std::size_t n = 0; n < frames; ++n) {
            for (std::size_t i = 0; i < in; ++i) {
                xs[i][n] = static_cast<long double>(x[n * in + i]);
            }
        }
        std::vector<long double> y(frames * out);
        for (std::size_t o = 0; o < out; ++o) {
            for (std::size_t n = 0; n < frames; ++n) {
                long double sum = 0.0L;
                long double c   = 0.0L;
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
                y[n * out + o] = sum + c;
            }
        }
        return y;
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

    /// The values whose bits differ, over the shorter of the two.
    template <typename T>
    std::size_t differing(const std::vector<T>& a, const std::vector<T>& b) {
        std::size_t count = a.size() > b.size() ? a.size() - b.size() : b.size() - a.size();
        for (std::size_t n = 0; n < std::min(a.size(), b.size()); ++n) {
            count += std::memcmp(&a[n], &b[n], sizeof(T)) != 0 ? 1u : 0u;
        }
        return count;
    }


    /// A design of `paths` into `table`, sized for it; `most` 0 is the longest path's partitions.
    template <typename Design>
    Design design_of(const std::vector<std::vector<typename Design::value_type>>& taps, std::uint32_t most,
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
            std::printf("the designer refused a design the program needs: %s\n", catenae::status_words(made.error()));
            std::exit(2);
        }
        return *made;
    }

    template <typename T>
    std::vector<std::vector<T>> typed(const paths_t& paths) {
        std::vector<std::vector<T>> taps;
        for (const std::vector<float>& h : paths) {
            taps.push_back(as<T>(h));
        }
        return taps;
    }


    /// A stage with everything it needs: its taps, its table, its ring, a state and a workspace.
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
            std::memset(ring.data(), 0xA5, ring.size() * sizeof(ring[0])); // whatever it held
            stage.reset(st[0], ring);
        }

        /// `in` in calls of the sizes given, in turn and again: each call's output in storage
        /// of exactly what the stage says it writes.
        std::vector<T> run(const std::vector<T>& in, const std::vector<std::size_t>& sizes) {
            const std::size_t frames = in.size() / Stage::inputs;
            std::vector<T>    out;
            std::size_t       at   = 0;
            std::size_t       call = 0;
            while (at < frames) {
                const std::size_t n = std::min(sizes[call++ % sizes.size()], frames - at);
                std::vector<T>    piece(Stage::outputs_for(st[0], n) * Stage::outputs);
                const std::size_t wrote =
                    stage.run(st[0], ws[0], catenae::span<const T>(in.data() + at * Stage::inputs, n * Stage::inputs),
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
    };

    const char* format_name(float) {
        return "float";
    }

    const char* format_name(double) {
        return "double";
    }


    // 1. Against the linear convolution.

    struct matrix_case {
        paths_t                  paths;
        std::vector<float>       x;
        std::size_t              frames;
        std::vector<long double> ref;
    };

    /// 3 in by 2 out: a path of many partitions, one absent, one shorter than a hop, one not a
    /// multiple of the hop, one of exactly a hop and one of five.
    matrix_case case_3x2(std::size_t hop) {
        matrix_case c;
        c.paths  = {decaying(12 * hop + 17, 11), {},  decaying(hop / 2 - 3, 12),
                    decaying(2 * hop + hop / 3, 13), decaying(hop, 14), decaying(5 * hop, 15)};
        c.frames = 24 * hop + 13;
        c.x      = noise(c.frames * 3, 16);
        c.ref    = direct(c.x, 3, 2, c.paths, c.frames);
        return c;
    }

    template <typename S, std::size_t Hop, typename V>
    double error_3x2(const matrix_case& c) {
        using T = catenae::storage_t<S>;
        rig<pfir<S, 3, 2, Hop, V>> r(c.paths);
        const std::vector<T>       y = r.run(as<T>(c.x), {c.frames});
        if (y.size() != c.frames / Hop * Hop * 2) {
            return 0.0; // a count that is wrong fails the bound below
        }
        return worst_db(y, c.ref);
    }

    template <std::size_t Hop>
    bool direct_at() {
        const matrix_case c = case_3x2(Hop);
        const double      a = error_3x2<float, Hop, variant<>>(c);
        const double      b = error_3x2<float, Hop, by_input_v>(c);
        const double      d = error_3x2<double, Hop, variant<>>(c);
        const double      e = error_3x2<double, Hop, by_input_v>(c);
        std::printf("%5zu  %7zu  %12.1f  %12.1f  %12.1f  %12.1f\n", Hop, c.frames / Hop * Hop, a, b, d, e);
        return a < -120.0 && b < -120.0 && d < -290.0 && e < -290.0;
    }

    void section1() {
        std::printf("1. Against the linear convolution in long double, compensated: 3 in by 2 out, paths of\n"
                    "   12 Hop + 17, none, Hop/2 - 3, 2 Hop + Hop/3, Hop and 5 Hop taps; white noise, 24 Hop + 13\n"
                    "   frames in one call. Largest error re the reference's peak, dB.\n\n");
        std::printf("  Hop   frames  float, older  float, by in  double, older double, by in\n");
        bool ok = direct_at<64>();
        ok      = direct_at<256>() && ok;
        verdict(ok, "1: within -120 dB in float and -290 dB in double, in either order of the sum");
    }


    // 2. Against fft_fir.

    template <typename S, std::size_t Hop>
    bool fft_fir_at() {
        using T                    = catenae::storage_t<S>;
        constexpr std::size_t taps = Hop; // one partition holds a hop of taps; fft_fir takes Hop + 1
        using fir_t                = catenae::fir_design<S, taps, catenae::fir_phase::any>;
        using fd_t                 = catenae::fft_fir_design<S, taps, Hop, catenae::fir_phase::any>;
        using ref_t                = catenae::fft_fir<S, 2, taps, Hop, catenae::fir_phase::any>;

        const std::vector<float>                                         h = decaying(taps, 21);
        static typename fir_t::table_type                                held;
        static typename fd_t::table_type                                 spectrum;
        static std::array<catenae::complex<double>, fd_t::workspace_size> work;
        for (std::size_t n = 0; n < taps; ++n) {
            held[n] = static_cast<T>(h[n]);
        }
        const fir_t fir  = fir_t::from_table(held, catenae::stage_latency{0.0f, 0.0f});
        const auto  made = fd_t::from_taps(fir, spectrum, work);
        if (!made) {
            return false;
        }
        const ref_t ref(*made);

        const paths_t                  paths = {h, {}, {}, h};
        rig<pfir<S, 2, 2, Hop>>        over(paths);
        rig<pfir<S, 2, 2, Hop, from_zero_v>> zero(paths);

        // The tables: path (0, 0)'s partition and path (1, 1)'s, against fft_fir_design's.
        const std::size_t bytes  = (Hop + 1) * sizeof(catenae::complex<T>);
        const bool        tables = std::memcmp(over.table.data(), spectrum.data(), bytes) == 0
                            && std::memcmp(over.table.data() + 3 * (Hop + 1), spectrum.data(), bytes) == 0;

        const std::size_t  frames = 12 * Hop;
        std::vector<float> tailed = noise(frames * 2, 22);
        std::fill(tailed.begin() + static_cast<std::ptrdiff_t>(4 * Hop * 2 + 20), tailed.end(), 0.0f);
        std::vector<float> impulse(frames * 2, 0.0f);
        impulse[2 * 5]     = 1.0f;
        impulse[2 * 9 + 1] = -1.0f;
        const struct {
            const char*        name;
            std::vector<float> x;
        } inputs[] = {{"noise", noise(frames * 2, 23)},
                      {"silence", std::vector<float>(frames * 2, 0.0f)},
                      {"negative zeros", std::vector<float>(frames * 2, -0.0f)},
                      {"noise, then silence", tailed},
                      {"two impulses", impulse}};
        bool ok = tables;
        std::printf("  %-6s %4zu  table bits %s\n", format_name(T{}), Hop, tables ? "the same" : "DIFFER");
        for (const auto& input : inputs) {
            const std::vector<T> x = as<T>(input.x);
            std::vector<typename ref_t::state>     st(1);
            std::vector<typename ref_t::workspace> ws(1);
            std::vector<T>                         want(frames * 2);
            const std::size_t wrote = ref.run(st[0], ws[0], x, want);
            over.reset();
            zero.reset();
            const std::vector<T> a = over.run(x, {frames});
            const std::vector<T> b = zero.run(x, {frames});
            std::size_t          signs = 0; // of b's differences, those between a zero and a zero
            for (std::size_t n = 0; n < std::min(b.size(), want.size()); ++n) {
                if (std::memcmp(&b[n], &want[n], sizeof(T)) != 0 && b[n] == T{} && want[n] == T{}) {
                    ++signs;
                }
            }
            const auto negative_zeros = [](const std::vector<T>& v) {
                std::size_t count = 0;
                for (const T y : v) {
                    count += y == T{} && std::signbit(y) ? 1u : 0u;
                }
                return count;
            };
            const std::size_t da = differing(a, want);
            const std::size_t db = differing(b, want);
            std::printf("  %-6s %4zu  %-20s %5zu values, %2zu of fft_fir's -0   overwrites: %zu differ   from zero: "
                        "%2zu differ, %2zu of them a zero's sign, %2zu of its own -0\n",
                        format_name(T{}), Hop, input.name, wrote * 2, negative_zeros(want), da, db, signs,
                        negative_zeros(b));
            ok = ok && wrote == frames && da == 0 && db == signs;
        }
        return ok;
    }

    void section2() {
        std::printf("2. Against catenae::fft_fir_any<S, 2, Hop, Hop>, the same Hop taps on each channel: the\n"
                    "   sketch 2 by 2 with the cross paths absent, one partition a path; 12 hops in one call.\n"
                    "   'overwrites' writes a sum's first term, 'from zero' adds it to a zeroed frame.\n\n");
        bool ok = fft_fir_at<float, 64>();
        ok      = fft_fir_at<float, 256>() && ok;
        ok      = fft_fir_at<double, 64>() && ok;
        ok      = fft_fir_at<double, 256>() && ok;
        verdict(ok, "2: the table's bits are fft_fir_design's; the output's are fft_fir's where the first term "
                    "overwrites, and differ from zero only in a zero's sign");
    }


    // 3. Splits.

    paths_t paths_2x2(std::size_t hop) {
        return {decaying(5 * hop + 9, 31), decaying(3 * hop, 32), decaying(hop / 2, 33), decaying(7 * hop + 1, 34)};
    }

    std::vector<std::vector<std::size_t>> splits_for(std::size_t hop) {
        std::vector<std::vector<std::size_t>> all = {{1}, {7}, {64}, {hop}, {hop + 1}, {3 * hop}};
        for (std::uint32_t seed = 41; seed < 45; ++seed) {
            rng                      g{seed};
            std::vector<std::size_t> sizes(400);
            for (std::size_t& s : sizes) {
                s = g.next() % (seed == 44 ? 9u : 2u * hop + 1u); // 0 among them
            }
            all.push_back(sizes);
        }
        return all;
    }

    /// The whole input in one call, and the splits that give other bits.
    template <typename Stage>
    std::size_t split_mismatches(const paths_t& paths, const std::vector<float>& x, std::size_t hop,
                                 std::vector<typename Stage::value_type>& whole) {
        using T = typename Stage::value_type;
        rig<Stage>           r(paths);
        const std::vector<T> in = as<T>(x);
        whole                   = r.run(in, {in.size() / Stage::inputs});
        std::size_t wrong       = 0;
        for (const std::vector<std::size_t>& sizes : splits_for(hop)) {
            r.reset();
            wrong += same_bits(r.run(in, sizes), whole) ? 0u : 1u;
        }
        return wrong;
    }

    template <typename S, std::size_t Hop>
    bool splits_at() {
        using T                        = catenae::storage_t<S>;
        const paths_t            paths = paths_2x2(Hop);
        const std::size_t        frames = 20 * Hop + 37;
        const std::vector<float> x      = noise(frames * 2, 35);
        const std::size_t        tried  = splits_for(Hop).size();

        std::vector<T> a;
        std::vector<T> b;
        std::vector<T> c;
        std::vector<T> d;
        std::vector<T> e;
        std::vector<T> f;
        const std::size_t wa = split_mismatches<pfir<S, 2, 2, Hop>>(paths, x, Hop, a);
        const std::size_t wb = split_mismatches<pfir<S, 2, 2, Hop, variant<Hop / 2>>>(paths, x, Hop, b);
        const std::size_t wc = split_mismatches<pfir<S, 2, 2, Hop, variant<Hop - 1>>>(paths, x, Hop, c);
        const std::size_t wd = split_mismatches<pfir<S, 2, 2, Hop, by_input_v>>(paths, x, Hop, d);
        const std::size_t we = split_mismatches<pfir<S, 2, 2, Hop, scalars_v>>(paths, x, Hop, e);
        const std::size_t wf = split_mismatches<
            pfir<S, 2, 2, Hop, variant<Hop / 2, sum_order::older_first, ring_form::scalars>>>(paths, x, Hop, f);

        long double peak = 0.0L;
        long double gap  = 0.0L;
        for (std::size_t n = 0; n < a.size(); ++n) {
            peak = std::max(peak, std::fabs(static_cast<long double>(a[n])));
            gap  = std::max(gap, std::fabs(static_cast<long double>(a[n]) - static_cast<long double>(d[n])));
        }
        const char* const name = format_name(T{});
        std::printf("  %-6s %4zu  on the completing call         %2zu of %zu splits differ\n", name, Hop, wa, tried);
        std::printf("  %-6s %4zu  spread over Hop/2 frames       %2zu of %zu splits differ   against the first: %zu "
                    "values differ\n",
                    name, Hop, wb, tried, differing(b, a));
        std::printf("  %-6s %4zu  spread over Hop - 1 frames     %2zu of %zu splits differ   against the first: %zu "
                    "values differ\n",
                    name, Hop, wc, tried, differing(c, a));
        std::printf("  %-6s %4zu  a ring of scalars              %2zu of %zu splits differ   against the first: %zu "
                    "values differ\n",
                    name, Hop, we, tried, differing(e, a));
        std::printf("  %-6s %4zu  a ring of scalars, spread      %2zu of %zu splits differ   against the first: %zu "
                    "values differ\n",
                    name, Hop, wf, tried, differing(f, a));
        std::printf("  %-6s %4zu  summed input by input          %2zu of %zu splits differ   against the first: %zu "
                    "of %zu values differ, by %.1f dB re the peak at most\n",
                    name, Hop, wd, tried, differing(d, a), a.size(),
                    gap > 0.0L ? static_cast<double>(20.0L * std::log10(gap / peak)) : -999.0);
        return wa + wb + wc + wd + we + wf == 0 && same_bits(b, a) && same_bits(c, a) && same_bits(e, a)
               && same_bits(f, a);
    }

    /// Where the spread work falls: the older terms summed on each call of 64 frames of one hop.
    template <std::size_t Spread>
    bool share_at() {
        constexpr std::size_t hop = 256;
        using stage_t             = pfir<float, 2, 2, hop, variant<Spread>>;
        rig<stage_t>             r(paths_2x2(hop));
        const std::vector<float> x = noise(64 * 2, 36);
        std::size_t              before = 0;
        std::printf("  %6zu  %5zu ", Spread, r.stage.older_terms());
        bool ok = true;
        for (std::size_t call = 1; call <= 4; ++call) {
            std::vector<float> out(stage_t::outputs_for(r.st[0], 64) * 2);
            static_cast<void>(r.stage.run(r.st[0], r.ws[0], x, out));
            const std::size_t count = call * 64;
            if (call < 4) {
                const std::size_t done = r.st[0].spread.done;
                ok                     = ok && done == r.stage.terms_due(count);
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

    void section3() {
        std::printf("3. The same bits however the input is split: 2 in by 2 out, paths of 5 Hop + 9, 3 Hop,\n"
                    "   Hop/2 and 7 Hop + 1 taps, 20 Hop + 37 frames; in one call, and in calls of 1, 7, 64,\n"
                    "   Hop, Hop + 1 and 3 Hop frames and four random runs of sizes (0 among them).\n\n");
        bool ok = splits_at<float, 64>();
        ok      = splits_at<float, 256>() && ok;
        ok      = splits_at<double, 64>() && ok;
        ok      = splits_at<double, 256>() && ok;
        std::printf("\n   Where the work falls, Hop 256 in calls of 64: the terms (products of 257 bins) each call\n"
                    "   sums; the fourth also makes 2 forward and 2 inverse transforms. Not spread, the fourth\n"
                    "   call sums all of them, the older terms and partition 0's.\n\n");
        std::printf("  spread  older     call 1     call 2     call 3     call 4 (older + partition 0)\n");
        ok = share_at<64>() && ok;
        ok = share_at<128>() && ok;
        ok = share_at<192>() && ok;
        ok = share_at<255>() && ok;
        verdict(ok, "3: every split gives the bits of one call; spread or not, and a ring of bins or of scalars, "
                    "the same bits; the share after each call is terms_due(count)");
    }


    // 4. Through a chain, and inside steady<>.

    struct room {}; // a name a chain finds the stage by

    void section4() {
        constexpr std::size_t hop = 64;
        using stage_t             = pfir<float, 2, 2, hop>;
        using design_t            = stage_t::design_type;
        std::printf("4. Through a chain: gain<float, 2> | the stage, 2 by 2, Hop 64, paths of 5 Hop + 9, 3 Hop,\n"
                    "   Hop/2 and 7 Hop + 1 taps; 1,000 frames in calls of 100, then the flush.\n\n");

        const paths_t                      paths = paths_2x2(hop);
        const auto                         taps  = typed<float>(paths);
        std::vector<design_t::bin_type>    table;
        const design_t                     design = design_of<design_t>(taps, 0, table);
        const std::size_t                  frames = 1000;
        const std::vector<float>           x      = noise(frames * 2, 51);
        std::vector<float>                 halved(x);
        for (float& v : halved) {
            v *= 0.5f;
        }

        // The bare stage over the halved input and the tail's zeros: what the chain must write.
        rig<stage_t>       bare(paths);
        std::vector<float> fed(halved);
        fed.resize((frames + bare.stage.tail_frames()) * 2, 0.0f);
        const std::vector<float> want = bare.run(fed, {fed.size() / 2});

        const auto c = catenae::chain(catenae::gain<float, 2>(0.5f, 0u)) | stage_t(design);
        using chain_t = std::remove_const_t<decltype(c)>;
        std::vector<catenae::memory_of<chain_t>> memory(1);
        std::vector<catenae::complex<float>>     ring(c.backing_sizes()[0], catenae::complex<float>{9.0f, 9.0f});
        c.reset(memory[0].state, catenae::backing<stage_t>(ring));
        std::vector<float> got;
        for (std::size_t at = 0; at < frames; at += 100) {
            std::vector<float> piece(c.outputs_for(memory[0].state, 100) * 2);
            const std::size_t  wrote =
                c.process(memory[0], catenae::span<const float>(x.data() + at * 2, 200), catenae::span<float>(piece));
            got.insert(got.end(), piece.begin(), piece.begin() + static_cast<std::ptrdiff_t>(wrote * 2));
        }
        const std::size_t processed = got.size() / 2;
        while (c.flush_remaining(memory[0].state, catenae::tail::exact) > 0) {
            std::vector<float> piece(c.max_outputs_for(1) * 2);
            const std::size_t  wrote = c.flush(memory[0], catenae::span<float>(piece), catenae::tail::exact);
            got.insert(got.end(), piece.begin(), piece.begin() + static_cast<std::ptrdiff_t>(wrote * 2));
        }
        const bool chain_ok = same_bits(got, want);
        std::printf("  chain    backing_sizes() {%zu} bins of complex<float>; input_group %zu, frame-synchronous %s\n",
                    c.backing_sizes()[0], catenae::stage_traits<chain_t>::input_group,
                    catenae::stage_traits<chain_t>::is_frame_synchronous ? "yes" : "no");
        std::printf("  chain    latency {%g, %g}, tail %zu frames; process wrote %zu frames, the flush %zu more\n",
                    static_cast<double>(c.latency().nominal), static_cast<double>(c.latency().deviation),
                    c.tail_frames(), processed, got.size() / 2 - processed);
        std::printf("  chain    against the bare stage over the halved input and %zu zeros: %zu of %zu values differ\n",
                    bare.stage.tail_frames(), differing(got, want), want.size());

        // By a name, as a chain with two of them would find each.
        const auto n  = catenae::chain(catenae::gain<float, 2>(0.5f, 0u)) | catenae::name<room>(stage_t(design));
        using named_t = std::remove_const_t<decltype(n)>;
        std::vector<catenae::memory_of<named_t>> named_memory(1);
        std::vector<catenae::complex<float>>     named_ring(n.backing_sizes()[0]);
        n.reset(named_memory[0].state, catenae::backing<room>(named_ring));
        std::vector<float> named_out(n.outputs_for(named_memory[0].state, frames) * 2);
        const std::size_t  named_wrote = n.process(named_memory[0], x, named_out);
        named_out.resize(named_wrote * 2);
        const bool named_ok =
            named_wrote == frames / hop * hop && std::memcmp(named_out.data(), want.data(), named_out.size() * 4) == 0;
        std::printf("  named    catenae::name<room>(stage), reset with backing<room>(ring): %zu frames, %s\n",
                    named_wrote, named_ok ? "the same bits" : "OTHER BITS");

        // Inside steady<>: frame-synchronous, Hop - 1 frames later.
        const auto s   = catenae::chain(catenae::gain<float, 2>(0.5f, 0u)) | catenae::steady{stage_t(design)};
        using steady_t = std::remove_const_t<decltype(s)>;
        std::vector<catenae::memory_of<steady_t>> steady_memory(1);
        std::vector<catenae::complex<float>>      steady_ring(s.backing_sizes()[0], catenae::complex<float>{9.0f, 9.0f});
        s.reset(steady_memory[0].state, catenae::backing<stage_t>(steady_ring));
        std::vector<float> even;
        bool               counts = true;
        for (std::size_t at = 0; at < frames; at += 40) {
            std::vector<float> piece(40 * 2);
            const std::size_t  wrote = s.process(steady_memory[0], catenae::span<const float>(x.data() + at * 2, 80),
                                                 catenae::span<float>(piece));
            counts                   = counts && wrote == 40;
            even.insert(even.end(), piece.begin(), piece.end());
        }
        std::size_t late = 0; // even[n] is want[n - (hop - 1)], and silence before
        for (std::size_t n = 0; n < frames; ++n) {
            for (std::size_t ch = 0; ch < 2; ++ch) {
                const float w = n >= hop - 1 ? want[(n - (hop - 1)) * 2 + ch] : 0.0f;
                late += std::memcmp(&even[n * 2 + ch], &w, 4) != 0 ? 1u : 0u;
            }
        }
        std::printf("  steady   backing_sizes() {%zu}; input_group %zu, frame-synchronous %s; latency {%g, %g}\n",
                    s.backing_sizes()[0], catenae::stage_traits<steady_t>::input_group,
                    catenae::stage_traits<steady_t>::is_frame_synchronous ? "yes" : "no",
                    static_cast<double>(s.latency().nominal), static_cast<double>(s.latency().deviation));
        std::printf("  steady   calls of 40 frames each wrote 40: %s; against the bare stage %zu frames later: %zu "
                    "of %zu values differ\n",
                    counts ? "yes" : "NO", hop - 1, late, frames * 2);
        verdict(chain_ok && named_ok && counts && late == 0,
                "4: the chain, a name and steady<> take the stage and its backing of complex<float>, with the "
                "bare stage's bits");
    }


    // 5. The generic harness.

    template <typename Stage>
    bool harness_over(const char* what, const Stage& stage, bool exact = true) {
        const ::testing::AssertionResult results[] = {
            catenae_test::reset_ignores_storage(stage), catenae_test::counts_are_exact(stage),
            catenae_test::arrival_numbers_hold(stage, exact), catenae_test::splitting_is_bit_exact(stage)};
        const char* const names[] = {"reset_ignores_storage", "counts_are_exact", "arrival_numbers_hold",
                                     "splitting_is_bit_exact"};
        bool ok = true;
        std::printf("  %-44s", what);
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
    bool harness_at(const char* what) {
        using design_t = typename Stage::design_type;
        const paths_t  paths = Stage::inputs == 1
                                   ? paths_t{decaying(5 * Stage::hop + 9, 31)}
                                   : paths_2x2(Stage::hop);
        const auto     taps  = typed<typename Stage::value_type>(paths);
        std::vector<typename Stage::bin_type> table;
        const design_t design = design_of<design_t>(taps, 0, table);
        return harness_over(what, Stage(design));
    }

    void section5() {
        std::printf("5. The generic harness (tests/support/catenae_test/harness.h) over the stage, its paths\n"
                    "   section 3's: reset_ignores_storage, counts_are_exact, arrival_numbers_hold (exact),\n"
                    "   splitting_is_bit_exact, in that order.\n\n");
        bool ok = harness_at<pfir<float, 2, 2, 16>>("float, 2 by 2, Hop 16");
        ok      = harness_at<pfir<float, 2, 2, 64>>("float, 2 by 2, Hop 64") && ok;
        ok      = harness_at<pfir<double, 2, 2, 64>>("double, 2 by 2, Hop 64") && ok;
        ok      = harness_at<pfir<float, 1, 1, 64>>("float, mono, Hop 64") && ok;
        ok      = harness_at<pfir<float, 2, 2, 64, variant<32>>>("float, 2 by 2, Hop 64, spread over 32") && ok;
        ok      = harness_at<pfir<float, 2, 2, 64, variant<63>>>("float, 2 by 2, Hop 64, spread over 63") && ok;
        ok      = harness_at<pfir<float, 2, 2, 64, scalars_v>>("float, 2 by 2, Hop 64, a ring of scalars") && ok;
        ok      = harness_at<pfir<float, 2, 2, 64, by_input_v>>("float, 2 by 2, Hop 64, input by input") && ok;
        ok      = harness_at<pfir<float, 2, 2, 12>>("float, 2 by 2, Hop 12 (2 Hop = 8 x 3)") && ok;
        ok      = harness_at<pfir<float, 2, 2, 20>>("float, 2 by 2, Hop 20 (2 Hop = 8 x 5)") && ok;
        ok      = harness_at<pfir<double, 2, 2, 60>>("double, 2 by 2, Hop 60 (2 Hop = 8 x 15)") && ok;
        {
            using stage_t  = pfir<float, 2, 2, 16>;
            using design_t = stage_t::design_type;
            const auto     taps = typed<float>(paths_2x2(16));
            std::vector<design_t::bin_type> table;
            const design_t design = design_of<design_t>(taps, 0, table);
            ok = harness_over("chain: gain | stage, Hop 16",
                              catenae::chain(catenae::gain<float, 2>(0.5f, 0u)) | stage_t(design))
                 && ok;
            ok = harness_over("chain: gain | steady{stage}, Hop 16",
                              catenae::chain(catenae::gain<float, 2>(0.5f, 0u)) | catenae::steady{stage_t(design)})
                 && ok;
        }
        verdict(ok, "5: the four generic tests pass over the stage, its variants and its chains, each backing "
                    "filled as the state is");
    }


    // 6. set_design between calls.

    /// A's bits against the old design's before the hop that completes after the exchange, and
    /// the new design's from it on.
    template <typename Stage>
    bool exchange_at(const char* what) {
        constexpr std::size_t hop = Stage::hop;
        using T                   = typename Stage::value_type;
        const paths_t first  = {decaying(3 * hop + 5, 61), decaying(hop, 62), {}, decaying(2 * hop, 63)};
        const paths_t second = {decaying(hop / 2, 64), {}, decaying(9 * hop + 3, 65), decaying(6 * hop, 66)};
        const std::size_t    frames = 30 * hop;
        const std::vector<T> x      = as<T>(noise(frames * 2, 67));
        rig<Stage>           was(first, 10);
        rig<Stage>           now(second, 10);
        rig<Stage>           a(first, 10);
        const std::vector<T> old_out = was.run(x, {50});
        const std::vector<T> new_out = now.run(x, {50});
        // 14 calls of 50 frames, then the new design: 700 frames in, mid-hop.
        const std::size_t at = 700;
        std::vector<T>    head(x.begin(), x.begin() + static_cast<std::ptrdiff_t>(at * 2));
        std::vector<T>    rest(x.begin() + static_cast<std::ptrdiff_t>(at * 2), x.end());
        std::vector<T>    got = a.run(head, {50});
        a.stage.set_design(now.stage.design());
        const std::vector<T> more = a.run(rest, {50});
        got.insert(got.end(), more.begin(), more.end());
        const std::size_t seam  = at / hop * hop; // the first frame of the hop that completes after it
        std::size_t       early = 0;
        std::size_t       late  = 0;
        for (std::size_t n = 0; n < got.size(); ++n) {
            const std::vector<T>& want = n < seam * 2 ? old_out : new_out;
            (n < seam * 2 ? early : late) += std::memcmp(&got[n], &want[n], sizeof(T)) != 0 ? 1u : 0u;
        }
        std::printf("  %-40s before frame %zu: %zu differ from the old design's; from it on: %zu differ from "
                    "the new design's\n",
                    what, seam, early, late);
        return got.size() == old_out.size() && early == 0 && late == 0;
    }

    void section6() {
        std::printf("6. set_design between calls. (a) 2 by 2, Hop 64, calls of 50 frames; an old design of 4, 1,\n"
                    "   0 and 2 partitions and a new one of 1, 0, 10 and 6, each state's ring bound for 10; the\n"
                    "   new design set after 700 frames, 60 frames into a hop. Against a stage that ran the old\n"
                    "   design from its reset, and one that ran the new.\n\n");
        bool ok = exchange_at<pfir<float, 2, 2, 64>>("float, on the completing call");
        ok      = exchange_at<pfir<double, 2, 2, 64>>("double, on the completing call") && ok;
        ok      = exchange_at<pfir<float, 2, 2, 64, variant<32>>>("float, spread over 32 frames") && ok;
        ok      = exchange_at<pfir<float, 2, 2, 64, variant<63>>>("float, spread over 63 frames") && ok;
        ok      = exchange_at<pfir<float, 2, 2, 64, scalars_v>>("float, a ring of scalars") && ok;

        // What the spread stage's latch does not see: a table written again in place, and its
        // design set again, with no call since another design was set.
        std::size_t unseen_spread = 0;
        std::size_t unseen_later  = 0;
        std::size_t unseen_whole  = 0;
        {
            constexpr std::size_t hop = 64;
            const paths_t            a = {decaying(4 * hop, 74)};
            const paths_t            b = {decaying(2 * hop, 75)};
            const paths_t            c = {decaying(4 * hop, 76)};
            const std::vector<float> x = noise(10 * hop, 77);
            const std::vector<float> head(x.begin(), x.begin() + 5 * hop + 40);
            const std::vector<float> rest(x.begin() + 5 * hop + 40, x.end());
            const auto rewritten = [&](auto& r, auto& other, auto& want) {
                std::vector<float> y    = r.run(head, {8}); // 40 frames into hop 5
                const auto         mine = r.stage.design();
                r.stage.set_design(other.stage.design());
                std::copy(want.table.begin(), want.table.end(), r.table.begin()); // the new response, in place
                r.stage.set_design(mine);
                const std::vector<float> more = r.run(rest, {8});
                y.insert(y.end(), more.begin(), more.end());
                return y;
            };
            using spread_t = pfir<float, 1, 1, hop, variant<32>>;
            using whole_t  = pfir<float, 1, 1, hop>;
            rig<spread_t>            r(a, 4), other(b, 4), want(c, 4);
            rig<whole_t>             rw(a, 4), otherw(b, 4), wantw(c, 4);
            const std::vector<float> ref  = want.run(x, {8});
            const std::vector<float> got  = rewritten(r, other, want);
            const std::vector<float> gotw = rewritten(rw, otherw, wantw);
            for (std::size_t n = 5 * hop; n < got.size(); ++n) {
                const bool differs = std::memcmp(&got[n], &ref[n], 4) != 0;
                (n < 6 * hop ? unseen_spread : unseen_later) += differs ? 1u : 0u;
                unseen_whole += std::memcmp(&gotw[n], &ref[n], 4) != 0 ? 1u : 0u;
            }
            std::printf("\n   A table written again in place: mono, 4 partitions, 40 frames into hop 5 a design of another\n"
                        "   table set, the first table rewritten with a new response and its design set again, no call\n"
                        "   between. Against the new response's stage, from hop 5 on: on the completing call %zu values\n"
                        "   differ; spread over 32 frames %zu of hop 5's %zu differ, and %zu after it.\n",
                        unseen_whole, unseen_spread, hop, unseen_later);
            ok = ok && unseen_whole == 0 && unseen_later == 0;
        }

        // Held to the bound: a design of 7 partitions over a ring bound for 3.
        {
            constexpr std::size_t hop = 64;
            using stage_t             = pfir<float, 1, 1, hop>;
            const std::vector<float>  h = decaying(7 * hop, 68);
            const std::vector<float>  x = noise(20 * hop, 69);
            rig<stage_t>              small(paths_t{std::vector<float>(h.begin(), h.begin() + 3 * hop)}, 3);
            rig<stage_t>              large(paths_t{h}, 7);
            rig<stage_t>              held(paths_t{std::vector<float>(h.begin(), h.begin() + 3 * hop)}, 3);
            held.stage.set_design(large.stage.design()); // 7 partitions, the state's ring bound for 3
            const std::vector<float> cut  = small.run(x, {x.size()});
            const std::vector<float> got  = held.run(x, {x.size()});
            const bool               same = same_bits(got, cut);
            std::printf("\n   Held to the bound: a state bound for 3 spectra, then a design of 7 partitions: against\n"
                        "   the response cut to 3 Hop taps, %zu of %zu values differ; backing_size() is then %zu\n"
                        "   where the state was bound with %zu.\n",
                        differing(got, cut), cut.size(), held.stage.backing_size(), held.ring.size());
            ok = ok && same;
        }

        // (b) The step, and a crossfade of one hop.
        constexpr std::size_t hop = 256;
        using stage_t             = pfir<float, 1, 1, hop>;
        const std::size_t taps    = 24000; // 0.5 s at 48 kHz
        const std::size_t frames  = 4 * 48000 / hop * hop;
        rig<stage_t>             was(paths_t{decaying(taps, 71)});
        rig<stage_t>             now(paths_t{decaying(taps, 72)});
        const std::vector<float> x  = pinkish(frames, 73);
        const std::vector<float> yo = was.run(x, {frames});
        const std::vector<float> yn = now.run(x, {frames});
        const std::size_t from      = (taps / hop + 2) * hop; // both tails full
        double            so = 0.0, sn = 0.0, inc = 0.0, inc_max = 0.0;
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
        // Every hop's first frame an exchange: old before it, new from it (part a), or faded.
        double      step = 0.0, step_max = 0.0, seam = 0.0, seam_max = 0.0, fade_inc = 0.0, fade_max = 0.0, mid = 0.0;
        std::size_t seams = 0, mids = 0, fades = 0;
        for (std::size_t n0 = from; n0 + hop <= frames; n0 += hop) {
            const double d = static_cast<double>(yn[n0]) - static_cast<double>(yo[n0]);
            const double j = static_cast<double>(yn[n0]) - static_cast<double>(yo[n0 - 1]);
            step += d * d;
            step_max = std::max(step_max, std::fabs(d));
            seam += j * j;
            seam_max = std::max(seam_max, std::fabs(j));
            ++seams;
            double before = static_cast<double>(yo[n0 - 1]);
            for (std::size_t n = 0; n <= hop && n0 + n < frames; ++n) { // z, and its first frame after
                const double w = n < hop ? static_cast<double>(n) / static_cast<double>(hop) : 1.0;
                const double z = (1.0 - w) * static_cast<double>(yo[n0 + n]) + w * static_cast<double>(yn[n0 + n]);
                const double i = z - before;
                fade_inc += i * i;
                fade_max = std::max(fade_max, std::fabs(i));
                ++fades;
                before = z;
                if (n >= 3 * hop / 8 && n < 5 * hop / 8) {
                    mid += z * z;
                    ++mids;
                }
            }
        }
        const auto db = [](double v, double re) { return 20.0 * std::log10(v / re); };
        std::printf("\n   (b) Mono, Hop %zu, float; two responses of %zu taps (0.5 s at 48 kHz, noise falling 60 dB,\n"
                    "   %zu partitions each); %zu frames of noise falling 3 dB an octave; an exchange at each of\n"
                    "   %zu hop boundaries once both tails are full. dB re the old output's RMS.\n\n",
                    hop, taps, static_cast<std::size_t>(was.stage.design().longest_partitions()), frames, seams);
        std::printf("  the new output's RMS                                     %7.2f dB\n", db(rms_new, rms_old));
        std::printf("  the old output's change from one frame to the next       %7.2f dB RMS, %7.2f dB at most\n",
                    db(rms_inc, rms_old), db(inc_max, rms_old));
        std::printf("  exchange: the new output less the old at the first frame %7.2f dB RMS, %7.2f dB at most\n",
                    db(std::sqrt(step / static_cast<double>(seams)), rms_old), db(step_max, rms_old));
        std::printf("  exchange: the change across the seam                     %7.2f dB RMS, %7.2f dB at most\n",
                    db(std::sqrt(seam / static_cast<double>(seams)), rms_old), db(seam_max, rms_old));
        std::printf("  crossfade: a frame's change over the faded hop           %7.2f dB RMS, %7.2f dB at most\n",
                    db(std::sqrt(fade_inc / static_cast<double>(fades)), rms_old), db(fade_max, rms_old));
        const double mean = std::sqrt(0.5 * (rms_old * rms_old + rms_new * rms_new));
        std::printf("  crossfade: the level over the hop's middle quarter       %7.2f dB re the mean of the two "
                    "outputs' powers\n",
                    db(std::sqrt(mid / static_cast<double>(mids)), mean));
        const std::size_t terms = was.stage.design().terms();
        std::printf("\n   The faded hop's work, as products of bins: an ordinary hop %zu x %zu = %zu and %zu inverse\n"
                    "   transform; the faded hop both sums, %zu, and %zu inverse transforms, with 2 multiplies\n"
                    "   and an add a frame an output for the fade; the forward transforms are the ring's, once.\n"
                    "   True stereo with four such paths: %zu against %zu, and 2 inverse transforms against 4.\n",
                    terms, hop + 1, terms * (hop + 1), std::size_t{1}, 2 * terms * (hop + 1), std::size_t{2},
                    4 * terms * (hop + 1), 8 * terms * (hop + 1));
        const double step_db = db(std::sqrt(step / static_cast<double>(seams)), rms_old);
        const double fade_db = db(std::sqrt(fade_inc / static_cast<double>(fades)), rms_old);
        const double mid_db  = db(std::sqrt(mid / static_cast<double>(mids)), mean);
        std::printf("\n");
        verdict(ok && step_db > 0.0 && fade_db < db(rms_inc, rms_old) + 1.0 && mid_db < -2.5 && mid_db > -3.5,
                "6: from the hop that completes after it, a new design's bits are those of a stage that had it "
                "from its reset; the exchange steps by more than the output's RMS, a linear fade of one hop "
                "changes no faster than the output does and dips about 3 dB");
        std::printf("%s: 6: the spread stage's partial sums outlive a table rewritten in place and set again with no "
                    "call between (%zu values of one hop)\n\n",
                    unseen_spread != 0 ? "FINDING" : "NOT SEEN", unseen_spread);
    }


    // 7. Memory.

    template <typename S, std::size_t In, std::size_t Out, std::size_t Hop>
    bool memory_at() {
        using T        = catenae::storage_t<S>;
        using stage_t  = pfir<S, In, Out, Hop>;
        using spread_t = pfir<S, In, Out, Hop, variant<Hop / 2>>;
        using design_t = typename stage_t::design_type;
        std::printf("  %-6s %zu by %zu  %4zu  design %3zu B  state %6zu B  state, spread %6zu B  workspace %5zu B\n",
                    format_name(T{}), In, Out, Hop, sizeof(design_t), sizeof(typename stage_t::state),
                    sizeof(typename spread_t::state), sizeof(typename stage_t::workspace));
        bool ok = true;
        for (const double seconds : {0.25, 0.5, 2.0, 10.0}) {
            const auto          taps = static_cast<std::size_t>(seconds * 48000.0);
            std::vector<std::vector<T>> h(In * Out, as<T>(noise(taps, 81, 0.001f)));
            std::vector<typename design_t::bin_type> table;
            const design_t    design = design_of<design_t>(h, 0, table);
            const stage_t     stage(design);
            const std::size_t ring  = stage.backing_size() * sizeof(typename stage_t::backing_value);
            const std::size_t bytes = design.table().size() * sizeof(typename design_t::bin_type);
            std::printf("         %5.2f s  %6zu taps  %4u partitions   backing %10zu B   table %10zu B\n", seconds,
                        taps, design.longest_partitions(), ring, bytes);
            ok = ok && stage.backing_size() == stage_t::backing_size_for(design_t::partitions_for(taps))
                 && design.table().size() == design_t::table_size_for(taps) && table.size() == design.table().size();
        }
        return ok;
    }

    void section7() {
        std::printf("7. Memory, by sizeof and by backing_size(): one path (1 by 1) and true stereo (2 by 2), each\n"
                    "   path's response of the length given at 48 kHz, most_partitions the response's own.\n"
                    "   The backing is backing_size() x sizeof(complex<S>); the table, table().size() x the same.\n\n");
        bool ok = memory_at<float, 1, 1, 128>();
        ok      = memory_at<float, 1, 1, 480>() && ok;
        ok      = memory_at<float, 1, 1, 512>() && ok;
        ok      = memory_at<float, 2, 2, 128>() && ok;
        ok      = memory_at<float, 2, 2, 480>() && ok;
        ok      = memory_at<float, 2, 2, 512>() && ok;
        ok      = memory_at<double, 1, 1, 128>() && ok;
        ok      = memory_at<double, 1, 1, 480>() && ok;
        ok      = memory_at<double, 1, 1, 512>() && ok;
        ok      = memory_at<double, 2, 2, 128>() && ok;
        ok      = memory_at<double, 2, 2, 480>() && ok;
        ok      = memory_at<double, 2, 2, 512>() && ok;
        std::printf("\n");
        verdict(ok, "7: backing_size() and the table's length are what the static functions give from the taps");
    }


    // 8. The lengths past the powers of two.

    void section8() {
        std::printf("8. Hops whose transform is 2^k times 3, 5 or 15: fft_accepts_constant<S>(2 Hop) is %s, %s\n"
                    "   and %s for 192, 320 and 960 in float and %s, %s and %s in double. Section 1's matrix and\n"
                    "   section 3's splits at those hops. The designer's 1/Hop is then a division that rounds.\n\n",
                    catenae::fft_accepts_constant<float>(192) ? "true" : "false",
                    catenae::fft_accepts_constant<float>(320) ? "true" : "false",
                    catenae::fft_accepts_constant<float>(960) ? "true" : "false",
                    catenae::fft_accepts_constant<double>(192) ? "true" : "false",
                    catenae::fft_accepts_constant<double>(320) ? "true" : "false",
                    catenae::fft_accepts_constant<double>(960) ? "true" : "false");
        std::printf("  Hop   frames  float, older  float, by in  double, older double, by in\n");
        bool ok = direct_at<96>();
        ok      = direct_at<160>() && ok;
        ok      = direct_at<480>() && ok;
        std::printf("\n");
        ok = splits_at<float, 480>() && ok;
        ok = splits_at<double, 480>() && ok;
        ok = splits_at<float, 96>() && ok;
        ok = splits_at<float, 160>() && ok;
        verdict(ok, "8: at hops of 96, 160 and 480 the stage holds section 1's bounds and section 3's bits");
    }


    // 9. The designer.

    // A view whose length is a run-time number is made as a table_view is, never from a temporary.
    static_assert(!std::is_constructible<sketch::sized_table_view<float>, std::array<float, 4>&&>::value,
                  "a temporary array is refused");
    static_assert(!std::is_constructible<sketch::sized_table_view<float>, const std::array<float, 4>&&>::value,
                  "a temporary array of consts is refused");
    static_assert(std::is_constructible<sketch::sized_table_view<float>, const std::array<float, 4>&>::value,
                  "an lvalue array is viewed");
    static_assert(std::is_constructible<sketch::sized_table_view<float>, catenae::span<float>>::value,
                  "storage the caller wrote is viewed");
    static_assert(!std::is_convertible<catenae::span<float>, sketch::sized_table_view<float>>::value,
                  "and only explicitly");

    // A table in ROM, its design a constant: one path of one partition at Hop 2, whose three bins
    // are its taps {1, 0.5} over the transform of 4, times 1/2.
    constexpr std::array<catenae::complex<float>, 3> k_rom = {{{0.75f, 0.0f}, {0.5f, -0.25f}, {0.25f, 0.0f}}};
    constexpr auto k_rom_design =
        sketch::partitioned_fir_design<float, 1, 1, 2>::from_table(k_rom, std::array<std::uint32_t, 1>{{1u}}, 1u);
    static_assert(k_rom_design.longest_partitions() == 1 && k_rom_design.table().size() == 3,
                  "a design from a constant table is a constant");

    template <typename S>
    bool designer_at() {
        constexpr std::size_t hop = 64;
        using T                   = catenae::storage_t<S>;
        using design_t            = sketch::partitioned_fir_design<S, 2, 2, hop>;
        using bin_t               = typename design_t::bin_type;
        using spec_t              = typename design_t::spec_type;
        const char* const name    = format_name(T{});
        std::vector<catenae::complex<double>> work_storage(design_t::workspace_size);
        const catenae::span<catenae::complex<double>, design_t::workspace_size> work(work_storage.data(),
                                                                                  work_storage.size());
        const std::vector<T> h  = as<T>(decaying(5 * hop + 9, 91)); // 6 partitions
        const std::vector<T> g  = as<T>(decaying(2 * hop, 92));     // 2 partitions
        const bin_t          mark{T{123.0f}, T{-321.0f}};
        const auto untouched = [&](const std::vector<bin_t>& t) {
            for (const bin_t& b : t) {
                if (std::memcmp(&b, &mark, sizeof b) != 0) {
                    return false;
                }
            }
            return true;
        };
        const auto words = [](const catenae::expected<design_t, catenae::status>& made) {
            return made ? "made" : catenae::status_words(made.error());
        };
        bool ok = true;

        // The refusals.
        const spec_t good = spec_t{}.with_response(0, 0, h).with_response(1, 1, g).with_most_partitions(6);
        {
            std::vector<bin_t> table(design_t::table_size_for(h.size()), mark);
            std::vector<T>     bad = h;
            bad[70]                = std::numeric_limits<T>::quiet_NaN();
            const auto a           = design_t::from_spec(good.with_response(0, 0, bad), table, work);
            const bool a_clean     = untouched(table);
            bad[70]                = std::numeric_limits<T>::infinity();
            const auto b           = design_t::from_spec(good.with_response(1, 0, bad), table, work);
            const bool b_clean     = untouched(table);
            const auto c           = design_t::from_spec(good.with_most_partitions(5), table, work);
            const bool c_clean     = untouched(table);
            std::vector<bin_t> shorter(design_t::table_size_for(h.size()) - 1, mark);
            const auto d       = design_t::from_spec(good, shorter, work);
            const bool d_clean = untouched(shorter);
            std::vector<T> huge(hop, std::numeric_limits<T>::max());
            const auto e = design_t::from_spec(spec_t{}.with_response(0, 0, huge).with_most_partitions(1), table, work);
            const auto f = design_t::from_spec(good, table, work);
            std::vector<bin_t> none;
            const auto         s = design_t::from_spec(spec_t{}, none, work);
            std::printf("  %-6s a tap that is NaN                      %s; table %s\n", name, words(a),
                        a_clean ? "untouched" : "WRITTEN");
            std::printf("  %-6s a tap that is infinite                 %s; table %s\n", name, words(b),
                        b_clean ? "untouched" : "WRITTEN");
            std::printf("  %-6s most_partitions 5, the longest path 6  %s; table %s\n", name, words(c),
                        c_clean ? "untouched" : "WRITTEN");
            std::printf("  %-6s a table one bin short                  %s; table %s\n", name, words(d),
                        d_clean ? "untouched" : "WRITTEN");
            std::printf("  %-6s 64 taps of the format's largest value  %s\n", name, words(e));
            const bool e_as_expected = std::is_same<T, float>::value ? static_cast<bool>(e)
                                                                     : !e && e.error() == catenae::status::out_of_range;
            std::printf("  %-6s the spec, a table of table_size_for()  %s\n", name, words(f));
            std::printf("  %-6s partitioned_fir_spec{}, no table       %s", name, words(s));
            if (s) {
                std::printf(": %u partitions, a ring of %zu bins\n", s->longest_partitions(),
                            pfir<S, 2, 2, hop>(*s).backing_size());
            }
            else {
                std::printf("\n");
            }
            ok = ok && !a && a.error() == catenae::status::invalid_argument && a_clean && !b
                 && b.error() == catenae::status::invalid_argument && b_clean && !c
                 && c.error() == catenae::status::out_of_range && c_clean && !d
                 && d.error() == catenae::status::out_of_range && d_clean && e_as_expected && f && s;
        }

        // What it writes: each path's own partitions, and nothing else.
        std::vector<bin_t> table(design_t::table_size_for(h.size()), mark);
        const auto         made = design_t::from_spec(good, table, work);
        if (!made) {
            return false;
        }
        const std::size_t bins    = hop + 1;
        const std::size_t longest = made->longest_partitions();
        std::size_t       written = 0;
        for (const bin_t& b : table) {
            written += std::memcmp(&b, &mark, sizeof b) != 0 ? 1u : 0u;
        }
        std::size_t unreal = 0;
        for (std::size_t path = 0; path < 4; ++path) {
            for (std::size_t p = 0; p < made->counts()[path]; ++p) {
                const bin_t* const at = table.data() + (path * longest + p) * bins;
                unreal += at[0].im != T{} ? 1u : 0u;
                unreal += at[bins - 1].im != T{} ? 1u : 0u;
            }
        }
        std::printf("  %-6s paths of 6, 0, 0 and 2 partitions: %zu double transforms of %zu; %zu of the table's %zu "
                    "bins written (%zu x %zu), the rest as they were\n",
                    name, made->terms(), 2 * hop, written, table.size(), made->terms(), bins);
        std::printf("  %-6s DC and Nyquist bins with an imaginary part that is not zero: %zu of %zu\n", name, unreal,
                    2 * made->terms());
        ok = ok && written == made->terms() * bins && unreal == 0;

        // A partition's bins are its own taps' alone: the response whole, against each hop of
        // its taps designed as a response of one partition.
        std::size_t apart = 0;
        for (std::size_t p = 0; p < 6; ++p) {
            const std::size_t  n = std::min(hop, h.size() - p * hop);
            std::vector<bin_t> one(design_t::table_size(1), mark);
            const auto         piece = design_t::from_spec(
                spec_t{}.with_response(0, 0, catenae::span<const T>(h.data() + p * hop, n)).with_most_partitions(1), one,
                work);
            apart += !piece || std::memcmp(one.data(), table.data() + p * bins, bins * sizeof(bin_t)) != 0 ? 1u : 0u;
        }
        // The response followed by zeros to 8 hops: its first six partitions, and two of zeros.
        std::vector<T> padded = h;
        padded.resize(8 * hop, T{});
        std::vector<bin_t> wide(design_t::table_size(8), mark);
        const auto         more = design_t::from_spec(good.with_response(0, 0, padded).with_most_partitions(8), wide, work);
        std::size_t        moved = 0;
        std::size_t        nonzero = 0;
        std::size_t        negative = 0;
        if (more) {
            for (std::size_t p = 0; p < 6; ++p) {
                moved += std::memcmp(wide.data() + p * bins, table.data() + p * bins, bins * sizeof(bin_t)) != 0 ? 1u : 0u;
            }
            for (std::size_t k = 6 * bins; k < 8 * bins; ++k) {
                nonzero += wide[k].re != T{} || wide[k].im != T{} ? 1u : 0u;
                negative += (std::signbit(wide[k].re) ? 1u : 0u) + (std::signbit(wide[k].im) ? 1u : 0u);
            }
        }
        // A longer most_partitions: the same table, a longer ring.
        std::vector<bin_t> again(table.size(), mark);
        const auto         longer = design_t::from_spec(good.with_most_partitions(40), again, work);
        const bool         same_table = longer && std::memcmp(again.data(), table.data(), table.size() * sizeof(bin_t)) == 0;
        std::printf("  %-6s each of the 6 partitions against its hop of taps designed alone: %zu differ\n", name, apart);
        std::printf("  %-6s the response and zeros to 8 Hop: %u partitions; the first 6 differ in %zu; of the last "
                    "2's %zu bins, %zu are not zero and %zu parts are -0\n",
                    name, more ? more->longest_partitions() : 0u, moved, 2 * bins, nonzero, negative);
        std::printf("  %-6s most_partitions 40 for the same response: table bits %s; backing_size() %zu against "
                    "%zu\n",
                    name, same_table ? "the same" : "DIFFER", longer ? pfir<S, 2, 2, hop>(*longer).backing_size() : 0u,
                    pfir<S, 2, 2, hop>(*made).backing_size());
        // from_table over the table from_spec wrote.
        const design_t viewed = design_t::from_table(
            sketch::sized_table_view<bin_t>(catenae::span<bin_t>(table)), made->counts(), made->most_partitions());
        std::printf("  %-6s from_table over that table, counts and most_partitions: %s\n", name,
                    viewed.same_as(*made) ? "the same design" : "ANOTHER DESIGN");
        std::printf("  %-6s sizeof the design %zu B; the designer's workspace %zu complex<double>, %zu B\n\n", name,
                    sizeof(design_t), design_t::workspace_size,
                    design_t::workspace_size * sizeof(catenae::complex<double>));
        return ok && apart == 0 && more && moved == 0 && nonzero == 0 && same_table && viewed.same_as(*made);
    }

    void section9() {
        std::printf("9. The designer, 2 by 2 at Hop 64: path (0, 0) of 5 Hop + 9 taps, path (1, 1) of 2 Hop, the\n"
                    "   others absent, most_partitions 6 unless given.\n\n");
        bool ok = designer_at<float>();
        ok      = designer_at<double>() && ok;
        std::printf("  Its cost is one double transform of 2 Hop a partition a path: 0.5 s mono at Hop 256, %zu;\n"
                    "  2 s true stereo at Hop 512, %zu; 10 s true stereo at Hop 128, %zu.\n\n",
                    sketch::partitioned_fir_design<float, 1, 1, 256>::partitions_for(24000),
                    4 * sketch::partitioned_fir_design<float, 2, 2, 512>::partitions_for(96000),
                    4 * sketch::partitioned_fir_design<float, 2, 2, 128>::partitions_for(480000));
        verdict(ok, "9: the designer refuses what it must and writes nothing then (a bin that does not fit can "
                    "arise in double alone); a partition's bins are its own taps' alone; most_partitions moves no "
                    "bit of the table");
    }


    // 10. A value that is not finite.

    /// The hops, from `first` on, in which output `o` holds a value that is not finite.
    template <typename T>
    std::vector<std::size_t> spoiled(const std::vector<T>& y, std::size_t hop, std::size_t o, std::size_t* frames) {
        std::vector<std::size_t> hops;
        *frames = 0;
        for (std::size_t k = 0; k * hop * 2 < y.size(); ++k) {
            std::size_t bad = 0;
            for (std::size_t n = 0; n < hop; ++n) {
                bad += sketch::is_finite(y[(k * hop + n) * 2 + o]) ? 0u : 1u;
            }
            if (bad != 0) {
                hops.push_back(k);
                *frames += bad;
            }
        }
        return hops;
    }

    std::string list(const std::vector<std::size_t>& hops) {
        if (hops.empty()) {
            return "none";
        }
        const bool run = hops.back() - hops.front() + 1 == hops.size();
        std::string s  = std::to_string(hops.front());
        if (hops.size() > 1 && run) {
            s += " to " + std::to_string(hops.back());
        }
        else {
            for (std::size_t k = 1; k < hops.size(); ++k) {
                s += ", " + std::to_string(hops[k]);
            }
        }
        return s + " (" + std::to_string(hops.size()) + ")";
    }

    template <typename Stage>
    bool nonfinite_at(const char* what) {
        constexpr std::size_t hop = Stage::hop;
        using T                   = typename Stage::value_type;
        // Paths of 3, 5, 0 and 2 partitions: (0, 0), (0, 1), (1, 0), (1, 1).
        const paths_t     paths  = {decaying(3 * hop, 101), decaying(5 * hop - 7, 102), {}, decaying(2 * hop, 103)};
        const std::size_t frames = 24 * hop;
        bool              ok     = true;
        for (const std::size_t channel : {std::size_t{0}, std::size_t{1}}) {
            for (const bool infinite : {false, true}) {
                std::vector<T> x = as<T>(noise(frames * 2, 104));
                x[(6 * hop + 10) * 2 + channel] =
                    infinite ? std::numeric_limits<T>::infinity() : std::numeric_limits<T>::quiet_NaN();
                rig<Stage>           r(paths);
                const std::vector<T> y = r.run(x, {50});
                std::size_t          f0 = 0;
                std::size_t          f1 = 0;
                const auto           h0 = spoiled(y, hop, 0, &f0);
                const auto           h1 = spoiled(y, hop, 1, &f1);
                std::printf("  %-28s %s in channel %zu, hop 6: output 0 hops %-14s output 1 hops %-14s\n", what,
                            infinite ? "inf" : "NaN", channel, list(h0).c_str(), list(h1).c_str());
                const std::size_t want0 = channel == 0 ? 4u : 0u; // P + 1
                const std::size_t want1 = channel == 0 ? 6u : 3u;
                ok = ok && h0.size() == want0 && h1.size() == want1 && f0 == want0 * hop && f1 == want1 * hop
                     && (h0.empty() || h0.front() == 6) && !h1.empty() && h1.front() == 6;
            }
        }
        return ok;
    }

    void section10() {
        std::printf("10. A value that is not finite, at frame 6 Hop + 10 of one input channel: 2 by 2, Hop 64,\n"
                    "    paths (0, 0), (0, 1), (1, 0) and (1, 1) of 3, 5, 0 and 2 partitions; calls of 50 frames.\n"
                    "    The hops in which an output holds a value that is not finite, and how many.\n\n");
        bool ok = nonfinite_at<pfir<float, 2, 2, 64>>("float");
        ok      = nonfinite_at<pfir<double, 2, 2, 64>>("double") && ok;
        ok      = nonfinite_at<pfir<float, 2, 2, 64, variant<32>>>("float, spread over 32") && ok;

        // The spectra stay in the ring while it holds them: a longer design set later reads them.
        constexpr std::size_t hop = 64;
        using stage_t             = pfir<float, 1, 1, hop>;
        rig<stage_t>              shorter(paths_t{decaying(2 * hop, 105)}, 8);
        rig<stage_t>              longer(paths_t{decaying(8 * hop, 106)}, 8);
        std::vector<float>        x = noise(24 * hop, 107);
        x[6 * hop + 10]             = std::numeric_limits<float>::quiet_NaN();
        const std::vector<float> head(x.begin(), x.begin() + 10 * hop);
        const std::vector<float> rest(x.begin() + 10 * hop, x.end());
        std::vector<float>       y = shorter.run(head, {50});
        shorter.stage.set_design(longer.stage.design());
        const std::vector<float> more = shorter.run(rest, {50});
        y.insert(y.end(), more.begin(), more.end());
        std::vector<std::size_t> hops;
        for (std::size_t k = 0; k * hop < y.size(); ++k) {
            bool bad = false;
            for (std::size_t n = 0; n < hop; ++n) {
                bad = bad || !sketch::is_finite(y[k * hop + n]);
            }
            if (bad) {
                hops.push_back(k);
            }
        }
        std::printf("\n    Mono, a ring bound for 8: a design of 2 partitions, a NaN in hop 6, and a design of 8\n"
                    "    partitions set after 10 hops: the output is not finite in hops %s.\n\n",
                    list(hops).c_str());
        const std::vector<std::size_t> expect = {6, 7, 8, 10, 11, 12, 13, 14};
        verdict(ok && hops == expect,
                "10: a value that is not finite spoils, whole, the P + 1 hops of each output its input has a path "
                "of P partitions to, and no other output; its two spectra stay in the ring while the ring holds "
                "them");
    }

} // namespace


int main(int argc, char** argv) {
    const int only = argc > 1 ? std::atoi(argv[1]) : 0;
    void (*const sections[])() = {section1, section2, section3, section4, section5,
                                  section6, section7, section8, section9, section10};
    for (int n = 1; n <= 10; ++n) {
        if (only == 0 || only == n) {
            sections[n - 1]();
        }
    }
    std::printf("%d section%s failed\n", g_failures, g_failures == 1 ? "" : "s");
    return g_failures;
}
