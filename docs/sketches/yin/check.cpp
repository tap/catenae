/// @file check.cpp
/// Throwaway (docs/sketches/yin): what the sketch's type promises, checked on the type itself: that it
/// is an analyzer a tap holds, its ranges and refusals, that no split of the input moves a bit, that a
/// result rests on the last frames alone, a design taken between calls, its channels apart, and what
/// an input that is not finite or not sound does. Prints one line a check and exits 1 at a failure.
//
// Copyright 2026 Timothy Place

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <memory>
#include <random>
#include <vector>

#if defined(__SSE__)
#include <xmmintrin.h>
#endif

#include "catenae/biquad.h"
#include "catenae/chain.h"
#include "catenae/iir_cascade.h"
#include "catenae/rms_meter.h"
#include "catenae/sanitize.h"
#include "catenae/tap.h"
#include "yin_sketch.h"

namespace {

    using catenae::span;

    using mono   = sketch::yin<float, 1, 300, 120, 360>;
    using stereo = sketch::yin<float, 2, 300, 120, 360>;
    using golden = sketch::yin<double, 1, 300, 120, 360>;
    using least  = sketch::yin<float, 1, 3, 1, 3>;

    // An analyzer by the contract's traits, made in a constant expression, and in place in a tap.
    static_assert(catenae::analyzer_traits<mono>::opted_in && catenae::analyzer_traits<stereo>::opted_in);
    static_assert(catenae::analyzer_traits<golden>::opted_in && catenae::analyzer_traits<least>::opted_in);
    constexpr auto k_made = mono::from_spec(sketch::yin_spec<float>{});
    static_assert(static_cast<bool>(k_made) && k_made->design().shortest() == 2 && k_made->design().longest() == 300);
    constexpr mono k_mono = *k_made;
    constexpr auto k_tap  = catenae::tap{k_mono};
    static_assert(catenae::stage_traits<std::remove_const_t<decltype(k_tap)>>::is_in_place);

    // The five mistakes of a range, and a range as a host asks for it.
    constexpr bool refused(sketch::yin_spec<float> spec, catenae::status why) {
        const auto made = mono::from_spec(spec);
        return !made && made.error() == why;
    }

    constexpr sketch::yin_spec<float> k_spec{};
    constexpr float                   k_nan = std::numeric_limits<float>::quiet_NaN();
    static_assert(refused(k_spec.with_lowest(-0.1F), catenae::status::invalid_argument));
    static_assert(refused(k_spec.with_threshold(0.0F), catenae::status::invalid_argument));
    static_assert(refused(k_spec.with_threshold(1.0F), catenae::status::invalid_argument));
    static_assert(refused(k_spec.with_lowest(1.0F / 301.0F), catenae::status::out_of_range));
    static_assert(refused(k_spec.with_highest(0.51F), catenae::status::out_of_range));
    static_assert(refused(k_spec.with_lowest(0.1F).with_highest(0.05F), catenae::status::invalid_argument));
    static_assert(refused(k_spec.with_lowest(0.0453F).with_highest(0.0448F), catenae::status::invalid_argument));
    static_assert(refused(k_spec.with_lowest(0.5F), catenae::status::out_of_range));

    int g_failed = 0;

    void say(bool ok, const char* what) {
        std::printf("  %s %s\n", ok ? "ok    " : "FAILED", what);
        g_failed += ok ? 0 : 1;
    }

    /// A saw of `f` cycles a frame, partials to 0.45.
    std::vector<float> saw(double f, std::size_t frames, double level = 0.1) {
        std::vector<float> x(frames);
        for (std::size_t n = 0; n < frames; ++n) {
            double v = 0.0;
            for (int h = 1; h * f < 0.45; ++h) {
                v += std::sin(6.283185307179586 * std::fmod(h * f * static_cast<double>(n), 1.0)) / h;
            }
            x[n] = static_cast<float>(level * v);
        }
        return x;
    }

    template <typename Detector>
    std::unique_ptr<typename Detector::state> rest() {
        return std::make_unique<typename Detector::state>();
    }

    template <typename T>
    bool same(const T& a, const T& b) {
        return std::memcmp(&a, &b, sizeof(T)) == 0;
    }

    template <typename S, std::size_t Longest>
    int refused_reciprocals() {
        const auto made =
            sketch::yin_design<S, Longest>::from_spec(sketch::yin_spec<S>{}.with_lowest(S(1) / S(Longest)));
        return made && made->longest() == Longest ? 0 : 1;
    }

    template <typename S, std::size_t... I>
    int refused_reciprocals(std::index_sequence<I...>) {
        int refusals = 0;
        for (const int one : {refused_reciprocals<S, 20 + I>()...}) {
            refusals += one;
        }
        return refusals;
    }

    void ranges() {
        say(refused_reciprocals<float>(std::make_index_sequence<1000>{}) == 0
                && refused_reciprocals<double>(std::make_index_sequence<1000>{}) == 0,
            "1 / Longest is a lowest pitch the type has, for every Longest from 20 to 1019, float and double");
        double most = 0.0;
        for (std::size_t p = 0; p < sketch::sinc::phases; ++p) {
            const double phi = static_cast<double>(p) / static_cast<double>(sketch::sinc::phases);
            double       sum = 0.0;
            for (std::size_t n = 0; n < sketch::sinc::side; ++n) {
                sum += sketch::sinc::weight(phi, n) + sketch::sinc::weight(1.0 - phi, n);
            }
            most = std::max(most, std::fabs(sum - 1.0));
        }
        std::printf("         a row's weights sum to 1 within %.2e before they are divided by it\n", most);
    }

    void splits() {
        const auto x     = saw(1.0 / 77.3, 6000);
        const auto whole = rest<mono>();
        k_mono.analyze(*whole, span<const float>(x.data(), x.size()));
        std::mt19937 rng(1);
        bool         ok = true;
        for (std::size_t most : {1U, 3U, 7U, 120U, 500U}) {
            const auto cut = rest<mono>();
            for (std::size_t i = 0; i < x.size();) {
                const std::size_t n = std::min<std::size_t>(rng() % (most + 1), x.size() - i);
                k_mono.analyze(*cut, span<const float>(x.data() + i, n));
                i += n;
            }
            ok = ok && same(*whole, *cut);
        }
        say(ok, "the state is the same bits however the input is split, calls of 0 to 500 frames");
    }

    constexpr std::size_t kept = mono::window_frames + 309; ///< the frames a result rests on

    /// A result rests on the last Window + Longest + 9 frames: nothing older, sound or not, moves a bit.
    void memory() {
        constexpr std::size_t old  = 120 * 1000;
        const auto            tail = saw(1.0 / 77.3, 720);
        static_assert(kept <= 720);
        bool ok = true;
        for (float bad : {1.0F, 1e18F, 1e38F, std::numeric_limits<float>::infinity(), k_nan}) {
            std::mt19937                          rng(2);
            std::uniform_real_distribution<float> draw(-1.0F, 1.0F);
            const auto                            aged  = rest<mono>();
            const auto                            fresh = rest<mono>();
            std::vector<float>                    x(old);
            for (float& v : x) {
                v = bad * draw(rng);
            }
            k_mono.analyze(*aged, span<const float>(x.data(), x.size()));
            k_mono.analyze(*aged, span<const float>(tail.data(), tail.size()));
            k_mono.analyze(*fresh, span<const float>(tail.data(), tail.size()));
            ok = ok && same(k_mono.result(*aged), k_mono.result(*fresh)) && k_mono.result(*fresh)[0].period > 77.0F;
        }
        say(ok,
            "after 120,000 frames of 1, 1e18, 1e38, infinity or NaN, a result is a fresh detector's, bit for bit, 720 frames on");
    }

    /// The levels, by decades, at which a steady tone reads right.
    void levels(const char* how) {
        int from = 99;
        int to   = -99;
        for (int decade = -30; decade <= 30; ++decade) {
            const auto s = rest<mono>();
            const auto y = saw(1.0 / 77.3, 1200, std::pow(10.0, decade));
            k_mono.analyze(*s, span<const float>(y.data(), y.size()));
            if (std::fabs(k_mono.result(*s)[0].period - 77.3F) < 0.01F) {
                from = std::min(from, decade);
                to   = std::max(to, decade);
            }
        }
        std::printf("         float reads a tone right from a level of 1e%d to 1e%d, %s\n", from, to, how);
    }

    /// A tone ever fainter, under a constant or alone, by 0.1 dB, on the detector itself: its own pitch
    /// down to a level, then none, and never another. The periods between whole lags are where one of
    /// its multiples could pass the floor where the first dip does not.
    void faint(const char* how) {
        for (const bool under : {true, false}) {
            int   wrong = 0;
            int   last  = 0;     // the least level read, tenths of a dB
            int   first = -9999; // the greatest not read
            float worst = 0.0F;  // cents
            for (double period : {5.8, 6.3, 6.622, 9.954, 12.5, 27.3, 40.6, 77.3, 120.4, 225.236, 290.0}) {
                for (int db = under ? -1000 : -3300; db >= (under ? -1300 : -3700); --db) {
                    std::vector<float> x(720);
                    const double       level = std::pow(10.0, db / 200.0);
                    for (std::size_t n = 0; n < x.size(); ++n) {
                        const double v = level * std::sin(6.283185307179586 * static_cast<double>(n) / period);
                        x[n]           = static_cast<float>(under ? 0.3 + 0.3 * v : v);
                    }
                    const auto s = rest<mono>();
                    k_mono.analyze(*s, span<const float>(x.data(), x.size()));
                    const float read = k_mono.result(*s)[0].period;
                    if (read == 0.0F) {
                        first = std::max(first, db);
                        continue;
                    }
                    const float cents = std::fabs(1200.0F * std::log2(read / static_cast<float>(period)));
                    wrong += cents > 50.0F ? 1 : 0;
                    worst = std::max(worst, cents);
                    last  = std::min(last, db);
                }
            }
            std::printf("         %s, %s: read from %.1f dB up, none from %.1f down, within %.1f cents\n",
                        under ? "a tone under a constant" : "a tone alone", how, first / 10.0 + 0.1, last / 10.0 - 0.1,
                        static_cast<double>(worst));
            say(wrong == 0, "11 periods by 0.1 dB: the tone's own pitch or none, never a multiple of it");
        }
    }

    void bad_input() {
        std::mt19937  rng(3);
        bool          finite = true;
        bool          within = true;
        long          found  = 0;
        const auto    st     = rest<mono>();
        const auto    tiny   = rest<least>();
        const least   small  = *least::from_spec(sketch::yin_spec<float>{});
        std::uint32_t seen   = 0;
        for (int run = 0; run < 3000; ++run) {
            std::vector<float> x(40);
            const auto         kind = rng() % 6;
            for (float& v : x) { // any bytes, or numbers of one wild scale
                const std::uint32_t bits = static_cast<std::uint32_t>(rng());
                if (kind == 0) {
                    std::memcpy(&v, &bits, sizeof v);
                }
                else {
                    v = std::ldexp(static_cast<float>(bits % 2001) - 1000.0F, static_cast<int>(kind * 45) - 160);
                }
            }
            k_mono.analyze(*st, span<const float>(x.data(), x.size()));
            small.analyze(*tiny, span<const float>(x.data(), x.size()));
            const auto check = [&](const sketch::yin_result<float>& r, float longest) {
                finite = finite && std::isfinite(r.period) && std::isfinite(r.aperiodicity);
                within =
                    within && r.aperiodicity >= 0.0F && r.aperiodicity <= 1.0F
                    && (r.period == 0.0F || (r.period > 1.0F && r.period < longest + 1.0F && r.aperiodicity < 0.1F));
                found += r.period > 0.0F ? 1 : 0;
            };
            check(k_mono.result(*st)[0], 300.0F);
            check(small.result(*tiny)[0], 3.0F);
            seen = k_mono.results_ready(*st);
        }
        say(finite, "any bytes as input give a finite period and aperiodicity");
        say(within,
            "a period is 0 or on (1, Longest + 1), an aperiodicity on [0, 1], under the threshold with a pitch");
        std::printf("         (%u results of the usual type, %ld pitches in both)\n", seen, found);

        // One bad sample at each place of a hop: the results that rest on it, and none after.
        const auto  clean   = saw(1.0 / 80.0, 3600);
        std::size_t soonest = 9999;
        std::size_t latest  = 0;
        bool        none    = true;
        for (float bad : {k_nan, std::numeric_limits<float>::infinity(), 1e25F}) {
            for (std::size_t at = 1200; at < 1320; ++at) {
                auto        x   = clean;
                const auto  s   = rest<mono>();
                std::size_t age = 0;
                x[at]           = bad;
                for (std::size_t end = 120; end <= x.size(); end += 120) {
                    k_mono.analyze(*s, span<const float>(x.data() + end - 120, 120));
                    const auto r = k_mono.result(*s)[0];
                    if (end > at && end <= at + kept) {
                        none = none && r.period == 0.0F && r.aperiodicity == 1.0F;
                    }
                    else if (end > at) {
                        none = none && std::fabs(r.period - 80.0F) < 0.01F;
                        age  = age == 0 ? end - 1 - at : age;
                    }
                }
                soonest = std::min(soonest, age);
                latest  = std::max(latest, age);
            }
        }
        say(none,
            "one NaN, infinity or 1e25 at any place of a hop: no pitch and 1 while a result rests on it, right after");
        std::printf("         the first right result ends %zu to %zu frames after it\n", soonest, latest);
        levels("where the thread flushes subnormals to zero");
        faint("subnormals flushed");
#if defined(__SSE__)
        _mm_setcsr(_mm_getcsr() & ~0x8040U);
        levels("where it does not");
        faint("subnormals kept");
        _mm_setcsr(_mm_getcsr() | 0x8040U);
#endif
    }

    /// How far past the range it was asked for a period can be read: tones by 0.01 frame about each end.
    void outside() {
        for (const auto& range :
             {std::pair<double, double>{20.0, 0.0}, {100.0, 0.0}, {300.0, 10.0}, {300.0, 1.0 / 0.175}}) {
            const golden d        = *golden::from_spec(sketch::yin_spec<double>{}
                                                           .with_lowest(1.0 / range.first)
                                                           .with_highest(range.second > 0.0 ? 1.0 / range.second : 0.0));
            double       longest  = 0.0;
            double       shortest = 999.0;
            const double from     = range.second > 0.0 ? range.second - 2.0 : range.first - 2.0;
            for (int step = 0; step < 400; ++step) {
                const double        period = from + step * 0.01;
                std::vector<double> x(720);
                for (std::size_t n = 0; n < x.size(); ++n) {
                    x[n] = std::sin(6.283185307179586 * static_cast<double>(n) / period);
                }
                const auto s = rest<golden>();
                d.analyze(*s, span<const double>(x.data(), x.size()));
                const double read = d.result(*s)[0].period;
                if (read > 0.0 && std::fabs(read / period - 1.0) < 0.01) {
                    longest  = std::max(longest, read);
                    shortest = std::min(shortest, read);
                }
            }
            if (range.second > 0.0) {
                std::printf(
                    "         a shortest period of %.2f asked for: a sine is read from %.2f, %.0f cents above it\n",
                    range.second, shortest, 1200.0 * std::log2(range.second / shortest));
            }
            else {
                std::printf(
                    "         a longest period of %.0f asked for: a sine is read to %.2f, %.0f cents below it\n",
                    range.first, longest, 1200.0 * std::log2(longest / range.first));
            }
        }
    }

    void designs() {
        const auto x = saw(150.0 / 12000.0, 3000);
        const mono other =
            *mono::from_spec(sketch::yin_spec<float>{}.with_lowest(0.02F).with_highest(0.09F).with_threshold(0.2F));
        auto chain               = catenae::chain(catenae::tap{k_mono});
        using type               = decltype(chain);
        const auto         held  = std::make_unique<catenae::memory_of<type>>();
        const auto         alone = rest<mono>();
        std::vector<float> y(3000);
        chain.reset(held->state);
        static_cast<void>(chain.process(held->state, held->workspace, span<const float>(x.data(), 1000),
                                        span<float>(y.data(), 1000)));
        other.analyze(*alone, span<const float>(x.data(), 1000));
        catenae::apply_design<mono>(chain, other.design()); // 40 frames into a hop
        bool ok = true;
        for (std::size_t i = 1000; i < 3000; i += 40) {
            static_cast<void>(chain.process(held->state, held->workspace, span<const float>(x.data() + i, 40),
                                            span<float>(y.data() + i, 40)));
            other.analyze(*alone, span<const float>(x.data() + i, 40));
            if (i >= 1040) {
                ok = ok
                     && same(catenae::stage<mono>(chain).analyzer().result(type::stage_state<mono>(held->state)),
                             other.result(*alone));
            }
        }
        say(ok && std::memcmp(x.data(), y.data(), sizeof(float) * x.size()) == 0,
            "a design set through a tap in mid-hop is, from the next result, a detector's that had it from reset; the audio passes");
    }

    /// The whole chain, in calls of 1 to 441 frames that are no multiple of its reduction.
    template <std::size_t Factor>
    void chains() {
        const auto low = catenae::butterworth_design<float, 2>::from_spec(catenae::butterworth_spec{}.with_cutoff(0.2));
        const auto chain = catenae::sanitize<float, 1>{} | catenae::iir_down_by<float, 1, Factor, catenae::economy>{}
                           | catenae::butterworth<float, 1, 2>{*low} | catenae::tap{k_mono};
        using type                  = std::remove_const_t<decltype(chain)>;
        const std::size_t         n = 3000 * Factor;
        const auto                x = saw(1.0 / (77.3 * static_cast<double>(Factor)), n);
        std::vector<float>        whole;
        sketch::yin_result<float> first{};
        bool                      ok = true;
        for (std::size_t most : {n, std::size_t{1}, std::size_t{48}, std::size_t{441}}) {
            const auto         held = std::make_unique<catenae::memory_of<type>>();
            std::vector<float> y(3000);
            std::size_t        got = 0;
            chain.reset(held->state);
            for (std::size_t i = 0; i < n; i += most) {
                const std::size_t call = std::min(most, n - i);
                got +=
                    chain.process(held->state, held->workspace, span<const float>(x.data() + i, call),
                                  span<float>(y.data() + got, std::min(chain.max_outputs_for(call), y.size() - got)));
            }
            const auto r =
                catenae::stage<mono>(chain).analyzer().result(type::template stage_state<mono>(held->state))[0];
            if (most == n) {
                whole = y;
                first = r;
            }
            ok = ok && got == 3000 && std::memcmp(whole.data(), y.data(), sizeof(float) * 3000) == 0 && same(r, first)
                 && std::fabs(r.period - 77.3F) < 0.01F;
        }
        std::printf("         by %zu: input group %zu\n", Factor, type::input_group);
        say(ok, "the whole chain in calls of 1, 48 and 441 frames is the bits of one call");
    }

    /// An `rms_meter` in a tap just before the detector's: its result beside the pitch, the pitch the same
    /// bits as with no meter there, and what the pair takes.
    void beside() {
        using meter    = catenae::rms_meter<float, 1, 120, 360>;
        const auto low = catenae::butterworth_design<float, 2>::from_spec(catenae::butterworth_spec{}.with_cutoff(0.2));
        const auto start = catenae::sanitize<float, 1>{} | catenae::iir_down_by<float, 1, 4, catenae::economy>{}
                           | catenae::butterworth<float, 1, 2>{*low};
        const auto with      = start | catenae::tap{meter{}} | catenae::tap{k_mono};
        const auto without   = start | catenae::tap{k_mono};
        using type           = std::remove_const_t<decltype(with)>;
        using bare           = std::remove_const_t<decltype(without)>;
        const auto         a = std::make_unique<catenae::memory_of<type>>();
        const auto         b = std::make_unique<catenae::memory_of<bare>>();
        const auto         x = saw(150.0 / 48000.0, 12000);
        std::vector<float> y(3000);
        with.reset(a->state);
        without.reset(b->state);
        static_cast<void>(
            with.process(a->state, a->workspace, span<const float>(x.data(), 12000), span<float>(y.data(), 3000)));
        static_cast<void>(
            without.process(b->state, b->workspace, span<const float>(x.data(), 12000), span<float>(y.data(), 3000)));
        double squares = 0.0;
        for (std::size_t n = 2640; n < 3000; ++n) {
            squares += static_cast<double>(y[n]) * static_cast<double>(y[n]);
        }
        const double said = static_cast<double>(
            meter::dbfs(catenae::stage<meter>(with).analyzer().result(type::template stage_state<meter>(a->state))[0]));
        const auto r = catenae::stage<mono>(with).analyzer().result(type::template stage_state<mono>(a->state));
        const auto q = catenae::stage<mono>(without).analyzer().result(bare::template stage_state<mono>(b->state));
        say(same(r, q) && std::fabs(said - 10.0 * std::log10(squares / 360.0)) < 0.001 && r[0].period > 79.0F,
            "an rms_meter just before the detector moves no bit of the pitch and reads the last Window frames it heard");
        std::printf("         the chain by 4 with the meter: %zu bytes\n", sizeof(*a));
    }

    /// How many results a caller who looks after each call of the by-4 chain at 48 kHz never sees.
    void buffers() {
        const auto low = catenae::butterworth_design<float, 2>::from_spec(catenae::butterworth_spec{}.with_cutoff(0.2));
        const auto chain = catenae::sanitize<float, 1>{} | catenae::iir_down_by<float, 1, 4, catenae::economy>{}
                           | catenae::butterworth<float, 1, 2>{*low} | catenae::tap{k_mono};
        using type = std::remove_const_t<decltype(chain)>;
        const std::vector<float> x(192000);
        std::vector<float>       y(2048);
        for (std::size_t call :
             {std::size_t{64}, std::size_t{480}, std::size_t{512}, std::size_t{1024}, std::size_t{2048}}) {
            const auto held = std::make_unique<catenae::memory_of<type>>();
            chain.reset(held->state);
            std::uint32_t seen = 0;
            std::uint32_t lost = 0;
            for (std::size_t i = 0; i + call <= x.size(); i += call) {
                static_cast<void>(chain.process(held->state, held->workspace, span<const float>(x.data() + i, call),
                                                span<float>(y.data(), y.size())));
                const std::uint32_t ready =
                    catenae::stage<mono>(chain).analyzer().results_ready(type::template stage_state<mono>(held->state));
                lost += ready - seen > 1 ? ready - seen - 1 : 0;
                seen = ready;
            }
            std::printf(
                "         by 4 in calls of %zu frames, four seconds: %u results, %u gone before the call returned\n",
                call, seen, lost);
        }
    }

    void channels() {
        const auto         a = saw(1.0 / 77.3, 6000);
        const auto         b = saw(1.0 / 201.7, 6000);
        std::vector<float> x(12000);
        for (std::size_t n = 0; n < 6000; ++n) {
            x[2 * n]     = a[n];
            x[2 * n + 1] = b[n];
        }
        const stereo two = *stereo::from_spec(sketch::yin_spec<float>{});
        const auto   st  = rest<stereo>();
        const auto   sa  = rest<mono>();
        const auto   sb  = rest<mono>();
        two.analyze(*st, span<const float>(x.data(), x.size()));
        k_mono.analyze(*sa, span<const float>(a.data(), a.size()));
        k_mono.analyze(*sb, span<const float>(b.data(), b.size()));
        say(same(two.result(*st)[0], k_mono.result(*sa)[0]) && same(two.result(*st)[1], k_mono.result(*sb)[0]),
            "each channel of two is a detector of one, bit for bit");
        const auto none = rest<mono>();
        say(k_mono.result(*none)[0].period == 0.0F && k_mono.result(*none)[0].aperiodicity == 0.0F
                && k_mono.results_ready(*none) == 0,
            "at rest, before a result: 0 and 0, no result ready");
        std::vector<float> level(1200, 0.25F);
        k_mono.analyze(*none, span<const float>(level.data(), 1200));
        say(k_mono.result(*none)[0].period == 0.0F && k_mono.result(*none)[0].aperiodicity == 1.0F,
            "a constant given to the detector itself: no pitch, aperiodicity 1");
        std::vector<float> silent(1200);
        const auto         quiet = rest<mono>();
        k_mono.analyze(*quiet, span<const float>(silent.data(), 1200));
        say(k_mono.result(*quiet)[0].period == 0.0F && k_mono.result(*quiet)[0].aperiodicity == 1.0F,
            "silence: no pitch, aperiodicity 1");
    }

} // namespace


int main() {
#if defined(__SSE__)
    _mm_setcsr(_mm_getcsr() | 0x8040U); // the thread flushes subnormals, as the library assumes
#endif
    std::printf(
        "check: configuration %zu bytes; state %zu mono, %zu stereo, %zu double; the sinc's rows %zu, in float\n",
        sizeof(mono), sizeof(mono::state), sizeof(stereo::state), sizeof(golden::state),
        sizeof(sketch::sinc::table<float>));
    ranges();
    splits();
    memory();
    bad_input();
    outside();
    designs();
    channels();
    beside();
    buffers();
    chains<2>();
    chains<3>();
    chains<4>();
    chains<8>();
    chains<16>();
    std::printf(g_failed == 0 ? "check: every one held\n" : "check: %d FAILED\n", g_failed);
    return g_failed == 0 ? 0 : 1;
}
