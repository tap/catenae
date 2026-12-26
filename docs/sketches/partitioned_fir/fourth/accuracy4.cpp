// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir/fourth): the designer, and how near the arithmetic is to
// long double. `accuracy4 N` runs section N, and no argument all.
//
//   1  which hops there are
//   2  the designer's table against long double, and the output over it
//   3  the order of the sum: its error, over inputs that favour either
//   4  the fade's form against the division's
//   5  what the designer and from_table() refuse, and what a refused call has written

#include "partitioned_fir_sketch2.h"
#include "rig4.h"

namespace {

    using rig::db;
    using rig::held_design;
    using sketch4::change;
    using sketch4::partitioned_fir;
    using sketch4::sum_order;
    using sketch4::take_up;

    // 1. The hops.

    template <typename T>
    std::size_t hops_of(const char* what, bool powers, std::size_t from, std::size_t to) {
        std::size_t count = 0;
        std::printf("  %-6s %-22s", rig::type_name<T>(), what);
        for (std::size_t hop = 2; hop <= 65536; hop += 2) {
            const std::size_t n     = 4 * hop;
            const bool        power = (n & (n - 1)) == 0;
            const bool        taken =
                n >= from && n <= to && power == powers && catenae::fft_accepts_constant<T>(n);
            if (taken) {
                std::printf(" %zu", hop);
                ++count;
            }
        }
        std::printf("  (%zu)\n", count);
        return count;
    }

    void section1() {
        std::printf(
            "1. The even hops whose 4 Hop `fft_accepts_constant<S>` takes, in this build; and "
            "the powers of two\n   of them within the ranges fft.h gives the back ends.\n\n");
        constexpr std::size_t all = 1u << 20;
        hops_of<float>("own, powers of two", true, 4, all);
        hops_of<float>("own, D60's", false, 4, all);
        hops_of<double>("own, powers of two", true, 4, all);
        hops_of<double>("own, D60's", false, 4, all);
        hops_of<float>("CMSIS-DSP, 32 to 4096", true, 32, 4096);
        hops_of<float>("vDSP, 4 to 65536", true, 4, 65536);
        hops_of<double>("vDSP, 4 to 65536", true, 4, 65536);
        std::printf("\n");
    }


    // 2. The table and the output.

    template <typename T>
    std::vector<T> uniform(std::size_t n, std::uint64_t seed) {
        model::noise   r(seed);
        std::vector<T> h(n);
        for (T& v : h) {
            v = static_cast<T>(r.next() / 64.0);
        }
        return h;
    }

    /// One partition's exact bins, H[b] = (1 / (2 Hop)) sum of h[n] exp(-2 pi i b n / (4 Hop)).
    template <std::size_t Hop>
    struct exact_transform {
        std::vector<long double> cosine;
        std::vector<long double> sine;

        exact_transform()
        : cosine(4 * Hop)
        , sine(4 * Hop) {
            const long double pi = std::acos(-1.0L);
            for (std::size_t k = 0; k < 4 * Hop; ++k) {
                const long double w =
                    pi * static_cast<long double>(k) / static_cast<long double>(2 * Hop);
                cosine[k] = std::cos(w);
                sine[k]   = std::sin(w);
            }
        }

        template <typename T>
        void bin(const T* h, std::size_t n, std::size_t b, long double& re, long double& im) const {
            re = 0.0L;
            im = 0.0L;
            for (std::size_t j = 0; j < n; ++j) {
                const std::size_t turn = b * j % (4 * Hop);
                re += static_cast<long double>(h[j]) * cosine[turn];
                im -= static_cast<long double>(h[j]) * sine[turn];
            }
            re /= static_cast<long double>(2 * Hop);
            im /= static_cast<long double>(2 * Hop);
        }
    };

    /// `row` of the table: `partitions` of the partitions checked, one bin in `every`.
    template <typename T, std::size_t Hop>
    bool table_row(const char* what, const std::vector<T>& h, std::size_t partitions,
                   std::size_t every) {
        using Stage  = partitioned_fir<T, 1, 1, Hop>;
        using Wide   = partitioned_fir<double, 1, 1, Hop>;
        using design = typename Stage::design_type;
        const held_design<Stage>  own({h}, h.size());
        const std::vector<double> wide_taps(h.begin(), h.end());
        const held_design<Wide>   wide({wide_taps}, h.size());
        // The same taps through the double transform, rounded once to T.
        std::vector<typename Stage::bin_type> rounded(wide.table.size() - 1);
        for (std::size_t k = 0; k < rounded.size(); ++k) {
            rounded[k] = typename Stage::bin_type{static_cast<T>(wide.table[k].re),
                                                  static_cast<T>(wide.table[k].im)};
        }
        const auto other = design::from_table(
            own.design->partitions(0, 0) == 0u
                ? sketch4::sized_table_view<typename Stage::bin_type>::over(nullptr, 0)
                : sketch4::sized_table_view<typename Stage::bin_type>(
                      catenae::span<typename Stage::bin_type>(rounded)),
            own.design->counts());
        if (!other.has_value()) {
            std::printf("  from_table() refused a table the designer made\n");
            return false;
        }
        const exact_transform<Hop> exact;
        const std::size_t          count   = own.design->partitions(0, 0);
        const std::size_t          step    = std::max<std::size_t>(1, count / partitions);
        long double                largest = 0.0L;
        long double                e_own   = 0.0L;
        long double                e_other = 0.0L;
        for (std::size_t p = 0; p < count; p += step) {
            const std::size_t from = p * 3 * Hop;
            const std::size_t n    = std::min(3 * Hop, h.size() - from);
            for (std::size_t b = 0; b <= 2 * Hop; b += every) {
                long double re = 0.0L;
                long double im = 0.0L;
                exact.bin(h.data() + from, n, b, re, im);
                const auto a = own.table[p * (2 * Hop + 1) + b];
                const auto c = rounded[p * (2 * Hop + 1) + b];
                largest      = std::max(largest, std::max(std::fabs(re), std::fabs(im)));
                e_own        = std::max(e_own, std::fabs(static_cast<long double>(a.re) - re));
                e_own        = std::max(e_own, std::fabs(static_cast<long double>(a.im) - im));
                e_other      = std::max(e_other, std::fabs(static_cast<long double>(c.re) - re));
                e_other      = std::max(e_other, std::fabs(static_cast<long double>(c.im) - im));
            }
        }
        const std::size_t              compared = std::min<std::size_t>(1500, 4 * Hop);
        const std::size_t              frames   = ((h.size() + compared) / Hop + 2) * Hop;
        const std::vector<T>           x        = model::noise_input<T>(frames, 1, 200 + Hop);
        const std::vector<long double> ref =
            model::direct(model::matrix<T>{h}, 1, 1, x, frames - compared, compared);
        const std::vector<T> y  = rig::through<Stage>(*own.design, x);
        const std::vector<T> z  = rig::through<Stage>(*other, x);
        const double         dy = rig::worst_db(y.data() + frames - compared, ref);
        const double         dz = rig::worst_db(z.data() + frames - compared, ref);
        std::printf("  %-6s %5zu  %-28s %8.1f %8.1f   %8.1f %8.1f\n", rig::type_name<T>(), Hop,
                    what, db(e_own / largest), db(e_other / largest), dy, dz);
        std::fflush(stdout);
        return dy < (sizeof(T) == 4 ? -115.0 : -280.0);
    }

    template <typename T>
    bool table_rows() {
        const std::vector<T> room  = model::decaying<T>(96000, 1, 0.5);
        const std::vector<T> flat  = uniform<T>(96000, 2);
        const std::vector<T> small = model::decaying<T>(5 * 64 + 9, 3, 0.3);
        bool                 ok    = table_row<T, 64>("329 taps falling 60 dB", small, 8, 1);
        ok                         = table_row<T, 64>("96,000 falling 60 dB", room, 24, 1) && ok;
        ok                         = table_row<T, 256>("96,000 falling 60 dB", room, 24, 1) && ok;
        ok                         = table_row<T, 480>("96,000 falling 60 dB", room, 12, 1) && ok;
        ok                         = table_row<T, 1024>("96,000 falling 60 dB", room, 12, 3) && ok;
        ok                         = table_row<T, 3840>("96,000 falling 60 dB", room, 9, 17) && ok;
        ok = table_row<T, 16384>("96,000 falling 60 dB", room, 2, 101) && ok;
        ok = table_row<T, 64>("96,000 uniform", flat, 24, 1) && ok;
        ok = table_row<T, 256>("96,000 uniform", flat, 24, 1) && ok;
        ok = table_row<T, 480>("96,000 uniform", flat, 12, 1) && ok;
        return ok;
    }

    void section2() {
        std::printf(
            "2. One path. The table's largest error against the transform summed in long double, "
            "dB "
            "re its\n   largest value (some partitions; at Hop 1024 and longer some bins): the "
            "designer's, in the\n   stage's own type, and the same taps through the double "
            "transform "
            "rounded once. Then the\n   output's over each table, its last frames against the "
            "convolution in long double, dB re the\n   peak. In double the two tables are one.\n\n"
            "  type     Hop  taps                          own table   double   own output   "
            "double\n");
        bool ok = table_rows<float>();
        ok      = table_rows<double>() && ok;
        rig::verdict(ok,
                     "2: the output is the convolution, to -115 dB in float and -280 in double");
    }


    // 3. The order of the sum.

    struct errors {
        double rms;
        double worst;
    };

    template <typename Stage, typename T>
    std::vector<T> tail_of(const held_design<Stage>& d, const std::vector<T>& x, std::size_t n) {
        std::vector<T> y = rig::through<Stage>(*d.design, x);
        return std::vector<T>(y.end() - static_cast<std::ptrdiff_t>(n), y.end());
    }

    template <typename T>
    errors against(const std::vector<T>& y, const std::vector<long double>& ref) {
        long double e = 0.0L;
        long double p = 0.0L;
        for (std::size_t n = 0; n < y.size(); ++n) {
            const long double d = static_cast<long double>(y[n]) - ref[n];
            e += d * d;
            p += ref[n] * ref[n];
        }
        return errors{db(std::sqrt(e / p)), rig::worst_db(y.data(), ref)};
    }

    template <typename T, std::size_t In, std::size_t Hop, sum_order Order>
    using ordered = partitioned_fir<T, In, 1, Hop, change::step, take_up::next_hop, Order>;

    /// The median over nine responses of each order's RMS error, and in how many of the nine the
    /// paper's order is nearer than the draft's.
    template <typename T, std::size_t In, std::size_t Hop>
    void orders(std::size_t taps, int input, const char* what) {
        using Newest = ordered<T, In, Hop, sum_order::input_newest>;
        using Oldest = ordered<T, In, Hop, sum_order::input_oldest>;
        using Draft  = ordered<T, In, Hop, sum_order::draft>;
        std::array<std::vector<double>, 3> e;
        std::size_t                        better = 0;
        const std::size_t                  n      = 1024;
        const std::size_t                  frames = (2 * taps / Hop + 4) * Hop;
        for (std::uint64_t seed = 1; seed <= 9; ++seed) {
            model::matrix<T> h;
            for (std::size_t i = 0; i < In; ++i) {
                h.push_back(input == 3 ? uniform<T>(taps, seed + 50 * i)
                                       : model::decaying<T>(taps, seed + 50 * i));
            }
            std::vector<T> x = model::noise_input<T>(frames, In, 40 + seed);
            for (std::size_t k = 0; k < x.size(); ++k) {
                if (input == 1) { // a constant
                    x[k] = static_cast<T>(0.37);
                }
                else if (input == 2 && k / In >= frames - taps / 2) { // quieter for half the taps
                    x[k] = static_cast<T>(x[k] * static_cast<T>(1.0 / 8192.0));
                }
            }
            const std::vector<long double> ref = model::direct(h, In, 1, x, frames - n, n);
            e[0].push_back(against(tail_of(held_design<Newest>(h, taps), x, n), ref).rms);
            e[1].push_back(against(tail_of(held_design<Oldest>(h, taps), x, n), ref).rms);
            e[2].push_back(against(tail_of(held_design<Draft>(h, taps), x, n), ref).rms);
            better += e[0].back() < e[2].back() ? 1u : 0u;
        }
        for (auto& column : e) {
            std::sort(column.begin(), column.end());
        }
        std::printf("  %-6s %4zu %6zu  %zu  %-36s %8.1f %8.1f %8.1f   %zu of 9\n",
                    rig::type_name<T>(), Hop, taps, In, what, e[0][4], e[1][4], e[2][4], better);
        std::fflush(stdout);
    }

    void section3() {
        std::printf(
            "3. One output of one input or two: the RMS error of the last 1,024 frames against "
            "long double, dB\n   re their RMS, the median over nine responses: input by input "
            "and partition 0 first, the paper's;\n   input by input and the oldest first; the "
            "draft's, every older partition and then partition 0 of\n   each (with one input "
            "the second and third are one). Then in how many of the nine the first is\n   "
            "nearer than the third.\n\n"
            "  type    Hop   taps in  input, response                       newest   oldest    "
            "draft\n");
        const char* const names[4] = {"noise, falling 60 dB", "a constant, falling 60 dB",
                                      "noise then 78 dB less, falling 60 dB", "noise, uniform"};
        for (int input = 0; input < 4; ++input) {
            orders<float, 1, 128>(24000, input, names[input]);
            orders<float, 1, 512>(24000, input, names[input]);
            orders<float, 2, 128>(24000, input, names[input]);
        }
        orders<float, 1, 64>(96000, 0, names[0]);
        orders<float, 1, 64>(96000, 3, names[3]);
        orders<double, 1, 128>(24000, 0, names[0]);
        orders<double, 1, 128>(24000, 3, names[3]);
        std::printf("\n");
    }


    // 4. The fade.

    template <typename T, std::size_t Hop>
    void fades() {
        using bin             = catenae::complex<T>;
        std::size_t  moved    = 0;
        std::size_t  weight   = 0;
        std::size_t  last     = 0; // frames where the new design's last sample is not itself
        std::size_t  last_was = 0;
        long double  e        = 0.0L;
        long double  e_was    = 0.0L;
        std::size_t  total    = 0;
        model::noise r(Hop);
        for (std::size_t round = 0; round < 200; ++round) {
            std::vector<T>   a(Hop);
            std::vector<bin> b(Hop / 2);
            for (std::size_t n = 0; n < Hop; ++n) {
                a[n]  = static_cast<T>(r.next());
                T& to = n % 2 == 0 ? b[n / 2].re : b[n / 2].im;
                to    = static_cast<T>(r.next() * (round % 2 == 0 ? 1.0 : 0.001));
            }
            std::vector<T> now = a;
            std::vector<T> was = a;
            sketch4::partitioned_fir_fade(now.data(), 1, b.data(), Hop);
            sketch2::partitioned_fir_fade(was.data(), 1, b.data(), Hop);
            moved += rig::unlike(now.data(), was.data(), Hop);
            total += Hop;
            for (std::size_t n = 0; n < Hop; ++n) {
                const T           v = n % 2 == 0 ? b[n / 2].re : b[n / 2].im;
                const long double g =
                    static_cast<long double>(n + 1) / static_cast<long double>(Hop);
                const long double from = static_cast<long double>(a[n]);
                const long double want = from + g * (static_cast<long double>(v) - from);
                e     = std::max(e, std::fabs(static_cast<long double>(now[n]) - want));
                e_was = std::max(e_was, std::fabs(static_cast<long double>(was[n]) - want));
                if (n + 1 == Hop) {
                    last += rig::unlike(&now[n], &v, 1);
                    last_was += rig::unlike(&was[n], &v, 1);
                }
            }
        }
        for (std::size_t n = 0; n + 1 < Hop; ++n) {
            const T step = static_cast<T>(1) / static_cast<T>(Hop);
            const T g    = static_cast<T>(n + 1) * step;
            const T w    = static_cast<T>(n + 1) / static_cast<T>(Hop);
            weight += rig::unlike(&g, &w, 1);
        }
        std::printf(
            "  %-6s %5zu   %4zu of %5zu   %6zu of %7zu   %3zu and %3zu of 200   %7.1f %7.1f\n",
            rig::type_name<T>(), Hop, weight, Hop - 1, moved, total, last, last_was, db(e),
            db(e_was));
        rig::g_ok = rig::g_ok && last == 0;
    }

    void section4() {
        std::printf(
            "4. The fade over random hops, a and b in [-1, 1) and b 60 dB less in half: the "
            "weights whose bits\n   (n + 1)(1 / Hop) and (n + 1) / Hop do not share; the "
            "values the two forms do not share; the hops\n   whose last frame is not b in "
            "each; the largest error against long double, dB re 1, in each.\n\n"
            "  type     Hop    weights         values              last frames         now   "
            "  was\n");
        fades<float, 64>();
        fades<float, 256>();
        fades<float, 480>();
        fades<float, 960>();
        fades<float, 16384>();
        fades<double, 64>();
        fades<double, 480>();
        fades<double, 3840>();
        rig::verdict(rig::g_ok, "4: a faded hop's last frame is the new design's, bit for bit");
    }


    // 5. Refusals.

    void section5() {
        constexpr std::size_t Hop = 64;
        using Stage               = partitioned_fir<float, 1, 1, Hop>;
        using design              = Stage::design_type;
        using bin                 = Stage::bin_type;
        using view                = sketch4::sized_table_view<bin>;
        constexpr float mark      = 12345.0f;
        bool            all       = true;
        const auto      attempt   = [&](const std::vector<float>& taps, std::size_t bins,
                                 std::size_t longest, int want, const char* what) {
            std::vector<bin> table(bins + 5, bin{mark, mark});
            const auto       made = design::from_spec(
                Stage::spec_type{}.with_longest_taps(longest).with_response(0, 0, taps),
                catenae::span<bin>(table.data(), bins));
            const int   status  = made ? 0 : static_cast<int>(made.error());
            std::size_t written = 0;
            std::size_t past    = 0;
            for (std::size_t k = 0; k < table.size(); ++k) {
                const bin  fresh{mark, mark};
                const bool touched = std::memcmp(&table[k], &fresh, sizeof fresh) != 0;
                (k < bins ? written : past) += touched ? 1u : 0u;
            }
            const bool ok =
                status == want && past == 0 && (status == 0 || status == 2 || written == 0);
            all = all && ok;
            std::printf("  %-52s %-34.34s %3zu of %3zu written%s\n", what,
                        status == 0 ? "made" : catenae::status_words(made.error()), written, bins,
                        ok ? "" : "   <- FAIL");
        };
        std::printf("5. from_spec(), Hop 64, a partition 192 taps and 129 bins.\n\n");
        constexpr std::size_t k_most = std::size_t{1431655765} * 192;
        const float           big    = std::numeric_limits<float>::max();
        std::vector<float>    ok(400, 0.1f);
        std::vector<float>    with_nan = ok;
        std::vector<float>    with_inf = ok;
        with_nan[70]                   = std::numeric_limits<float>::quiet_NaN();
        with_inf[399]                  = std::numeric_limits<float>::infinity();
        attempt(ok, 3 * 129, 0, 0, "400 taps, a table of three partitions");
        attempt(ok, 3 * 129 + 1, 0, 0, "the same, one bin of room more");
        attempt(ok, 3 * 129 - 1, 0, 4, "the same, one bin short");
        attempt(ok, 3 * 129, 400, 0, "the same, longest_taps 400");
        attempt(ok, 3 * 129, 399, 2, "the same, longest_taps 399");
        attempt(ok, 3 * 129 - 1, 399, 2, "the same, both");
        attempt(with_nan, 3 * 129 - 1, 399, 1, "the same with a tap that is not a number");
        attempt(with_inf, 3 * 129, 0, 1, "a tap that is infinite");
        attempt(ok, 3 * 129, k_most, 0, "longest_taps of (2^32 - 1) / 3 partitions");
        attempt(ok, 3 * 129, k_most + 1, 2, "one tap more: its ring's count passes 32 bits");
        attempt({}, 0, 0, 0, "no taps, no table");
        attempt(std::vector<float>(192, big / 192.0f), 129, 0, 0,
                "192 taps of a 192nd of the largest");
        attempt(std::vector<float>(192, big / 128.0f), 129, 0, 2, "192 taps of a 128th of it");
        attempt(std::vector<float>(192, big), 129, 0, 2, "192 taps of it");

        std::printf("\n   from_table(), one path.\n\n");
        const held_design<Stage> d({ok}, 400);
        const auto from = [&](std::vector<bin> table, std::uint32_t count, std::size_t longest,
                              int want, const char* what) {
            const auto made =
                design::from_table(view(catenae::span<bin>(table)), {{count}}, longest);
            const int  status = made ? 0 : static_cast<int>(made.error());
            const bool right  = status == want;
            all               = all && right;
            std::printf("  %-52s %s%s\n", what,
                        status == 0 ? "made" : catenae::status_words(made.error()),
                        right ? "" : "   <- FAIL");
        };
        const std::vector<bin> table(d.table.begin(), d.table.end() - 1);
        const auto             with = [&](std::size_t k, float re, float im) {
            std::vector<bin> t = table;
            t[k]               = bin{re, im};
            return t;
        };
        const float nan = std::numeric_limits<float>::quiet_NaN();
        const float inf = std::numeric_limits<float>::infinity();
        from(table, 3, 0, 0, "the designer's table");
        from(table, 3, 1728, 0, "the same, longest_taps 1,728");
        from(table, 3, 385, 0, "the same, longest_taps 385, three partitions");
        from(table, 3, 384, 2, "the same, longest_taps 384, two");
        from(table, 2, 0, 4, "the same, its count 2");
        from(table, 4, 0, 4, "the same, its count 4");
        from(table, 0xFFFFFFFFu, 0, 2, "the same, its count 2^32 - 1");
        from(with(200, nan, 0.0f), 3, 0, 1, "a part that is not a number");
        from(with(3 * 129 - 2, 0.0f, -inf), 3, 0, 1, "a part that is infinite");
        from(with(129, 0.5f, 0.001f), 3, 0, 1, "partition 1's DC not real");
        from(with(3 * 129 - 1, 0.5f, -0.001f), 3, 0, 1, "partition 2's Nyquist not real");
        from(with(128, 0.5f, -0.0f), 3, 0, 0, "a Nyquist whose imaginary part is -0");

        // A partition's bins are its own taps' alone, and longest_taps moves none.
        std::size_t moved = 0;
        for (std::size_t p = 0; p < 3; ++p) {
            const std::vector<float> part(
                ok.begin() + static_cast<std::ptrdiff_t>(p * 192),
                ok.begin()
                    + static_cast<std::ptrdiff_t>(std::min<std::size_t>(400, (p + 1) * 192)));
            const held_design<Stage> alone({part}, 9000);
            moved += rig::unlike(&alone.table[0].re, &d.table[p * 129].re, 1);
            for (std::size_t b = 0; b < 129; ++b) {
                moved += rig::unlike(&alone.table[b].re, &d.table[p * 129 + b].re, 1);
                moved += rig::unlike(&alone.table[b].im, &d.table[p * 129 + b].im, 1);
            }
        }
        std::printf("\n  each partition designed alone, bound for 9,000 taps: %zu parts differ\n",
                    moved);
        rig::verdict(all && moved == 0,
                     "5: each refusal is its status, and none but a bin that does "
                     "not fit has written");
    }

} // namespace


int main(int argc, char** argv) {
    void (*const sections[])() = {section1, section2, section3, section4, section5};
    const long only            = argc > 1 ? std::strtol(argv[1], nullptr, 10) : 0;
    for (long n = 1; n <= 5; ++n) {
        if (only == 0 || only == n) {
            sections[n - 1]();
        }
    }
    return rig::g_ok ? 0 : 1;
}
