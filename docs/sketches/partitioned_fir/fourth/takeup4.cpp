// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir/fourth): when a design set between calls is taken up,
// checked against the words. Both rules, a stage that steps and one that fades, in float and
// double, 1 by 1, 1 by 2, 2 by 1 and 2 by 2, at one hop:
//
//   takeup4 HOP      64, 256 or 480
//
// Eight designs, their paths' lengths drawn from none, Hop / 2 - 3, 3 Hop / 2, 2 Hop + Hop / 3,
// 3 Hop, 3 Hop + 1 and 24,000 taps, the last design no path at all, are set by a schedule: at a
// hop's first frame, one frame in, one frame before its end, several within one hop, the same
// again, another and back, in successive hops, and at random, once the longest response is heard
// whole. Each run is cut at the sets and otherwise in calls of its own lengths, some of several
// hops. What is compared, over every value of every run:
//
//   bits     with model4.h's `naive`, each hop the design the words give it, and in a faded hop the
//            words' formula between two of them;
//   settled  settled() at every call with what the words say it is;
//   tables   before every call each table the words say is not read is filled with NaN, and always
//            each one but the configuration's once settled() is true: a value read is a NaN out.
//
// Then, over the hops that take a design up, the output against the convolution in long double, the
// fade in long double too.

#include "rig4.h"

namespace {

    using sketch4::change;
    using sketch4::take_up;

    struct set_at {
        std::size_t frame; ///< how many frames are before it
        std::size_t which; ///< the design
    };

    constexpr std::size_t k_longest = 24000;

    /// The hops before the schedule's first: the longest response's, so its last tap is heard.
    constexpr std::size_t filling(std::size_t hop) {
        return (k_longest + hop - 1) / hop;
    }

    /// A run's hops.
    constexpr std::size_t hops_of(std::size_t hop) {
        return filling(hop) + 110;
    }

    std::vector<set_at> schedule(std::size_t hop) {
        std::vector<set_at> s = {{5 * hop, 1},
                                 {9 * hop + 1, 6},
                                 {14 * hop - 1, 2},
                                 {20 * hop + 3, 3},
                                 {20 * hop + 9, 4},
                                 {20 * hop + 20, 5}, // three in a hop
                                 {24 * hop, 5},
                                 {24 * hop + 7, 5}, // the same again
                                 {26 * hop + 5, 0},
                                 {26 * hop + 9, 5}, // another and back
                                 {28 * hop, 6},
                                 {29 * hop, 0},
                                 {30 * hop, 6}, // successive hops
                                 {31 * hop + hop / 2, 3},
                                 {32 * hop + hop / 2, 7},
                                 {33 * hop + hop / 2, 6},
                                 {41 * hop, 7},
                                 {41 * hop, 1}, // two between the same calls
                                 {44 * hop + 2, 7},
                                 {47 * hop - 1, 6}};
        model::noise        r(hop);
        for (std::size_t at = 50 * hop; at < 110 * hop; at += 1 + r.bits() % (4 * hop)) {
            s.push_back({at, r.bits() % 8});
        }
        for (set_at& one : s) {
            one.frame += filling(hop) * hop;
        }
        return s;
    }

    /// The words. `next_hop`: hop k is the last design set before its last frame arrives.
    /// `first_frame`: the last set before its first.
    std::vector<std::size_t> design_of_hops(const std::vector<set_at>& sets, take_up when,
                                            std::size_t hop) {
        const std::size_t        hops = hops_of(hop);
        std::vector<std::size_t> which(hops + 1, 0);
        for (const set_at& s : sets) {
            for (std::size_t k = 0; k <= hops; ++k) {
                if (when == take_up::next_hop ? s.frame <= (k + 1) * hop - 1 : s.frame <= k * hop) {
                    which[k] = s.which;
                }
            }
        }
        return which;
    }

    struct tally {
        std::size_t values  = 0;
        std::size_t unlike  = 0;
        std::size_t calls   = 0;
        std::size_t settled = 0; ///< calls where settled() was not the words'
        std::size_t faded   = 0; ///< faded hops
        double      worst   = -999.0;
        double      floor   = -999.0; ///< the same where no design was taken up
    };

    template <typename T, std::size_t In, std::size_t Out, std::size_t Hop>
    struct rig_of {
        static constexpr std::size_t k_hops = hops_of(Hop);

        std::vector<model::matrix<T>> responses;
        std::vector<T>                x;
        std::vector<std::vector<T>>   alone; ///< each design's own output, the model's
        std::vector<std::vector<std::vector<long double>>>
            truth; ///< [design][hop], made when asked

        rig_of()
        : x(model::noise_input<T>(k_hops * Hop, In, 77)) {
            const std::array<std::size_t, 7> lengths = {
                {k_longest, Hop / 2 - 3, 3 * Hop / 2, 3 * Hop, 3 * Hop + 1, 2 * Hop + Hop / 3, 0}};
            for (std::size_t d = 0; d < 8; ++d) {
                model::matrix<T> h;
                for (std::size_t path = 0; path < In * Out; ++path) {
                    h.push_back(model::decaying<T>(d == 7 ? 0 : lengths[(d + 3 * path) % 7],
                                                   100 * d + path + 1));
                }
                responses.push_back(h);
            }
            const model::naive<T, Hop> naive(In, Out, x);
            for (const auto& h : responses) {
                alone.push_back(naive.output(h));
            }
            truth.assign(8, std::vector<std::vector<long double>>(k_hops));
        }

        const std::vector<long double>& exact(std::size_t d, std::size_t k) {
            if (truth[d][k].empty()) {
                truth[d][k] = model::direct(responses[d], In, Out, x, k * Hop, Hop);
            }
            return truth[d][k];
        }

        template <change Change, take_up When>
        void run(const std::vector<set_at>& sets, tally& sum) {
            using Stage = sketch4::partitioned_fir<T, In, Out, Hop, Change, When>;
            constexpr bool                       fades = Change == change::fade;
            constexpr bool                       next  = When == take_up::next_hop;
            const std::vector<std::size_t>       of    = design_of_hops(sets, When, Hop);
            std::vector<rig::held_design<Stage>> designs;
            designs.reserve(8);
            for (const auto& h : responses) {
                designs.emplace_back(h, k_longest);
            }
            std::vector<std::vector<typename Stage::bin_type>> pristine;
            for (const auto& d : designs) {
                pristine.push_back(d.table);
            }
            const std::size_t frames = k_hops * Hop;
            std::vector<T>    expect(frames * Out);
            for (std::size_t k = 0; k < k_hops; ++k) {
                const std::size_t now = of[k];
                const std::size_t was = k == 0 ? 0 : of[k - 1];
                sum.faded += fades && now != was ? 1u : 0u;
                for (std::size_t n = 0; n < Hop; ++n) {
                    for (std::size_t o = 0; o < Out; ++o) {
                        const std::size_t at = (k * Hop + n) * Out + o;
                        const T           b  = alone[now][at];
                        expect[at]           = b;
                        if (fades && now != was && n + 1 < Hop) {
                            const T a    = alone[was][at];
                            const T step = static_cast<T>(1) / static_cast<T>(Hop);
                            const T g    = static_cast<T>(n + 1) * step;
                            const T d    = b - a;
                            const T m    = g * d;
                            expect[at]   = a + m;
                        }
                    }
                }
            }
            std::vector<T> out;
            std::size_t    round = 0;
            for (const std::size_t call : {std::size_t{1}, Hop / 8 + 1, Hop, Hop + 1, 3 * Hop,
                                           std::size_t{0}, std::size_t{0}, std::size_t{0}}) {
                if (call == 1 && Hop > 64 && !(In == 1 && Out == 1)) {
                    continue; // a call a frame: at Hop 64, and 1 by 1
                }
                for (std::size_t d = 0; d < 8; ++d) {
                    designs[d].table = pristine[d]; // the same storage: the sizes are equal
                }
                rig::runner<Stage>  r(*designs[0].design);
                model::noise        sizes(++round);
                std::size_t         current  = 0;
                std::size_t         next_set = 0;
                std::array<bool, 8> poisoned{};
                out.clear();
                for (std::size_t at = 0; at < frames;) {
                    for (; next_set < sets.size() && sets[next_set].frame == at; ++next_set) {
                        current = sets[next_set].which;
                        std::copy(pristine[current].begin(), pristine[current].end(),
                                  designs[current].table.begin());
                        poisoned[current] = false;
                        r.stage.set_design(*designs[current].design);
                    }
                    // What the words say is read besides the configuration's design.
                    const std::size_t   k     = at / Hop;               // the hop in progress
                    const std::size_t   gone  = k == 0 ? 0 : of[k - 1]; // the last hop completed's
                    const bool          begun = at % Hop != 0;
                    std::array<bool, 8> read{};
                    read[current] = true;
                    bool settled  = true;
                    if (next && fades) {
                        read[gone] = true;
                        settled    = gone == current;
                    }
                    else if (!next && !fades) {
                        read[begun ? of[k] : current] = true;
                        settled                       = !begun || of[k] == current;
                    }
                    else if (!next) {
                        read[gone]                 = true;
                        read[begun ? of[k] : gone] = true;
                        settled = gone == current && (!begun || of[k] == current);
                    }
                    ++sum.calls;
                    sum.settled += r.stage.settled(*r.state) != settled ? 1u : 0u;
                    for (std::size_t d = 0; d < 8; ++d) {
                        if (!poisoned[d]
                            && (!read[d] || (r.stage.settled(*r.state) && d != current))) {
                            designs[d].poison();
                            poisoned[d] = true;
                        }
                    }
                    std::size_t n =
                        std::min(call != 0 ? call : 1 + sizes.bits() % (6 * Hop), frames - at);
                    if (next_set < sets.size()) {
                        n = std::min(n, sets[next_set].frame - at);
                    }
                    r.run(x.data() + at * In, n, out);
                    at += n;
                }
                sum.values += out.size();
                sum.unlike += out.size() == expect.size()
                                  ? rig::unlike(out.data(), expect.data(), out.size())
                                  : out.size();
            }
            // The last run against long double: each hop that takes a design up, and one in nine.
            for (std::size_t k = 0; k < k_hops; ++k) {
                const std::size_t now    = of[k];
                const std::size_t was    = k == 0 ? 0 : of[k - 1];
                const bool        taking = now != was;
                if (!taking && k % 9 != 0) {
                    continue;
                }
                std::vector<long double> ref = exact(now, k);
                if (fades && taking) {
                    const std::vector<long double>& old = exact(was, k);
                    for (std::size_t n = 0; n < Hop; ++n) {
                        const long double w =
                            static_cast<long double>(n + 1) / static_cast<long double>(Hop);
                        for (std::size_t o = 0; o < Out; ++o) {
                            long double& v = ref[n * Out + o];
                            v              = (1.0L - w) * old[n * Out + o] + w * v;
                        }
                    }
                }
                // Against the peak of the loudest design's output: a hop may be all but silent.
                long double error = 0.0L;
                for (std::size_t n = 0; n < ref.size(); ++n) {
                    error =
                        std::max(error, std::fabs(static_cast<long double>(out[k * Hop * Out + n])
                                                  - ref[n]));
                }
                double& worst = taking ? sum.worst : sum.floor;
                worst         = std::max(worst, rig::db(error / peak()));
            }
        }

        long double peak() {
            if (m_peak <= 0.0L) {
                for (const auto& y : alone) {
                    for (const T v : y) {
                        m_peak = std::max(m_peak, std::fabs(static_cast<long double>(v)));
                    }
                }
            }
            return m_peak;
        }

      private:
        long double m_peak = 0.0L;
    };

    template <typename T, std::size_t In, std::size_t Out, std::size_t Hop>
    bool shape() {
        rig_of<T, In, Out, Hop>   rig;
        const std::vector<set_at> sets = schedule(Hop);
        std::array<tally, 4>      t{};
        rig.template run<change::step, take_up::next_hop>(sets, t[0]);
        rig.template run<change::fade, take_up::next_hop>(sets, t[1]);
        rig.template run<change::step, take_up::first_frame>(sets, t[2]);
        rig.template run<change::fade, take_up::first_frame>(sets, t[3]);
        const char* const names[4] = {"next hop, step", "next hop, fade", "first frame, step",
                                      "first frame, fade"};
        const double      limit    = sizeof(T) == sizeof(float) ? -125.0 : -290.0;
        bool              ok       = true;
        for (std::size_t v = 0; v < 4; ++v) {
            const bool good =
                t[v].unlike == 0 && t[v].settled == 0 && t[v].worst < limit && t[v].floor < limit;
            std::printf("  %-6s %zu by %zu  %-18s %zu of %zu   %zu of %zu   %3zu   %7.1f %7.1f%s\n",
                        rig::type_name<T>(), In, Out, names[v], t[v].unlike, t[v].values,
                        t[v].settled, t[v].calls, t[v].faded, t[v].worst, t[v].floor,
                        good ? "" : "   <- FAIL");
            ok = ok && good;
        }
        return ok;
    }

    template <std::size_t Hop>
    void at_hop() {
        std::printf(
            "Hop %zu, %zu sets over %zu hops. Values unlike the model's by bits; calls whose "
            "settled() is not\nthe words'; faded hops a run; the largest error against long double "
            "in the hops that take a\ndesign up, and in others, dB re the loudest design's "
            "peak.\n\n",
            Hop, schedule(Hop).size(), hops_of(Hop));
        bool ok = shape<float, 1, 1, Hop>();
        ok      = shape<float, 1, 2, Hop>() && ok;
        ok      = shape<float, 2, 1, Hop>() && ok;
        ok      = shape<float, 2, 2, Hop>() && ok;
        ok      = shape<double, 1, 1, Hop>() && ok;
        ok      = shape<double, 1, 2, Hop>() && ok;
        ok      = shape<double, 2, 1, Hop>() && ok;
        ok      = shape<double, 2, 2, Hop>() && ok;
        rig::verdict(ok, "each hop is the design the words give it, under both rules; settled() is "
                         "the words'; no other table is read");
    }

} // namespace


int main(int argc, char** argv) {
    const long hop = argc > 1 ? std::strtol(argv[1], nullptr, 10) : 64;
    if (hop == 256) {
        at_hop<256>();
    }
    else if (hop == 480) {
        at_hop<480>();
    }
    else {
        at_hop<64>();
    }
    return rig::g_ok ? 0 : 1;
}
