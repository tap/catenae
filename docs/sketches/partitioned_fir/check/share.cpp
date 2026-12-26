// Copyright 2026 Timothy Place
//
// An independent checker's enumeration of the revised sketch's share, min(T, ceil(T count /
// Spread)), in its closed form (share_of, share_due) and its stepped form (share_step_to), against
// the formula in 64 bits; and the terms the stage itself sums in each call, counted by a kernel of
// this program's own (it defines the three kernel functions and counts their calls), against the
// same formula, a faded exchange among them.

#include <array>
#include <cinttypes>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <utility>
#include <vector>

#include "myconv.h"
#include "partitioned_fir_sketch2.h"

namespace {

    std::uint64_t g_first = 0, g_add = 0, g_fade = 0;

}

SKETCH2_BEGIN_NAMESPACE

void partitioned_fir_first(catenae::complex<float>* y, const catenae::complex<float>* h, const catenae::complex<float>* x,
                           std::size_t bins) noexcept {
    ++g_first;
    for (std::size_t k = 0; k < bins; ++k) {
        y[k] = catenae::complex<float>{x[k].re * h[k].re - x[k].im * h[k].im, x[k].re * h[k].im + x[k].im * h[k].re};
    }
}

void partitioned_fir_first(catenae::complex<double>* y, const catenae::complex<double>* h, const catenae::complex<double>* x,
                           std::size_t bins) noexcept {
    ++g_first;
    for (std::size_t k = 0; k < bins; ++k) {
        y[k] = catenae::complex<double>{x[k].re * h[k].re - x[k].im * h[k].im, x[k].re * h[k].im + x[k].im * h[k].re};
    }
}

void partitioned_fir_add(catenae::complex<float>* y, const catenae::complex<float>* h, const catenae::complex<float>* x,
                         std::size_t bins) noexcept {
    ++g_add;
    for (std::size_t k = 0; k < bins; ++k) {
        const float re = x[k].re * h[k].re - x[k].im * h[k].im;
        const float im = x[k].re * h[k].im + x[k].im * h[k].re;
        y[k]           = catenae::complex<float>{y[k].re + re, y[k].im + im};
    }
}

void partitioned_fir_add(catenae::complex<double>* y, const catenae::complex<double>* h, const catenae::complex<double>* x,
                         std::size_t bins) noexcept {
    ++g_add;
    for (std::size_t k = 0; k < bins; ++k) {
        const double re = x[k].re * h[k].re - x[k].im * h[k].im;
        const double im = x[k].re * h[k].im + x[k].im * h[k].re;
        y[k]            = catenae::complex<double>{y[k].re + re, y[k].im + im};
    }
}

void partitioned_fir_fade(float* to, std::size_t stride, const catenae::complex<float>* fresh, std::size_t hop) noexcept {
    ++g_fade;
    for (std::size_t n = 0; n < hop; ++n) {
        const float w   = static_cast<float>(n + 1) / static_cast<float>(hop);
        const float now = n % 2 == 0 ? fresh[n / 2].re : fresh[n / 2].im;
        const float was = to[n * stride];
        const float d   = now - was;
        const float m   = d * w;
        to[n * stride]  = was + m;
    }
}

void partitioned_fir_fade(double* to, std::size_t stride, const catenae::complex<double>* fresh, std::size_t hop) noexcept {
    ++g_fade;
    for (std::size_t n = 0; n < hop; ++n) {
        const double w   = static_cast<double>(n + 1) / static_cast<double>(hop);
        const double now = n % 2 == 0 ? fresh[n / 2].re : fresh[n / 2].im;
        const double was = to[n * stride];
        const double d   = now - was;
        const double m   = d * w;
        to[n * stride]   = was + m;
    }
}

SKETCH2_END_NAMESPACE

namespace {

    int g_fail = 0;

    void expect(bool ok, const char* what) {
        std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
        std::fflush(stdout);
        if (!ok) {
            ++g_fail;
        }
    }

    std::uint64_t formula(std::uint64_t terms, std::uint64_t count, std::uint64_t spread) {
        const std::uint64_t up = (terms * count + spread - 1) / spread;
        return up < terms ? up : terms;
    }

    struct counts {
        std::uint64_t triples = 0, closed_wrong = 0, stepped_wrong = 0, stepped_jump_wrong = 0;
    };

    // One Spread: T over `terms`, count from 0 to `most_count`; the stepped form one frame at a
    // time, and again in one jump to each count from a start.
    template <std::uint32_t Spread>
    void one_spread(const std::vector<std::uint32_t>& terms, std::uint32_t most_count, bool stepped, counts& c) {
        for (const std::uint32_t t : terms) {
            const sketch2::share        s     = sketch2::share_of<Spread>(t);
            sketch2::share_steps        steps = sketch2::share_steps_start<Spread>();
            for (std::uint32_t count = 0; count <= most_count; ++count) {
                const std::uint64_t want = formula(t, count, Spread);
                ++c.triples;
                c.closed_wrong += sketch2::share_due<Spread>(s, t, count) == want ? 0u : 1u;
                if (stepped) {
                    sketch2::share_step_to<Spread>(steps, t, count);
                    c.stepped_wrong += steps.due == want ? 0u : 1u;
                    if (count % 97 == 13 || count == most_count) {
                        sketch2::share_steps jump = sketch2::share_steps_start<Spread>();
                        sketch2::share_step_to<Spread>(jump, t, count);
                        c.stepped_jump_wrong += jump.due == want ? 0u : 1u;
                    }
                }
            }
        }
    }

    template <std::size_t... I>
    void all_spreads(std::index_sequence<I...>, const std::vector<std::uint32_t>& terms, counts& c) {
        // Spread 1 to sizeof...(I); count to Spread + 2 and to 700, so beyond every Spread too.
        (one_spread<static_cast<std::uint32_t>(I + 1)>(terms, 700u, true, c), ...);
    }

    // The terms the stage sums in each call.
    template <std::size_t Hop, std::size_t Spread, sketch2::exchange X>
    struct counted {
        using stage_t  = sketch2::partitioned_fir<float, 2, 2, Hop, Spread, X>;
        using design_t = typename stage_t::design_type;
        using bin_t    = mine::bin<float>;

        std::vector<std::vector<bin_t>> tables;
        std::vector<design_t>           designs;
        std::vector<std::uint32_t>      older, zeroth;

        void add(const std::array<std::size_t, 4>& partitions, std::uint64_t seed, std::uint32_t most) {
            mine::taps_of<float, 2, 2> taps;
            mine::numbers              from(seed);
            typename design_t::counts_type cnt{};
            std::uint32_t                  o = 0, z = 0;
            for (std::size_t path = 0; path < 4; ++path) {
                taps[path].resize(partitions[path] * Hop);
                for (float& v : taps[path]) {
                    v = static_cast<float>(from.sample() * 0.1);
                }
                cnt[path] = static_cast<std::uint32_t>(partitions[path]);
                o += partitions[path] >= 2 ? static_cast<std::uint32_t>(partitions[path] - 1) : 0u;
                z += partitions[path] >= 1 ? 1u : 0u;
            }
            tables.emplace_back(design_t::table_size(cnt));
            auto spec = typename stage_t::spec_type{}.with_most_partitions(most);
            for (std::size_t i = 0; i < 2; ++i) {
                for (std::size_t oo = 0; oo < 2; ++oo) {
                    spec = spec.with_response(i, oo, taps[i * 2 + oo]);
                }
            }
            designs.push_back(*design_t::from_spec(spec, catenae::span<bin_t>(tables.back().data(), tables.back().size()),
                                                   catenae::span<typename design_t::scratch_type, design_t::scratch_size>(
                                                       nullptr, std::size_t{0})));
            older.push_back(o);
            zeroth.push_back(z);
        }
    };

    // Calls of `call` frames over six hops; design 1 set before call `set_at` of hop 3 (none: -1).
    // Prints the terms each call of hop 3 sums, and checks every call of every hop against the formula.
    template <std::size_t Hop, std::size_t Spread, sketch2::exchange X>
    bool per_call(std::size_t call, int set_at, bool print, std::uint64_t* worst_out = nullptr) {
        counted<Hop, Spread, X> c;
        c.add({5, 4, 4, 5}, 1, 5); // 14 older terms and 4 of partition 0
        c.add({4, 3, 3, 4}, 2, 5); // 10 and 4
        using stage_t = typename counted<Hop, Spread, X>::stage_t;
        stage_t                       stage(c.designs[0]);
        std::vector<mine::bin<float>> ring(stage_t::backing_size_for(5));
        auto                          st = std::make_unique<typename stage_t::state>();
        auto                          ws = std::make_unique<typename stage_t::workspace>();
        stage.reset(*st, catenae::span<mine::bin<float>>(ring.data(), ring.size()));
        std::vector<float> in(call * 2, 0.25f), out(Hop * 2 * (call / Hop + 2));
        bool               ok    = true;
        std::size_t        made  = 0; // the design that made the last completed hop
        std::size_t        cur   = 0;
        std::uint64_t      worst = 0;
        const std::size_t  calls_a_hop = Hop / call;
        if (print) {
            std::printf("  Hop %zu in calls of %zu, Spread %zu, %s, the old design 14 older terms and 4 of partition 0, the new 10 "
                        "and 4%s: hop 3's calls sum",
                        Hop, call, Spread, X == sketch2::exchange::fade ? "fade" : "step",
                        set_at < 0 ? ", no design set" : "");
        }
        for (std::size_t hop = 0; hop < 6; ++hop) {
            std::uint64_t old_done = 0, new_done = 0; // older terms summed so far in this hop, by design
            for (std::size_t k = 0; k < calls_a_hop; ++k) {
                if (hop == 3 && static_cast<int>(k) == set_at) {
                    stage.set_design(c.designs[1]);
                    cur = 1;
                }
                g_first = g_add = g_fade = 0;
                const std::size_t written = stage.run(*st, *ws, catenae::span<const float>(in.data(), in.size()),
                                                      catenae::span<float>(out.data(), stage_t::outputs_for(*st, call) * 2));
                const std::uint64_t summed   = g_first + g_add;
                const std::size_t   count    = (k + 1) * call; // frames of the hop gathered after this call
                const bool          last     = count == Hop;
                const bool          fading   = X == sketch2::exchange::fade && cur != made;
                std::uint64_t       expected = 0;
                // the design that makes this hop (step: the configuration's; fade: the last completed hop's, and the new beside it)
                const std::size_t primary = X == sketch2::exchange::fade ? made : cur;
                if (Spread == 0) {
                    expected = last ? c.older[primary] + c.zeroth[primary] + (fading ? c.older[cur] + c.zeroth[cur] : 0u) : 0u;
                }
                else {
                    if (X == sketch2::exchange::step && hop == 3 && static_cast<int>(k) == set_at) {
                        old_done = 0; // a stepped design empties the sums: its terms due are made again
                    }
                    const std::uint64_t old_due = last ? c.older[primary] : formula(c.older[primary], count, Spread);
                    expected += old_due - old_done;
                    old_done = old_due;
                    if (fading) {
                        const std::uint64_t new_due = last ? c.older[cur] : formula(c.older[cur], count, Spread);
                        expected += new_due - new_done;
                        new_done = new_due;
                    }
                    if (last) {
                        expected += c.zeroth[primary] + (fading ? c.zeroth[cur] : 0u);
                    }
                }
                ok    = ok && summed == expected && written == (last ? Hop : 0u) && g_fade == (last && fading ? 2u : 0u);
                worst = std::max(worst, summed);
                if (print && hop == 3) {
                    std::printf(" %" PRIu64, summed);
                }
                if (last) {
                    made = cur;
                }
            }
        }
        if (print) {
            std::printf("; the most a call sums %" PRIu64 "; %s the formula in every call of six hops\n", worst, ok ? "as" : "NOT as");
        }
        if (worst_out != nullptr) {
            *worst_out = worst;
        }
        return ok;
    }

} // namespace

int main() {
    std::printf("Section 1: the closed and the stepped share against min(T, ceil(T count / Spread)) in 64 bits\n");
    {
        std::vector<std::uint32_t> terms;
        for (std::uint32_t t = 0; t <= 1200; ++t) {
            terms.push_back(t);
        }
        for (std::uint32_t t = 1201; t < 70000; t += 257) {
            terms.push_back(t);
        }
        counts c;
        all_spreads(std::make_index_sequence<640>{}, terms, c);
        char line[240];
        std::snprintf(line, sizeof line,
                      "every Spread from 1 to 640, %zu values of T from 0 to %u, count from 0 to 700: %" PRIu64
                      " triples, closed form wrong %" PRIu64 ", stepped wrong %" PRIu64 ", stepped in one jump wrong %" PRIu64,
                      terms.size(), terms.back(), c.triples, c.closed_wrong, c.stepped_wrong, c.stepped_jump_wrong);
        expect(c.closed_wrong == 0 && c.stepped_wrong == 0 && c.stepped_jump_wrong == 0, line);
    }
    {
        // Large Spreads, and T about every power of two to 2^31 - 1 and to 2^32 - 1.
        std::vector<std::uint32_t> terms = {0u, 1u, 2u, 3u, 1000u, 32767u, 32768u, 32769u, 65535u, 65536u, 1000003u};
        for (int k = 17; k <= 31; ++k) {
            const std::uint32_t p = std::uint32_t{1} << k;
            terms.push_back(p - 1u);
            terms.push_back(p);
            terms.push_back(p + 12345u);
        }
        terms.push_back(0x7FFFFFFFu);
        std::vector<std::uint32_t> below;
        for (const std::uint32_t t : terms) {
            if (t <= 0x7FFFFFFFu) {
                below.push_back(t);
            }
        }
        counts c;
        one_spread<641>(below, 33000u, false, c);
        one_spread<1000>(below, 33000u, false, c);
        one_spread<4095>(below, 33000u, false, c);
        one_spread<4096>(below, 33000u, false, c);
        one_spread<4097>(below, 33000u, false, c);
        one_spread<12345>(below, 33000u, false, c);
        one_spread<24000>(below, 33000u, false, c);
        one_spread<32767>(below, 33000u, false, c);
        one_spread<32768>(below, 33000u, false, c);
        char line[240];
        std::snprintf(line, sizeof line,
                      "nine Spreads from 641 to 32768, %zu values of T to 2^31 - 1, count from 0 to 33000: %" PRIu64
                      " triples, closed form wrong %" PRIu64,
                      below.size(), c.triples, c.closed_wrong);
        expect(c.closed_wrong == 0, line);
        // The stepped form at large T: T below 2^25 (it loops a term at a time).
        std::vector<std::uint32_t> small;
        for (const std::uint32_t t : below) {
            if (t < (std::uint32_t{1} << 25)) {
                small.push_back(t);
            }
        }
        counts d;
        one_spread<4097>(small, 5000u, true, d);
        one_spread<32767>(small, 33000u, true, d);
        one_spread<32768>(small, 33000u, true, d);
        std::snprintf(line, sizeof line,
                      "Spreads 4097, 32767 and 32768, %zu values of T below 2^25: %" PRIu64 " triples, stepped wrong %" PRIu64
                      ", stepped in one jump wrong %" PRIu64,
                      small.size(), d.triples, d.stepped_wrong, d.stepped_jump_wrong);
        expect(d.stepped_wrong == 0 && d.stepped_jump_wrong == 0, line);
        // T at 2^31 - 1 through the stepped form, once: Spread 32768, count to 40.
        counts e;
        one_spread<32768>({0x7FFFFFFFu}, 40u, true, e);
        std::snprintf(line, sizeof line, "Spread 32768, T 2^31 - 1, count to 40: stepped wrong %" PRIu64 " of %" PRIu64,
                      e.stepped_wrong + e.stepped_jump_wrong, e.triples);
        expect(e.stepped_wrong == 0 && e.stepped_jump_wrong == 0, line);
        // Past what the README claims: T to 2^32 - 1 in the closed form.
        counts f;
        one_spread<32768>({0x80000000u, 0xFFFFFFFFu, 0xFFFF8000u}, 33000u, false, f);
        one_spread<4097>({0x80000000u, 0xFFFFFFFFu, 0xFFFF8000u}, 33000u, false, f);
        std::printf("  (not claimed) T of 2^31, 2^32 - 32768 and 2^32 - 1 at Spreads 4097 and 32768: closed form wrong %" PRIu64
                    " of %" PRIu64 "\n",
                    f.closed_wrong, f.triples);
    }

    std::printf("\nSection 2: the terms the stage sums in each call, counted by this program's kernel\n");
    using sketch2::exchange;
    bool ok = true;
    ok = per_call<256, 0, exchange::step>(64, -1, true) && ok;
    ok = per_call<256, 256, exchange::step>(64, -1, true) && ok;
    ok = per_call<256, 192, exchange::step>(64, -1, true) && ok;
    ok = per_call<256, 128, exchange::step>(64, -1, true) && ok;
    ok = per_call<256, 0, exchange::fade>(64, 1, true) && ok;
    ok = per_call<256, 128, exchange::fade>(64, 1, true) && ok;
    ok = per_call<256, 128, exchange::fade>(64, 3, true) && ok;
    ok = per_call<256, 192, exchange::fade>(64, 1, true) && ok;
    ok = per_call<256, 192, exchange::fade>(64, 3, true) && ok;
    ok = per_call<256, 256, exchange::fade>(64, 1, true) && ok;
    ok = per_call<256, 256, exchange::fade>(64, 3, true) && ok;
    ok = per_call<256, 128, exchange::step>(64, 2, true) && ok;
    expect(ok, "the calls above sum what the formula gives, in every call of six hops");
    {
        // Every call size that divides the hop, every call a design may be set before; the worst call by Spread.
        bool          all = true;
        std::uint64_t worst128 = 0, worst192 = 0, worst256 = 0, worst0 = 0;
        for (const std::size_t call : {std::size_t{1}, std::size_t{2}, std::size_t{4}, std::size_t{8}, std::size_t{16}, std::size_t{32},
                                       std::size_t{64}, std::size_t{128}, std::size_t{256}}) {
            for (int set_at = -1; set_at < static_cast<int>(256 / call) && set_at < 40; ++set_at) {
                std::uint64_t w = 0;
                all = per_call<256, 128, exchange::fade>(call, set_at, false, &w) && all;
                worst128 = call == 64 ? std::max(worst128, w) : worst128;
                all = per_call<256, 192, exchange::fade>(call, set_at, false, &w) && all;
                worst192 = call == 64 ? std::max(worst192, w) : worst192;
                all = per_call<256, 256, exchange::fade>(call, set_at, false, &w) && all;
                worst256 = call == 64 ? std::max(worst256, w) : worst256;
                all = per_call<256, 0, exchange::fade>(call, set_at, false, &w) && all;
                worst0 = call == 64 ? std::max(worst0, w) : worst0;
                all = per_call<256, 128, exchange::step>(call, set_at, false) && all;
                all = per_call<256, 255, exchange::step>(call, set_at, false) && all;
                all = per_call<256, 1, exchange::fade>(call, set_at, false) && all;
                all = per_call<256, 77, exchange::fade>(call, set_at, false) && all;
            }
        }
        char line[300];
        std::snprintf(line, sizeof line,
                      "calls of 1 to 256 frames, a design set before each call of hop 3 in turn (to the 40th): every call sums the "
                      "formula's terms; in calls of 64 the worst call of a faded exchange is %" PRIu64 " terms at Spread 128, %" PRIu64
                      " at 192, %" PRIu64 " at 256 and %" PRIu64 " not spread",
                      worst128, worst192, worst256, worst0);
        expect(all, line);
    }
    std::printf("\n%d FAIL\n", g_fail);
    return g_fail;
}
