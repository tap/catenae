/// @file test_svf_fixed.cpp
/// @brief svf in q15, q31 and Q4.27 (include/catenae/svf.h, svf_design.h): what its states reach,
/// where they rest and what from_spec() accepts, each measured and printed.
//
// Copyright 2026 Timothy Place

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <type_traits>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/svf.h"
#include "catenae/svf_design.h"
#include "catenae_test/harness.h"
#include "svf_fixed_fingerprints.h"
#include "svf_reference.h"

namespace {

    using catenae::q15;
    using catenae::q31;
    using catenae::q4_27;
    using catenae::svf_response;
    using svf_reference::spec;

    template <typename T>
    class svf_fixed_formats : public ::testing::Test {};

    using formats = ::testing::Types<q15, q31, q4_27>;
    TYPED_TEST_SUITE(svf_fixed_formats, formats, );

    template <typename S>
    using raw_t = catenae::storage_t<S>;

    /// One of S's states: an int64, or an int32 in q15.
    template <typename S>
    using state_t = catenae::detail::svf_state_t<S>;

    /// S's full scale in a state, 2^55 in an int64 and 2^25 in q15's int32, and a state's limit
    /// and a joint's, in a state's last bit and in full scales: 180 and 64, or 45 and 16.
    template <typename S>
    constexpr double full_scale =
        static_cast<double>(std::uint64_t{1} << (8u * sizeof(state_t<S>) - 1u
                                                 - static_cast<unsigned>(catenae::detail::k_svf_headroom<state_t<S>>)));

    template <typename S>
    constexpr double state_limit = static_cast<double>(catenae::detail::k_svf_state_limit<state_t<S>>);

    template <typename S>
    constexpr double limit_scales = state_limit<S> / full_scale<S>;

    template <typename S>
    constexpr raw_t<S> most = std::numeric_limits<raw_t<S>>::max();

    template <typename S>
    constexpr raw_t<S> least = std::numeric_limits<raw_t<S>>::min();

    template <typename S>
    const char* format_name() {
        if constexpr (std::is_same<S, q15>::value) {
            return "q15";
        }
        else if constexpr (std::is_same<S, q31>::value) {
            return "q31";
        }
        else {
            return "Q4.27";
        }
    }

    /// A stage with its state, driven a frame at a time or a buffer at a time.
    template <typename S, std::size_t Ch, std::size_t Sections>
    struct rig {
        using stage_t  = catenae::svf<S, Ch, Sections>;
        using design_t = catenae::svf_design<S, Sections>;

        stage_t                 stage;
        typename stage_t::state st{};
        catenae::no_workspace   ws{};

        explicit rig(const design_t& d)
        : stage(d) {
            stage.reset(st);
        }

        void run(const std::vector<raw_t<S>>& in, std::vector<raw_t<S>>& out) {
            out.resize(in.size());
            const std::size_t wrote =
                stage.run(st, ws, catenae::span<const raw_t<S>>(in), catenae::span<raw_t<S>>(out));
            EXPECT_EQ(wrote, in.size() / Ch);
        }

        /// The largest of the channel's states, in full scales.
        double largest_state(std::size_t ch) const {
            double m = 0.0;
            for (const auto& section : st.ic[ch]) {
                for (const state_t<S> v : section) {
                    m = std::max(m, std::fabs(static_cast<double>(v)) / full_scale<S>);
                }
            }
            return m;
        }
    };

    /// The frames in which a section of words decays from S's states' limit to below their last
    /// bit, a quarter more, from the radius of its poles: `r^2 = (1 - g k + g^2) / (1 + g k + g^2)`
    /// for k up to 2. The kernel's own tail is shorter; this is what a test waits.
    template <typename S>
    std::size_t frames_to_rest(double g, double k) {
        const double r2    = (1.0 - g * k + g * g) / (1.0 + g * k + g * g);
        const double decay = -0.5 * std::log(r2);
        return static_cast<std::size_t>(1.25 * std::log(state_limit<S>) / decay) + 1000;
    }

    /// A section's row of a response at a corner and Q, rounded to the words.
    inline std::array<std::int32_t, 5> words_of(svf_response r, double f, double q) {
        const svf_reference::row    row = svf_reference::row_of(r, f, q);
        std::array<std::int32_t, 5> w{};
        const double                v[5] = {row.g, row.k, row.m0, row.m1, row.m2};
        for (std::size_t j = 0; j < 5; ++j) {
            w[j] = static_cast<std::int32_t>(std::llround(v[j] * 67108864.0));
        }
        return w;
    }

    /// A raw sample of S as a value, in the units of 1: a q15's or a q31's full scale, a sixteenth
    /// of Q4.27's range.
    template <typename S>
    constexpr double unit = static_cast<double>(std::int64_t{1} << catenae::format_traits<S>::fraction_bits);

    /// A cascade run in double, with no rounding and no limit: each section `g`, its mixes and
    /// its `a1` and `a2`, Simper's frame.
    template <std::size_t Sections>
    struct double_model {
        struct section {
            double g;
            double a1;
            double a2;
            double m0;
            double m1;
            double m2;
            double ic1;
            double ic2;
        };

        std::array<section, Sections> sections{};

        /// The output for `v0`, the states moved on.
        double frame(double v0) {
            for (section& s : sections) {
                const double v3 = v0 - s.ic2;
                const double v1 = s.a1 * s.ic1 + s.a2 * v3;
                const double v2 = s.ic2 + s.g * v1;
                s.ic1           = 2.0 * v1 - s.ic1;
                s.ic2           = 2.0 * v2 - s.ic2;
                v0              = s.m0 * v0 + s.m1 * v1 + s.m2 * v2;
            }
            return v0;
        }
    };

    /// A fixed design's own words in double: its rows, and its `a1` and `a2` as it holds them.
    template <typename S, std::size_t Sections>
    double_model<Sections> model_of_words(const catenae::svf_design<S, Sections>& d) {
        double_model<Sections> m;
        for (std::size_t s = 0; s < Sections; ++s) {
            const auto& w = d.rows()[s];
            const auto& a = d.derived()[s];
            m.sections[s] = {w[0] / 67108864.0,
                             a[0] / 1073741824.0,
                             a[1] / 1073741824.0,
                             w[2] / 67108864.0,
                             w[3] / 67108864.0,
                             w[4] / 67108864.0,
                             0.0,
                             0.0};
        }
        return m;
    }

    /// One section of the ideal design of a response, in double: the card's row and the exact
    /// `a1` and `a2`.
    inline double_model<1> ideal_of(svf_response r, double f, double q, double gain_db = 0.0) {
        const svf_reference::row row = svf_reference::row_of(r, f, q, gain_db);
        const double             a1  = 1.0 / (1.0 + row.g * (row.g + row.k));
        double_model<1>          m;
        m.sections[0] = {row.g, a1, row.g * a1, row.m0, row.m1, row.m2, 0.0, 0.0};
        return m;
    }

    /// Whether a1 is above 2^82 / d, exactly: a1 d against 2^82, in 32-bit limbs.
    inline bool above_quotient(std::uint32_t a1, std::uint64_t d) {
        const std::uint64_t     lo  = (d & 0xffffffffu) * a1;
        const std::uint64_t     hi  = (d >> 32u) * a1 + (lo >> 32u); // a1 d = hi 2^32 + (lo mod 2^32)
        constexpr std::uint64_t top = std::uint64_t{1} << 50u;       // 2^82 = 2^50 2^32
        return hi > top || (hi == top && (lo & 0xffffffffu) != 0);
    }

    /// How far a1 is below 2^82 / d, in its last bit: its sign exact, its size in double, which
    /// is right to 2^-22 of the bit.
    inline double below_quotient(std::uint32_t a1, std::uint64_t d) {
        const double gap = 4835703278458516698824704.0 / static_cast<double>(d) - static_cast<double>(a1);
        return above_quotient(a1, d) ? std::min(gap, -0.0) : std::max(gap, 0.0);
    }

    /// The bounds the tests hold, each the requirement's: the reciprocal below 2^82 / d when a
    /// design is made (1.000745 measured) and on a ramp's frames (1.163), in its last bit; and
    /// the stage against the ideal design in dB of 1 (-76.6 at 1e-4 and Q 100).
    constexpr double reciprocal_bound      = 1.001;
    constexpr double ramp_reciprocal_bound = 1.2;
    constexpr double ideal_limit_db        = -76.0;

#if !defined(CATENAE_TEST_EMULATED)
    /// The requirement's range for the stage against the model of its words, in dB of 1 to a
    /// tenth, from its lowest to its highest, and what rounding to the sample's last bit gives.
    template <typename S>
    constexpr std::array<double, 3> words_range() {
        return std::is_same<S, q15>::value   ? std::array<double, 3>{-101.1, -100.1, -101.1}
               : std::is_same<S, q31>::value ? std::array<double, 3>{-197.5, -197.4, -197.4}
                                             : std::array<double, 3>{-173.4, -173.3, -173.3};
    }
#endif

    /// The stage against the model of its own words, in dB of 1: within half a dB of what
    /// rounding to the sample's last bit alone gives where the states hold 24 bits below it, and
    /// within 1.5 dB in q15, whose 10 bits show at a sharp low corner (1.0 dB at 1e-4 and Q 30).
    template <typename S>
    double word_floor() {
        const double over = std::is_same<S, q15>::value ? 1.5 : 0.5;
        return 20.0 * std::log10(1.0 / (unit<S> * std::sqrt(12.0))) + over;
    }

    // --- Steps -------------------------------------------------------------------------------

    /// The largest distance of any channel's output from its `want`, over the design's tail and
    /// 256 frames more with each channel's step held, from the tail's end on: 0 where every
    /// channel has settled on its own by then.
    template <typename S, std::size_t Sections>
    long step_miss(const catenae::svf_design<S, Sections>& d, const std::array<raw_t<S>, 8>& levels,
                   const std::array<raw_t<S>, 8>& want) {
        rig<S, 8, Sections>   one(d);
        const std::size_t     hold  = d.tail_frames() + 256;
        const std::size_t     block = 4096;
        std::vector<raw_t<S>> in(block * 8);
        std::vector<raw_t<S>> out;
        for (std::size_t n = 0; n < block; ++n) {
            for (std::size_t c = 0; c < 8; ++c) {
                in[n * 8 + c] = levels[c];
            }
        }
        long worst = 0;
        for (std::size_t at = 0; at < hold; at += block) {
            one.run(in, out);
            for (std::size_t n = 0; n < block && at + n < hold; ++n) {
                for (std::size_t c = 0; c < 8 && at + n >= d.tail_frames(); ++c) {
                    const auto gap = static_cast<long>(std::llabs(static_cast<long long>(out[n * 8 + c]) - want[c]));
                    worst          = std::max(worst, gap);
                }
            }
        }
        return worst;
    }

    /// The same, each channel's `want` its own input.
    template <typename S, std::size_t Sections>
    long step_miss(const catenae::svf_design<S, Sections>& d, const std::array<raw_t<S>, 8>& levels) {
        return step_miss(d, levels, levels);
    }

    /// Whether every channel's output settles on its `want` by the design's tail.
    template <typename S, std::size_t Sections>
    bool settles(const catenae::svf_design<S, Sections>& d, const std::array<raw_t<S>, 8>& levels,
                 const std::array<raw_t<S>, 8>& want) {
        return step_miss(d, levels, want) == 0;
    }

    /// Whether every channel's output settles on its own input by the design's tail.
    template <typename S, std::size_t Sections>
    bool settles(const catenae::svf_design<S, Sections>& d, const std::array<raw_t<S>, 8>& levels) {
        return step_miss(d, levels) == 0;
    }

    /// q15's lowest corner by response, below which its steps and its rest are stated, not
    /// exact: 10 bits below the sample, a rounding's error at a low corner reaches the sample.
    inline double q15_lowest(svf_response r) {
        switch (r) {
        case svf_response::lowpass:
        case svf_response::peak:
        case svf_response::allpass:
            return 1e-3;
        case svf_response::highpass:
        case svf_response::bandpass:
        case svf_response::notch:
            return 5e-4;
        case svf_response::bell:
            return 2e-3;
        case svf_response::low_shelf:
            return 0.01;
        case svf_response::high_shelf:
            return 5e-3;
        case svf_response::morph:
            break;
        }
        return 1e-3;
    }

    /// The most a q15 low-pass's step misses by below its lowest corner, in the sample's last bit.
    constexpr long q15_step_limit = 6;

    // A low-pass settles from a step on the input's own value, whatever its level, in each
    // format: steps of full scale either way, of the last bit either way, of 327 and -7345 and of
    // two random levels, held for the design's tail. In q15 below its lowest corner, 1e-3, it
    // settles within a stated few of the sample's last bit. It prints, at each corner and Q it
    // ran, "yes" or how far it missed, which is the lowest frequency each format holds.
    //
    // @relation(CAT-SVF-024, scope=function)
    TYPED_TEST(svf_fixed_formats, AStepSettlesOnItsInputExactly) {
        using sample = TypeParam;
        catenae_test::signal               noise(0x5f3759dfu);
        const std::array<raw_t<sample>, 8> levels = {most<sample>,
                                                     least<sample>,
                                                     raw_t<sample>{1},
                                                     raw_t<sample>{-1},
                                                     raw_t<sample>{327},
                                                     raw_t<sample>{-7345},
                                                     noise.next<raw_t<sample>>(),
                                                     noise.next<raw_t<sample>>()};
#if defined(CATENAE_TEST_EMULATED)
        const std::vector<double> corners = {1e-2, 0.1}; // 1e-4 is a million frames a design
        const std::vector<double> qs      = {0.7071, 4.0};
#else
        const std::vector<double> corners = {1e-4, 1e-3, 1e-2, 0.1, 0.3, 0.45};
        const std::vector<double> qs      = {0.5, 0.7071, 1.0, 4.0, 20.0};
#endif
        std::printf("%s: low-passes settled on 8 steps each, or the most they missed by in the last bit (one section "
                    "by Q; four, the Butterworth of order 8):\n",
                    format_name<sample>());
        std::printf("  corner   ");
        for (const double q : qs) {
            std::printf("  Q %-6g", q);
        }
        std::printf("  four\n");
        const auto report = [](double f, long miss, const char* what) {
            const bool below = std::is_same<sample, q15>::value && f < q15_lowest(svf_response::lowpass);
            const long limit = below ? q15_step_limit : 0;
            char       cell[16];
            std::snprintf(cell, sizeof cell, "%ld", miss);
            std::printf("  %-8s", miss == 0 ? "yes" : cell);
            EXPECT_LE(miss, limit) << format_name<sample>() << " at " << f << ", " << what;
        };
        for (const double f : corners) {
            std::printf("  %-8g ", f);
            for (const double q : qs) {
                const auto d = catenae::svf_design<sample, 1>::from_spec(spec<sample>(svf_response::lowpass, f, q));
                if (std::is_same<sample, q15>::value && !d && f >= 0.45) {
                    std::printf("  %-8s", "refused"); // q15's set takes Q 4 at 0.45
                    continue;
                }
                ASSERT_TRUE(d.has_value()) << f << ", Q " << q;
                report(f, step_miss(*d, levels), "one section");
            }
            const auto d = catenae::svf_design<sample, 4>::from_spec(spec<sample>(svf_response::lowpass, f));
            ASSERT_TRUE(d.has_value()) << f << ", four sections";
            report(f, step_miss(*d, levels), "four sections");
            std::printf("\n");
        }
    }

    // --- Saturation and rest -----------------------------------------------------------------

    /// What a stage did after its drive: the frames after which every output was 0, the largest
    /// state the drive reached in full scales, and the largest output over the last 2,048 frames.
    struct recovery {
        std::size_t quiet_from;
        double      reached;
        long        after;
    };

    /// Drives the first two of six channels, full-scale noise and a full-scale square at the
    /// corner, for `drive` frames, and sets the other four's states at random within the limit;
    /// the largest state the two reached, in full scales.
    template <typename S>
    double drive_into_saturation(rig<S, 6, 1>& one, catenae_test::signal& noise, double f, std::size_t drive) {
        const std::size_t     block = 1024;
        std::vector<raw_t<S>> in(block * 6, raw_t<S>{0});
        std::vector<raw_t<S>> out;
        const double          period  = 1.0 / f;
        double                reached = 0.0;
        for (std::size_t at = 0; at < drive; at += block) {
            for (std::size_t n = 0; n < block; ++n) {
                const double phase = std::fmod(static_cast<double>(at + n), period) / period;
                in[n * 6 + 0]      = noise.next<raw_t<S>>();
                in[n * 6 + 1]      = phase < 0.5 ? most<S> : least<S>;
            }
            one.run(in, out);
            reached = std::max({reached, one.largest_state(0), one.largest_state(1)});
        }
        for (std::size_t c = 2; c < 6; ++c) {
            for (auto& v : one.st.ic[c][0]) {
                const double u = static_cast<double>(noise.next<std::int32_t>()) / 2147483648.0;
                v              = static_cast<state_t<S>>(u * state_limit<S>);
            }
        }
        return reached;
    }

    /// Six channels of one section's words, from rest: full-scale noise, a full-scale square at
    /// the corner and four random states within the limit; then zero input for `limit` frames and
    /// 2,048 more.
    template <typename S>
    recovery back_to_rest(const catenae::svf_design<S, 1>& d, double f, std::size_t drive, std::size_t limit,
                          std::uint32_t seed) {
        rig<S, 6, 1>          one(d);
        catenae_test::signal  noise(seed);
        const std::size_t     block = 1024;
        std::vector<raw_t<S>> in(block * 6, raw_t<S>{0});
        std::vector<raw_t<S>> out;
        recovery              got{0, drive_into_saturation(one, noise, f, drive), 0};
        for (std::size_t at = 0; at < limit + 2048; at += block) {
            one.run(in, out);
            for (std::size_t n = 0; n < block; ++n) {
                for (std::size_t c = 0; c < 6; ++c) {
                    const auto v = static_cast<long>(out[n * 6 + c]);
                    if (v != 0) {
                        got.quiet_from = at + n + 1;
                    }
                    if (at + n >= limit) {
                        got.after = std::max(got.after, std::labs(v));
                    }
                }
            }
        }
        return got;
    }

    // A stage driven into its limit by full-scale noise and by a full-scale square at its corner,
    // and one whose states are set anywhere within the limit, return to an output of 0 on zero
    // input and stay there. In q31 and Q4.27 that is at corners to 0.49 and Q to 100, from tables
    // from_spec() would refuse. In q15 it is for the designs from_spec() accepts, from each response's
    // lowest corner; below it the output comes to rest within the design's residue. It prints
    // the frames each took against the decay of its poles from the limit.
    //
    // @relation(CAT-SVF-027, scope=function)
    TYPED_TEST(svf_fixed_formats, ASaturatedStageComesBackToRest) {
        using sample = TypeParam;
        struct point {
            double f;
            double q;
        };
#if defined(CATENAE_TEST_EMULATED)
        const std::vector<point>        grid      = {{0.1, 30.0}, {0.4, 100.0}};
        const std::vector<svf_response> responses = {svf_response::lowpass, svf_response::peak};
#else
        const std::vector<svf_response> responses = {svf_response::lowpass, svf_response::highpass,
                                                     svf_response::bandpass, svf_response::peak};
        const std::vector<point>        grid = {{1e-4, 0.5},   {1e-4, 5.0},    {1e-3, 30.0},  {0.01, 100.0}, {0.1, 0.5},
                                                {0.1, 30.0},   {0.1, 100.0},   {0.25, 100.0}, {0.4, 5.0},    {0.4, 100.0},
                                                {0.45, 100.0}, {0.49, 0.7071}, {0.49, 100.0}};
#endif
        constexpr bool narrow = std::is_same<sample, q15>::value;
        std::printf("%s: frames from the drive's end to an output of 0 that stays, of the poles' decay from the "
                    "limit; below q15's lowest corner, the output then and the residue, in the last bit:\n",
                    format_name<sample>());
        std::printf("  corner   Q        response    reached   frames      decay       made?\n");
        std::uint32_t seed = 11;
        for (const point p : grid) {
            for (const svf_response r : responses) {
                const auto        w    = words_of(r, p.f, p.q);
                const std::size_t rest = frames_to_rest<sample>(w[0] / 67108864.0, w[1] / 67108864.0);
                const auto        made = catenae::svf_design<sample, 1>::from_spec(spec<sample>(r, p.f, p.q));
                if (narrow && !made) {
                    std::printf("  %-8g %-8g %-10s  refused\n", p.f, p.q, svf_reference::name_of(r));
                    continue;
                }
                const catenae::svf_numbers numbers = {0.0f, 0.0f, rest, rest, 0.0f};
                const auto  d     = narrow ? *made : catenae::svf_design<sample, 1>::from_table({w}, numbers);
                const auto  drive = std::min<std::size_t>(4 * rest / 5, 1u << 17);
                const auto  back  = back_to_rest(d, p.f, drive, rest, ++seed);
                const bool  below = narrow && p.f < q15_lowest(r);
                const char* what  = svf_reference::name_of(r);
                if (below) {
                    const auto residue = static_cast<long>(static_cast<double>(d.flush_residue()) * unit<sample>);
                    std::printf("  %-8g %-8g %-10s  %7.2f  rests at %ld, its residue %ld\n", p.f, p.q, what,
                                back.reached, back.after, residue);
                    EXPECT_LE(back.after, residue) << format_name<sample>() << " " << what << " at " << p.f;
                }
                else {
                    std::printf("  %-8g %-8g %-10s  %7.2f  %8zu    %8zu    %s\n", p.f, p.q, what, back.reached,
                                back.quiet_from, rest, made ? "yes" : "no");
                    EXPECT_LE(back.quiet_from, rest)
                        << format_name<sample>() << " " << what << " at " << p.f << ", Q " << p.q;
                }
                EXPECT_LE(back.reached, limit_scales<sample>);
            }
        }
    }

    /// The largest output on two channels from zero input, over the design's tail and as long
    /// again after it, from 8,192 frames of full-scale noise.
    template <typename S, std::size_t Sections>
    std::int64_t rest_after_noise(const catenae::svf_design<S, Sections>& d) {
        rig<S, 2, Sections>   one(d);
        catenae_test::signal  noise(7);
        const std::size_t     block = 1024;
        std::vector<raw_t<S>> in(block * 2);
        std::vector<raw_t<S>> out;
        for (std::size_t at = 0; at < 8 * block; at += block) {
            for (raw_t<S>& v : in) {
                v = noise.next<raw_t<S>>();
            }
            one.run(in, out);
        }
        std::fill(in.begin(), in.end(), raw_t<S>{0});
        std::int64_t after = 0;
        for (std::size_t at = 0; at < 2 * d.tail_frames() + block; at += block) {
            one.run(in, out);
            if (at >= d.tail_frames()) {
                for (const raw_t<S> v : out) {
                    after = std::max<std::int64_t>(after, std::abs(static_cast<std::int64_t>(v)));
                }
            }
        }
        return after;
    }

    // A design from_spec() gives, after a history of full-scale noise, gives an output from zero input
    // within its residue after its tail, and holds it. In q31 and Q4.27 that output and the
    // residue are 0; in q15 they are 0 from each response's lowest corner, and below it the
    // output is at most the residue, which states it.
    //
    // @relation(CAT-SVF-025, scope=function)
    TYPED_TEST(svf_fixed_formats, AfterItsTailTheOutputFromZeroInputIsItsResidue) {
        using sample = TypeParam;
        struct point {
            double       f;
            double       q;
            svf_response r;
        };
        constexpr bool narrow = std::is_same<sample, q15>::value;
#if defined(CATENAE_TEST_EMULATED)
        const std::vector<point> grid = {{0.1, 4.0, svf_response::peak}, {0.4, 0.7071, svf_response::lowpass}};
#else
        // q15's Qs are within its accepted set: 30 at 0.1, 1 at 0.49.
        const std::vector<point> grid = {{1e-4, 0.7071, svf_response::lowpass},
                                         {1e-3, 4.0, svf_response::bandpass},
                                         {0.01, 20.0, svf_response::peak},
                                         {0.1, 0.5, svf_response::highpass},
                                         {0.1, narrow ? 30.0 : 64.0, svf_response::notch},
                                         {0.25, 10.0, svf_response::allpass},
                                         {0.4, 0.7071, svf_response::lowpass},
                                         {0.49, narrow ? 1.0 : 2.0, svf_response::highpass}};
#endif
        std::printf("%s: zero input after full-scale noise, for the tail and as long again:\n", format_name<sample>());
        std::printf("  corner   Q        response    tail        residue (last bit)   largest output after it\n");
        for (const point p : grid) {
            const auto d = catenae::svf_design<sample, 1>::from_spec(spec<sample>(p.r, p.f, p.q));
            ASSERT_TRUE(d.has_value()) << p.f << ", Q " << p.q;
            const std::int64_t after = rest_after_noise(*d);
            const auto residue = static_cast<std::int64_t>(static_cast<double>(d->flush_residue()) * unit<sample>);
            std::printf("  %-8g %-8g %-10s  %8zu    %-8lld             %lld\n", p.f, p.q, svf_reference::name_of(p.r),
                        d->tail_frames(), static_cast<long long>(residue), static_cast<long long>(after));
            const char* what = svf_reference::name_of(p.r);
            EXPECT_LE(after, residue) << format_name<sample>() << " " << what << " at " << p.f;
            if (!narrow || p.f >= q15_lowest(p.r)) {
                EXPECT_EQ(after, 0) << format_name<sample>() << " " << what << " at " << p.f;
            }
            if (!narrow) {
                EXPECT_EQ(residue, 0) << format_name<sample>() << " " << what << " at " << p.f;
            }
        }
    }

    /// The summed magnitude of the output's response, over `frames`, to a unit at one node of
    /// section `from`: its input (node 0, a joint), `v1` (1) or `v2` (2).
    template <std::size_t Sections>
    double response_magnitude(const double_model<Sections>& m, std::size_t from, int node, std::size_t frames) {
        std::array<std::array<double, 2>, Sections> ic{};
        double                                      sum = 0.0;
        for (std::size_t n = 0; n < frames; ++n) {
            const double hit = n == 0 ? 1.0 : 0.0;
            double       v0  = node == 0 ? hit : 0.0;
            for (std::size_t s = from; s < Sections; ++s) {
                const auto&  w  = m.sections[s];
                const bool   at = s == from;
                const double v3 = v0 - ic[s][1];
                const double v1 = w.a1 * ic[s][0] + w.a2 * v3 + (at && node == 1 ? hit : 0.0);
                const double v2 = ic[s][1] + w.g * v1 + (at && node == 2 ? hit : 0.0);
                ic[s][0]        = 2.0 * v1 - ic[s][0];
                ic[s][1]        = 2.0 * v2 - ic[s][1];
                v0              = w.m0 * v0 + w.m1 * v1 + w.m2 * v2;
            }
            sum += std::fabs(v0);
        }
        return sum;
    }

    /// Half the sum of the magnitudes of the output's response to each of a fixed design's
    /// roundings, through the sections after it, over its practical tail, in double from its own
    /// words: each section's `v1` and `g v1`, and each joint. In a state's last bit.
    template <typename S, std::size_t Sections>
    double rounding_bound(const catenae::svf_design<S, Sections>& d) {
        const auto m     = model_of_words(d);
        double     bound = 0.0;
        for (std::size_t from = 0; from < Sections; ++from) {
            for (int node = from == 0 ? 1 : 0; node < 3; ++node) {
                bound += 0.5 * response_magnitude(m, from, node, d.practical_tail_frames());
            }
        }
        return bound;
    }

    /// A design of the residue's grid.
    struct rest_case {
        svf_response r;
        double       f;
        double       q;
        double       gain_db;
        double       resonance;
        std::size_t  sections;
    };

#if !defined(CATENAE_TEST_EMULATED)
    /// The residue's grid: four responses at five corners and five Qs, low-passes and all-passes
    /// of four sections, and the bell, the shelves, the notch and the all-pass at the low corners.
    inline std::vector<rest_case> rest_cases() {
        std::vector<rest_case> cases;
        for (const svf_response r :
             {svf_response::lowpass, svf_response::highpass, svf_response::bandpass, svf_response::peak}) {
            for (const double f : {1e-4, 1e-3, 0.01, 0.1, 0.4}) {
                for (const double q : {0.5, 0.7071, 5.0, 30.0, 100.0}) {
                    cases.push_back({r, f, q, 0.0, 0.0, 1});
                }
            }
        }
        for (const svf_response r : {svf_response::lowpass, svf_response::allpass}) {
            for (const double f : {1e-4, 0.01, 0.3}) {
                for (const double z : {0.0, 0.9}) {
                    cases.push_back({r, f, svf_reference::butter, 0.0, z, 4});
                }
            }
        }
        for (const double f : {1e-4, 2e-4, 5e-4, 1e-3, 2e-3, 5e-3, 0.01}) {
            cases.push_back({svf_response::low_shelf, f, 0.7071, 24.0, 0.0, 1});
            cases.push_back({svf_response::high_shelf, f, 0.7071, 24.0, 0.0, 1});
            cases.push_back({svf_response::bell, f, 1.0, 24.0, 0.0, 1});
            cases.push_back({svf_response::notch, f, 0.7071, 0.0, 0.0, 1});
            cases.push_back({svf_response::allpass, f, 0.7071, 0.0, 0.0, 1});
        }
        return cases;
    }
#endif

    /// A design's residue in the sample's last bit, and the floor of the rounding bound, in double
    /// from its words, with the half added; or -1 and -1 where from_spec() refuses it.
    template <typename S, std::size_t Sections>
    std::pair<long, long> residue_against_bound(const rest_case& c) {
        const auto d = catenae::svf_design<S, Sections>::from_spec(spec<S>(c.r, c.f, c.q, c.gain_db, 0.0, c.resonance));
        if (!d) {
            return {-1, -1};
        }
        const double scale = std::ldexp(1.0, -catenae::detail::k_svf_below<S>);
        const auto   mine  = static_cast<long>(static_cast<double>(d->flush_residue()) * unit<S>);
        return {mine, static_cast<long>(std::floor(rounding_bound(*d) * scale + 0.5))};
    }

    // A fixed design's residue is the most its output's integer can be after the exact tail: the
    // bound of each rounding through the sections after it to the output, from its words, a part
    // in 1,024 more, with what the states still hold and the output's half bit. It is that bound
    // as a double computes it from the design's words, or one more; it prints both over the grid.
    // In q31 and Q4.27 it is 0 at every design from_spec() accepts; in q15 it is 0 from 0.1 of the
    // rate and at most a few of the last bit at 1e-4 but at a sharp resonance or a boost.
    //
    // @relation(CAT-SVF-DESIGN-030, scope=function)
    TYPED_TEST(svf_fixed_formats, TheResidueIsTheBoundOfTheRoundings) {
        using sample = TypeParam;
#if defined(CATENAE_TEST_EMULATED)
        const std::vector<rest_case> cases = {{svf_response::lowpass, 0.1, 0.7071, 0.0, 0.0, 1},
                                              {svf_response::peak, 0.1, 20.0, 0.0, 0.0, 1}};
#else
        const std::vector<rest_case> cases = rest_cases();
#endif
        std::printf("%s: the residue in the last bit, and the rounding bound's floor with the half added, in "
                    "double; '-' where from_spec() refuses:\n",
                    format_name<sample>());
        std::printf("  response    corner   N  Q/res   dB    residue  bound\n");
        for (const rest_case& c : cases) {
            const auto got =
                c.sections == 1 ? residue_against_bound<sample, 1>(c) : residue_against_bound<sample, 4>(c);
            const char* what = svf_reference::name_of(c.r);
            if (got.first < 0) {
                std::printf("  %-10s  %-7g  %zu  %-6g  %-4g  -\n", what, c.f, c.sections,
                            c.sections == 1 ? c.q : c.resonance, c.gain_db);
                continue;
            }
            std::printf("  %-10s  %-7g  %zu  %-6g  %-4g  %-7ld  %ld\n", what, c.f, c.sections,
                        c.sections == 1 ? c.q : c.resonance, c.gain_db, got.first, got.second);
            EXPECT_GE(got.first, got.second) << format_name<sample>() << " " << what << " at " << c.f;
            EXPECT_LE(got.first, got.second + 1) << format_name<sample>() << " " << what << " at " << c.f;
            if (!std::is_same<sample, q15>::value) {
                EXPECT_EQ(got.first, 0) << format_name<sample>() << " " << what << " at " << c.f;
            }
            else if (c.f >= 0.1) {
                EXPECT_EQ(got.first, 0) << format_name<sample>() << " " << what << " at " << c.f;
            }
        }
#if !defined(CATENAE_TEST_EMULATED)
        if (std::is_same<sample, q15>::value) {
            // The residues the requirement quotes in q15, below its lowest corners.
            const std::pair<rest_case, long> quoted[] = {
                {{svf_response::lowpass, 1e-4, 0.7071, 0.0, 0.0, 1}, 4},
                {{svf_response::lowpass, 1e-4, 30.0, 0.0, 0.0, 1}, 119},
                {{svf_response::peak, 1e-4, 30.0, 0.0, 0.0, 1}, 238},
                {{svf_response::lowpass, 1e-4, svf_reference::butter, 0.0, 0.9, 4}, 348},
                {{svf_response::allpass, 1e-4, 0.7071, 0.0, 0.0, 1}, 9},
                {{svf_response::bell, 1e-4, 1.0, 24.0, 0.0, 1}, 59},
                {{svf_response::high_shelf, 1e-4, 0.7071, 24.0, 0.0, 1}, 25},
                {{svf_response::low_shelf, 2e-4, 0.7071, 24.0, 0.0, 1}, 56},
            };
            for (const auto& pin : quoted) {
                const rest_case& c = pin.first;
                const auto       got =
                    c.sections == 1 ? residue_against_bound<sample, 1>(c) : residue_against_bound<sample, 4>(c);
                EXPECT_EQ(got.first, pin.second) << svf_reference::name_of(c.r) << " at " << c.f;
            }
        }
#endif
    }

#if !defined(CATENAE_TEST_EMULATED)
    /// What a q15 section's words rest on from a constant input x: `v1` 0 and `v2` its input, so
    /// `(m0 + m2) x`, rounded as the kernel rounds and saturated to the sample.
    inline raw_t<q15> q15_at_rest(const catenae::svf_design<q15, 1>& d, raw_t<q15> x) {
        const std::int64_t sum = (static_cast<std::int64_t>(d.rows()[0][2]) + d.rows()[0][4]) * x;
        const std::int64_t y   = catenae::shift_right(sum + (std::int64_t{1} << 25), 26);
        return static_cast<raw_t<q15>>(std::min<std::int64_t>(32767, std::max<std::int64_t>(-32768, y)));
    }

    /// A kind of q15 design, its lowest corner and what it does below it, as the card states:
    /// the most a step misses by and the most it rests at after noise, in the last bit.
    struct q15_kind {
        svf_response r;
        double       q;
        double       gain_db;
        double       lowest;
        std::int64_t miss;
        std::int64_t rest;
    };

    // In q15 each response has a lowest corner of twelve from 1e-4 to 0.4 of the rate, its row of
    // the card's table, above which a step of eight levels settles exactly on what the words give
    // at rest and zero input after noise is 0; below it a step misses and the output rests by at
    // most the stated few of the sample's last bit. It prints, for each kind, the lowest corner
    // from which every corner behaved and the largest miss and rest it saw below it.
    //
    // @relation(CAT-SVF-030, scope=function)
    TEST(svf_fixed, Q15sLowestCornersAreItsTable) {
        const std::array<double, 12>    corners = {1e-4, 2e-4, 5e-4, 1e-3, 2e-3, 5e-3, 0.01, 0.02, 0.05, 0.1, 0.2, 0.4};
        const std::array<raw_t<q15>, 8> levels  = {32767, -32768, 1, -1, 327, -7345, 12345, -23456};
        const std::array<q15_kind, 15>  kinds   = {{{svf_response::lowpass, 0.7071, 0.0, 1e-3, 2, 1},
                                                    {svf_response::lowpass, 10.0, 0.0, 5e-4, 2, 1},
                                                    {svf_response::highpass, 0.7071, 0.0, 5e-4, 2, 2},
                                                    {svf_response::highpass, 10.0, 0.0, 5e-4, 2, 2},
                                                    {svf_response::bandpass, 0.7071, 0.0, 5e-4, 2, 2},
                                                    {svf_response::bandpass, 10.0, 0.0, 5e-4, 2, 1},
                                                    {svf_response::peak, 0.7071, 0.0, 1e-3, 4, 3},
                                                    {svf_response::peak, 10.0, 0.0, 1e-3, 3, 3},
                                                    {svf_response::notch, 0.7071, 0.0, 5e-4, 2, 2},
                                                    {svf_response::notch, 10.0, 0.0, 1e-4, 0, 0},
                                                    {svf_response::allpass, 0.7071, 0.0, 1e-3, 4, 4},
                                                    {svf_response::allpass, 10.0, 0.0, 1e-4, 0, 0},
                                                    {svf_response::bell, 1.0, 24.0, 2e-3, 6, 2},
                                                    {svf_response::low_shelf, 0.7071, 24.0, 0.01, 15, 19},
                                                    {svf_response::high_shelf, 0.7071, 24.0, 5e-3, 12, 13}}};
        std::printf("q15: per response, the lowest corner from which steps settle and zero input after noise is 0, "
                    "and below it the largest miss and rest, in the last bit:\n");
        for (const q15_kind& k : kinds) {
            double       lowest = 0.0; // the lowest corner from which every one behaved
            bool         broken = false;
            std::int64_t miss   = 0;
            std::int64_t rest   = 0;
            for (auto f = corners.rbegin(); f != corners.rend(); ++f) {
                const auto d = catenae::svf_design<q15, 1>::from_spec(spec<q15>(k.r, *f, k.q, k.gain_db));
                if (!d) {
                    broken = true; // a design below the words' least g, a low shelf's at 1e-4
                    continue;
                }
                std::array<raw_t<q15>, 8> want{};
                for (std::size_t c = 0; c < 8; ++c) {
                    want[c] = q15_at_rest(*d, levels[c]);
                }
                const std::int64_t off = step_miss(*d, levels, want);
                const std::int64_t z   = rest_after_noise(*d);
                if (off != 0 || z != 0) {
                    broken = true;
                    miss   = std::max(miss, off);
                    rest   = std::max(rest, z);
                }
                else if (!broken) {
                    lowest = *f;
                }
            }
            const char* what = svf_reference::name_of(k.r);
            std::printf("  %-10s Q %-6g %4g dB: from %-7g below it a miss of %lld and a rest of %lld\n", what, k.q,
                        k.gain_db, lowest, static_cast<long long>(miss), static_cast<long long>(rest));
            // The card's lowest corner, and below it the most each kind misses by and rests at,
            // whose largest over each of the requirement's groups is its figure.
            EXPECT_EQ(lowest, k.lowest) << what << ", Q " << k.q;
            EXPECT_EQ(miss, k.miss) << what << ", Q " << k.q;
            EXPECT_EQ(rest, k.rest) << what << ", Q " << k.q;
        }
    }
#endif

    // --- What from_spec() accepts -----------------------------------------------------------------

    template <typename S, std::size_t Sections>
    bool accepted(svf_response r, double f, double q, double resonance, double gain_db = 0.0) {
        return catenae::svf_design<S, Sections>::from_spec(spec<S>(r, f, q, gain_db, 0.0, resonance)).has_value();
    }

    /// The Qs the accepted set is tabled at, and below the resonances.
    const std::vector<double> table_qs = {1, 2, 4, 6, 8, 10, 15, 20, 25, 30, 40, 50, 60, 70, 80, 90, 100};

    /// The largest Q of the table's that a section of `r` at `f` is accepted at in S, or 0:
    /// searched from the top, where a refused count stops early.
    template <typename S>
    double largest_q(svf_response r, double f, double gain_db = 0.0) {
        for (auto q = table_qs.rbegin(); q != table_qs.rend(); ++q) {
            if (accepted<S, 1>(r, f, *q, 0.0, gain_db)) {
                return *q;
            }
        }
        return 0.0;
    }

#if !defined(CATENAE_TEST_EMULATED)
    const std::vector<double> table_resonances = {0, 0.5, 0.7, 0.8, 0.85, 0.9, 0.92, 0.94, 0.95, 0.96, 0.97, 0.98, 1};

    /// The largest resonance of the table's that a cascade of `r` at `f` is accepted at in S, or -1.
    template <typename S, std::size_t Sections>
    double largest_resonance(svf_response r, double f) {
        for (auto z = table_resonances.rbegin(); z != table_resonances.rend(); ++z) {
            if (accepted<S, Sections>(r, f, svf_reference::butter, *z)) {
                return *z;
            }
        }
        return -1.0;
    }
#endif

    /// A format's accepted set as the card tables it: the largest Q at one section by corner,
    /// a bell's and two shelves' at +24 dB at 0.01, 0.1, 0.25 and 0.4, and the largest
    /// resonance of six responses at two, three and four sections there.
    struct accepted_set {
        std::array<double, 10>               one;    ///< at 0.01, 0.1, 0.2, 0.25, 0.3, 0.35, 0.4, 0.45, 0.48 and 0.49
        std::array<std::array<double, 4>, 3> boosts; ///< bell, low shelf, high shelf
        std::array<std::array<double, 4>, 6> two;    ///< low-, high-, band-pass, notch, all-pass, peak
        std::array<std::array<double, 4>, 6> three;  ///< the same
        std::array<std::array<double, 4>, 6> four;   ///< the same
    };

    /// Prints S's accepted set and holds it to `want`. The emulated legs run the one-section
    /// row's last three corners.
    template <typename S>
    void holds_accepted_set(const accepted_set& want) {
        const std::array<double, 10> corners = {0.01, 0.1, 0.2, 0.25, 0.3, 0.35, 0.4, 0.45, 0.48, 0.49};
        std::printf("%s: the largest Q accepted at one section, any response but a bell or a shelf:\n",
                    format_name<S>());
        std::printf("  corner   Q\n");
        for (std::size_t i = 0; i < corners.size(); ++i) {
#if defined(CATENAE_TEST_EMULATED)
            if (corners[i] < 0.45) { // a count at 0.01 is a second of a soft-float M4
                continue;
            }
#endif
            const double q = largest_q<S>(svf_response::lowpass, corners[i]);
            std::printf("  %-8g %g\n", corners[i], q);
            EXPECT_EQ(q, want.one[i]) << format_name<S>() << " at " << corners[i];
        }
#if !defined(CATENAE_TEST_EMULATED)
        const std::array<double, 4>       few    = {0.01, 0.1, 0.25, 0.4};
        const std::array<svf_response, 3> boosts = {svf_response::bell, svf_response::low_shelf,
                                                    svf_response::high_shelf};
        std::printf("%s: at +24 dB, the largest Q at 0.01, 0.1, 0.25 and 0.4:\n", format_name<S>());
        for (std::size_t b = 0; b < boosts.size(); ++b) {
            std::printf("  %-10s", svf_reference::name_of(boosts[b]));
            for (std::size_t i = 0; i < few.size(); ++i) {
                const double q = largest_q<S>(boosts[b], few[i], 24.0);
                std::printf("  %5g", q);
                EXPECT_EQ(q, want.boosts[b][i])
                    << format_name<S>() << " " << svf_reference::name_of(boosts[b]) << " at " << few[i];
            }
            std::printf("\n");
        }
        const std::array<svf_response, 6> cascades = {svf_response::lowpass,  svf_response::highpass,
                                                      svf_response::bandpass, svf_response::notch,
                                                      svf_response::allpass,  svf_response::peak};
        std::printf("%s: the largest resonance at 0.01, 0.1, 0.25 and 0.4:\n", format_name<S>());
        std::printf("  response    two sections                three sections              four sections\n");
        for (std::size_t c = 0; c < cascades.size(); ++c) {
            const char* what = svf_reference::name_of(cascades[c]);
            std::printf("  %-10s ", what);
            for (std::size_t i = 0; i < few.size(); ++i) {
                const double z = largest_resonance<S, 2>(cascades[c], few[i]);
                std::printf(" %5g", z);
                EXPECT_EQ(z, want.two[c][i]) << format_name<S>() << " " << what << " at " << few[i] << ", two";
            }
            std::printf("      ");
            for (std::size_t i = 0; i < few.size(); ++i) {
                const double z = largest_resonance<S, 3>(cascades[c], few[i]);
                std::printf(" %5g", z);
                EXPECT_EQ(z, want.three[c][i]) << format_name<S>() << " " << what << " at " << few[i] << ", three";
            }
            std::printf("      ");
            for (std::size_t i = 0; i < few.size(); ++i) {
                const double z = largest_resonance<S, 4>(cascades[c], few[i]);
                std::printf(" %5g", z);
                EXPECT_EQ(z, want.four[c][i]) << format_name<S>() << " " << what << " at " << few[i] << ", four";
            }
            std::printf("\n");
        }
#endif
    }

    // The accepted set, from from_spec() in q31, whose words and count Q4.27's are, and in q15, whose
    // limits are a quarter of theirs, printed and held to the card's tables: at one section the
    // largest Q of the list each corner takes, a bell's and a shelf's at +24 dB, and at two to
    // four sections the largest resonance.
    //
    // @relation(CAT-SVF-DESIGN-028, CAT-SVF-DESIGN-040, scope=function)
    TEST(svf_fixed, TheAcceptedSetIsItsTables) {
        holds_accepted_set<q31>(
            {{100, 100, 100, 80, 80, 60, 40, 20, 8, 4},
             {{{25, 25, 20, 10}, {100, 100, 100, 70}, {100, 100, 60, 20}}},
             {{{1, 1, 1, 0.98},
               {1, 1, 1, 0.98},
               {1, 1, 1, 0.98},
               {1, 1, 1, 1},
               {1, 1, 0.98, 0.96},
               {1, 1, 0.98, 0.96}}},
             {{{1, 1, 1, 1}, {1, 1, 1, 1}, {1, 1, 1, 1}, {1, 1, 1, 1}, {1, 1, 0.97, 0.95}, {0.97, 0.97, 0.96, 0.92}}},
             {{{1, 1, 1, 1}, {1, 1, 1, 1}, {1, 1, 1, 1}, {1, 1, 1, 1}, {1, 1, 0.97, 0.92}, {0.95, 0.95, 0.92, 0.85}}}});
        holds_accepted_set<q15>({{30, 30, 25, 20, 20, 15, 10, 4, 2, 1},
                                 {{{8, 8, 4, 2}, {30, 30, 30, 15}, {30, 25, 15, 4}}},
                                 {{{0.97, 0.97, 0.96, 0.92},
                                   {0.97, 0.97, 0.96, 0.92},
                                   {0.97, 0.97, 0.96, 0.92},
                                   {1, 1, 1, 1},
                                   {0.96, 0.96, 0.94, 0.85},
                                   {0.95, 0.95, 0.92, 0.85}}},
                                 {{{0.97, 0.97, 0.96, 0.92},
                                   {0.97, 0.97, 0.96, 0.92},
                                   {0.97, 0.97, 0.96, 0.92},
                                   {1, 1, 1, 1},
                                   {0.94, 0.94, 0.9, 0.8},
                                   {0.9, 0.9, 0.85, 0.7}}},
                                 {{{1, 1, 0.96, 0.92},
                                   {1, 1, 0.96, 0.92},
                                   {1, 1, 0.96, 0.92},
                                   {1, 1, 1, 1},
                                   {0.92, 0.92, 0.85, 0.7},
                                   {0.8, 0.8, 0.7, 0}}}});
    }

    // --- Each accepted design's worst input --------------------------------------------------

    /// The largest a state of a one-section stage reaches when driven by the input that reaches
    /// each state most: full scale with the sign of that state's impulse response, reversed,
    /// over the design's practical tail. In full scales.
    template <typename S>
    double worst_input_reach(const catenae::svf_design<S, 1>& d) {
        const std::size_t       n = d.practical_tail_frames();
        std::vector<state_t<S>> h1(n);
        std::vector<state_t<S>> h2(n);
        {
            rig<S, 1, 1>          one(d);
            std::vector<raw_t<S>> in(1);
            std::vector<raw_t<S>> out;
            for (std::size_t i = 0; i < n; ++i) {
                in[0] = i == 0 ? most<S> : raw_t<S>{0};
                one.run(in, out);
                h1[i] = one.st.ic[0][0][0];
                h2[i] = one.st.ic[0][0][1];
            }
        }
        double reach = 0.0;
        for (const std::vector<state_t<S>>* h : {&h1, &h2}) {
            rig<S, 1, 1>          one(d);
            std::vector<raw_t<S>> in(n);
            std::vector<raw_t<S>> out;
            for (std::size_t i = 0; i < n; ++i) {
                in[i] = (*h)[n - 1 - i] >= 0 ? most<S> : least<S>;
            }
            one.run(in, out);
            reach = std::max(reach, one.largest_state(0));
        }
        return reach;
    }

    /// The nearest a design came to its states' limit: its reach in full scales, its corner and Q.
    struct nearest_reach {
        double reach  = 0.0;
        double corner = 0.0;
        double q      = 0.0;
    };

    /// Each design S's from_spec() accepts at the edge of its set, at one section, driven by its own
    /// worst input, keeps its states within the limit; it prints how near they come, and returns
    /// the nearest.
    template <typename S>
    nearest_reach holds_its_worst_input() {
        using sample = S;
#if defined(CATENAE_TEST_EMULATED)
        const std::vector<double> corners = {0.45, 0.49};
#else
        const std::vector<double> corners = {0.01, 0.1, 0.25, 0.3, 0.4, 0.45, 0.48, 0.49};
#endif
        std::printf("%s: the largest state on the worst input of the largest Q accepted at one section:\n",
                    format_name<sample>());
        std::printf("  corner   Q      reached (full scales)   of %g\n", limit_scales<sample>);
        nearest_reach nearest;
        for (const double f : corners) {
            const double edge = largest_q<sample>(svf_response::lowpass, f);
            EXPECT_GT(edge, 0.0) << f;
            const auto d = catenae::svf_design<sample, 1>::from_spec(spec<sample>(svf_response::lowpass, f, edge));
            if (!(edge > 0.0) || !d.has_value()) {
                ADD_FAILURE() << format_name<sample>() << " at " << f << ": no design at the edge";
                continue;
            }
            const double reach = worst_input_reach(*d);
            std::printf("  %-8g %-6g %10.3f              %.4f\n", f, edge, reach, reach / limit_scales<sample>);
            EXPECT_LT(reach, limit_scales<sample>) << format_name<sample>() << " at " << f << ", Q " << edge;
            if (reach > nearest.reach) {
                nearest = {reach, f, edge};
            }
        }
        return nearest;
    }

    // Each design from_spec() accepts at the edge of the accepted set keeps its states within the
    // limit on its worst input, in q31, whose words and count Q4.27's are, and in q15.
    //
    // @relation(CAT-SVF-DESIGN-027, scope=function)
    TEST(svf_fixed, NoAcceptedDesignSaturatesOnItsWorstInput) {
        const nearest_reach in_q31 = holds_its_worst_input<q31>();
        const nearest_reach in_q15 = holds_its_worst_input<q15>();
        // The requirement's figures, each to its last digit: in q15 44.2 full scales, 0.983 of the
        // limit, a low-pass at 0.49 and Q 1, which every leg runs; in q31 176.2, 0.979 of it, a
        // low-pass at 0.3 and Q 80, which the emulated legs do not.
        EXPECT_NEAR(in_q15.reach, 44.2, 0.05);
        EXPECT_NEAR(in_q15.reach / limit_scales<q15>, 0.983, 0.0005);
        EXPECT_NEAR(in_q15.corner, 0.49, 1e-12);
        EXPECT_NEAR(in_q15.q, 1.0, 1e-12);
#if !defined(CATENAE_TEST_EMULATED)
        EXPECT_NEAR(in_q31.reach, 176.2, 0.05);
        EXPECT_NEAR(in_q31.reach / limit_scales<q31>, 0.979, 0.0005);
        EXPECT_NEAR(in_q31.corner, 0.3, 1e-12);
        EXPECT_NEAR(in_q31.q, 80.0, 1e-12);
#else
        static_cast<void>(in_q31);
#endif
    }

    // --- The stage contract ------------------------------------------------------------------

    // The steady stage meets the stage contract in each fixed format, at one, two and four
    // sections (at three in test_cuts_svf.cpp).
    //
    // @relation(CAT-SVF-001, scope=function)
    TYPED_TEST(svf_fixed_formats, TheSteadyStageMeetsTheStageContract) {
        using sample = TypeParam;
        using one    = catenae::svf<sample, 2, 1>;
        using two    = catenae::svf<sample, 3, 2>;
        using four   = catenae::svf<sample, 1, 4>;
        static_assert(catenae::stage_traits<one>::opted_in && catenae::stage_traits<four>::opted_in, "a stage");
        static_assert(std::is_trivially_copyable<one>::value && std::is_trivially_copyable<typename four::state>::value,
                      "a constant and plain storage");
        const one  a(svf_reference::made<sample, 1>(spec<sample>(svf_response::lowpass, 0.1, 2.0)));
        const two  b(svf_reference::made<sample, 2>(spec<sample>(svf_response::bandpass, 0.02, 1.0, 0.0, 0.0, 0.5)));
        const four c(svf_reference::made<sample, 4>(spec<sample>(svf_response::highpass, 0.2, 1.0, 0.0, 0.0, 0.9)));
        EXPECT_TRUE(catenae_test::reset_ignores_storage(a));
        EXPECT_TRUE(catenae_test::reset_ignores_storage(b));
        EXPECT_TRUE(catenae_test::reset_ignores_storage(c));
        EXPECT_TRUE(catenae_test::counts_are_exact(a));
        EXPECT_TRUE(catenae_test::counts_are_exact(c));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(a, true));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(b, true));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(a));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(b));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(c));
    }

    // --- The words ---------------------------------------------------------------------------

    /// Whether a fixed design's mixes are its row's exact ones: 0, 1, -1 and -2 as such, and -k
    /// as the negation of the k word.
    template <std::size_t Sections>
    ::testing::AssertionResult mixes_are_exact(svf_response r, const catenae::svf_design<q31, Sections>& d) {
        for (std::size_t s = 0; s < Sections; ++s) {
            const auto&                 w = d.rows()[s];
            const std::array<double, 3> m = svf_reference::mixes_of(r, w[1] / 67108864.0);
            const std::array<double, 3> k = svf_reference::mixes_of(r, 1.0);
            for (std::size_t j = 0; j < 3; ++j) {
                const bool         plain = svf_reference::is(k[j], m[j]); // not a multiple of k
                const std::int32_t want  = plain ? static_cast<std::int32_t>(m[j] * 67108864.0) : -w[1];
                const bool         check = plain || svf_reference::is(k[j], -1.0);
                if (check && w[j + 2] != want) {
                    return ::testing::AssertionFailure() << svf_reference::name_of(r) << " section " << s << " mix "
                                                         << j << ": " << w[j + 2] << " where " << want;
                }
            }
        }
        return ::testing::AssertionSuccess();
    }

    // In fixed point the mixes the formulas make 0, 1, -1 or -2 are exact, -k is the k word's
    // negation and a high shelf's m2 is 1 less its m0; so a high-pass's output from a constant
    // input settles on 0, and a low-pass's and a high shelf's on the input, in each format.
    //
    // @relation(CAT-SVF-DESIGN-026, scope=function)
    TYPED_TEST(svf_fixed_formats, TheExactMixesAreExactInTheWords) {
        using sample                            = TypeParam;
        const std::array<svf_response, 6> plain = {svf_response::lowpass,  svf_response::highpass,
                                                   svf_response::bandpass, svf_response::notch,
                                                   svf_response::allpass,  svf_response::peak};
#if defined(CATENAE_TEST_EMULATED)
        const std::vector<double> made_at = {0.05, 0.3}; // 1e-3's count is long in software float
#else
        const std::vector<double> made_at = {1e-3, 0.05, 0.3};
#endif
        for (const svf_response r : plain) {
            for (const double f : made_at) {
                EXPECT_TRUE(mixes_are_exact<1>(r, svf_reference::made<q31, 1>(spec<q31>(r, f, 3.0))));
                EXPECT_TRUE(mixes_are_exact<4>(r, svf_reference::made<q31, 4>(spec<q31>(r, f, 1.0, 0.0, 0.0, 0.5))));
            }
        }
        for (const double gain : {-24.0, -6.0, 6.0, 24.0}) {
            const auto d = svf_reference::made<q31, 1>(spec<q31>(svf_response::high_shelf, 0.1, 0.7071, gain));
            EXPECT_EQ(d.rows()[0][4], 67108864 - d.rows()[0][2]) << gain << " dB";
        }
        const std::array<raw_t<sample>, 8> levels = {most<sample>, least<sample>, 1,       -1,
                                                     327,          -7345,         1 << 14, -(1 << 12)};
        const std::array<raw_t<sample>, 8> zero{};
#if defined(CATENAE_TEST_EMULATED)
        const std::vector<double> corners = {0.1};
#else
        const std::vector<double> corners = {1e-3, 0.01, 0.1, 0.4};
#endif
        for (const double f : corners) {
            for (const double q : {0.7071, 4.0}) {
                const auto high = svf_reference::made<sample, 1>(spec<sample>(svf_response::highpass, f, q));
                EXPECT_TRUE(settles(high, levels, zero))
                    << format_name<sample>() << " high-pass at " << f << ", Q " << q;
                const auto low = svf_reference::made<sample, 1>(spec<sample>(svf_response::lowpass, f, q));
                EXPECT_TRUE(settles(low, levels)) << format_name<sample>() << " low-pass at " << f << ", Q " << q;
            }
            for (const double gain : {-24.0, 24.0}) {
                if (std::is_same<sample, q15>::value && f < q15_lowest(svf_response::high_shelf)) {
                    continue; // below q15's lowest corner, which AStepSettlesOnItsInputExactly states
                }
                const auto shelf =
                    svf_reference::made<sample, 1>(spec<sample>(svf_response::high_shelf, f, 0.7071, gain));
                EXPECT_TRUE(settles(shelf, levels))
                    << format_name<sample>() << " high shelf of " << gain << " dB at " << f;
            }
        }
    }

    // --- The reciprocal ----------------------------------------------------------------------

    /// A word between two, at a uniform place on a log scale.
    inline std::int32_t log_uniform(catenae_test::signal& noise, double least_word, double most_word) {
        const double u = 0.5 * (noise.next<double>() + 1.0);
        return static_cast<std::int32_t>(
            std::exp(std::log(least_word) + u * (std::log(most_word) - std::log(least_word))));
    }

    /// The least `g` word, at 1e-4 of the rate, and the greatest of any word.
    constexpr double least_g   = 21083.0;
    constexpr double least_k   = 671089.0; // 1/100
    constexpr double most_word = 2147483647.0;

    // The reciprocal a design is made with is never above 2^82 / d and within its stated bound
    // below it, over random words from 1e-4 of the rate to a g of 32 and k from 1/100 to 32, and
    // at the corners of that range; the words' damping holds in every one. It prints the worst.
    //
    // @relation(CAT-SVF-DESIGN-029, scope=function)
    TEST(svf_fixed, TheReciprocalIsWithinItsBoundOverTheWords) {
        catenae_test::signal noise(0x2545f491u);
#if defined(CATENAE_TEST_EMULATED)
        const int count = 5000;
#else
        const int count = 100000;
#endif
        double worst  = 0.0;
        int    above  = 0;
        int    damped = 0;
        auto   one    = [&](std::int32_t g, std::int32_t k) {
            const std::uint64_t d  = catenae::detail::svf_divisor(g, k);
            const std::uint32_t a1 = catenae::detail::svf_reciprocal(d);
            const double        b  = below_quotient(a1, d);
            above += b < 0.0 ? 1 : 0;
            worst           = std::max(worst, b);
            const auto pair = catenae::detail::svf_derived(g, k);
            damped += catenae::detail::svf_damped(g, k, pair[0], pair[1]) ? 1 : 0;
        };
        for (const double g : {least_g, most_word}) {
            for (const double k : {least_k, most_word}) {
                one(static_cast<std::int32_t>(g), static_cast<std::int32_t>(k));
            }
        }
        for (int i = 0; i < count; ++i) {
            one(log_uniform(noise, least_g, most_word), log_uniform(noise, least_k, most_word));
        }
        std::printf("the reciprocal over %d random words and the range's corners: at most %.6f of a bit below "
                    "the quotient, above it %d times; damped as the row asks %d of %d\n",
                    count, worst, above, damped, count + 4);
        EXPECT_EQ(above, 0);
        EXPECT_LE(worst, reciprocal_bound);
        EXPECT_EQ(damped, count + 4);
    }

    /// Whether `a2` is `g a1` rounded to the nearest of Q1.30's last bit, a half up: the exact
    /// product at most half a bit below `a2` times 2^26 and less than half above it.
    inline bool rounded_half_up(std::int32_t g, std::uint32_t a1, std::int32_t a2) {
        const std::uint64_t product = static_cast<std::uint64_t>(g) * a1;
        const std::uint64_t scaled  = static_cast<std::uint64_t>(a2) << 26u;
        const std::uint64_t half    = std::uint64_t{1} << 25u;
        return scaled <= product + half && product < scaled + half;
    }

    // The a2 a design is made with, and a ramp's frame computes, is g a1 rounded to the nearest
    // of its last bit, a half up: over random words and the range's corners, and at products
    // exactly half a bit and a little either side of it, where a floor would differ.
    //
    // @relation(CAT-SVF-DESIGN-031, scope=function)
    TEST(svf_fixed, TheProductIsRoundedHalfUp) {
        catenae_test::signal noise(0x6a09e667u);
#if defined(CATENAE_TEST_EMULATED)
        const int count = 5000;
#else
        const int count = 100000;
#endif
        int  rounded = 0;
        auto one     = [&](std::int32_t g, std::int32_t k) {
            const auto pair = catenae::detail::svf_derived(g, k);
            rounded += rounded_half_up(g, static_cast<std::uint32_t>(pair[0]), pair[1]) ? 1 : 0;
        };
        for (const double g : {least_g, most_word}) {
            for (const double k : {least_k, most_word}) {
                one(static_cast<std::int32_t>(g), static_cast<std::int32_t>(k));
            }
        }
        for (int i = 0; i < count; ++i) {
            one(log_uniform(noise, least_g, most_word), log_uniform(noise, least_k, most_word));
        }
        EXPECT_EQ(rounded, count + 4);

        // g is 2^15 and a1 an odd multiple of 2^10, so g a1 is an odd multiple of half a bit.
        for (const std::uint32_t a1 : {1025u << 10u, 524287u << 10u, 1048575u << 10u}) {
            const std::int32_t  g      = 32768;
            const std::uint64_t halves = (static_cast<std::uint64_t>(g) * a1) >> 25u;
            const auto          up     = static_cast<std::int32_t>((halves + 1u) / 2u);
            EXPECT_EQ(catenae::detail::svf_a2(g, a1), up) << a1;
            EXPECT_EQ(catenae::detail::svf_a2(g, a1 - 1u), up - 1) << a1;
            EXPECT_EQ(catenae::detail::svf_a2(g, a1 + 1u), up) << a1;
            EXPECT_TRUE(rounded_half_up(g, a1, catenae::detail::svf_a2(g, a1))) << a1;
        }
    }

    // --- The ramp ----------------------------------------------------------------------------

    /// 10.7's law, written again: a step of 30 fraction bits toward zero, and a word its goal
    /// less the step times the frames left, the fraction floored.
    inline std::int64_t law_step(std::int32_t now, std::int32_t goal, std::uint32_t frames) {
        return (static_cast<std::int64_t>(goal) - now) * 1073741824 / static_cast<std::int64_t>(frames);
    }

    inline std::int32_t law_word(std::int32_t goal, std::int64_t step, std::uint32_t remaining) {
        const std::int64_t p = step * static_cast<std::int64_t>(remaining);
        std::int64_t       q = p / 1073741824;
        q -= (p % 1073741824 != 0 && p < 0) ? 1 : 0;
        return static_cast<std::int32_t>(goal - q);
    }

    /// The rows of a ramp's frame by the law, from the words it started at.
    template <std::size_t Sections>
    std::array<std::array<std::int32_t, 5>, Sections>
    law_rows(const std::array<std::array<std::int32_t, 5>, Sections>& now,
             const std::array<std::array<std::int32_t, 5>, Sections>& goal, std::uint32_t frames,
             std::uint32_t remaining) {
        std::array<std::array<std::int32_t, 5>, Sections> rows{};
        for (std::size_t s = 0; s < Sections; ++s) {
            for (std::size_t j = 0; j < 5; ++j) {
                rows[s][j] = law_word(goal[s][j], law_step(now[s][j], goal[s][j], frames), remaining);
            }
        }
        return rows;
    }

    /// One frame of a fixed stage of two sections by its words, the frame's `a1` and `a2` given,
    /// as `svf.h` runs it: the kernel's own frame, the joint and the output rounded.
    template <typename S>
    raw_t<S> frame_of(const std::array<std::array<std::int32_t, 5>, 2>& rows,
                      const std::array<std::array<std::int32_t, 2>, 2>& derived,
                      std::array<std::array<state_t<S>, 2>, 2>& ic, raw_t<S> x) {
        constexpr int                          below = catenae::detail::k_svf_below<S>;
        constexpr std::int64_t                 joint = catenae::detail::k_svf_joint_limit<state_t<S>>;
        auto                                   v     = static_cast<state_t<S>>(x * (std::int64_t{1} << below));
        catenae::detail::svf_sum_t<state_t<S>> sum{};
        for (std::size_t s = 0; s < 2; ++s) {
            sum = catenae::detail::svf_frame(rows[s], derived[s], ic[s], v);
            v   = static_cast<state_t<S>>(sum.rounded(26, -joint, joint));
        }
        return static_cast<raw_t<S>>(sum.rounded(26 + below, least<S>, most<S>));
    }

    /// Runs a ramp from `start` to `to` a frame at a time, from the states 60 frames of noise
    /// leave, and checks each frame against the law: the stage's steps, its output against
    /// the law's rows through the kernel with the frame's own `a1` and `a2`, and its last frame
    /// the design's.
    template <typename S>
    ::testing::AssertionResult ramp_is_the_law(const catenae::svf_design<S, 2>& start,
                                               const catenae::svf_design<S, 2>& to) {
        const std::uint32_t   frames = to.ramp_frames();
        catenae_test::signal  noise(31);
        rig<S, 1, 2>          mine(start);
        std::vector<raw_t<S>> in(60);
        std::vector<raw_t<S>> out;
        for (raw_t<S>& v : in) {
            v = static_cast<raw_t<S>>(noise.next<raw_t<S>>() / 2);
        }
        mine.run(in, out);
        mine.stage.set_design(to);
        auto ic = mine.st.ic[0];
        in.resize(1);
        for (std::uint32_t f = 1; f <= frames; ++f) {
            in[0] = static_cast<raw_t<S>>(noise.next<raw_t<S>>() / 2);
            mine.run(in, out);
            const std::uint32_t remaining = frames - f;
            const auto          rows      = law_rows<2>(start.rows(), to.rows(), frames, remaining);
            for (std::size_t s = 0; s < 2 && f == 1; ++s) {
                for (std::size_t j = 0; j < 5; ++j) {
                    if (mine.st.step[s][j] != law_step(start.rows()[s][j], to.rows()[s][j], frames)) {
                        return ::testing::AssertionFailure() << "the step of word " << j << " of section " << s;
                    }
                }
            }
            if (mine.st.remaining != remaining || frame_of<S>(rows, mine.st.derived, ic, in[0]) != out[0]) {
                return ::testing::AssertionFailure() << "frame " << f << " of " << frames;
            }
        }
        if (!(mine.st.derived == to.derived()) || !(ic == mine.st.ic[0])) {
            return ::testing::AssertionFailure() << "the last frame is not the design's";
        }
        return ::testing::AssertionSuccess();
    }

    // In fixed point a ramp's words are 10.7's: its steps have 30 fraction bits toward zero and
    // each frame's word is its goal less the step times the frames left, the fraction floored,
    // so each frame's output is the kernel's over those words; the last frame's are the design's
    // own, a1 and a2 copied. A ramp from 20 to 30 Hz at 48 kHz over 48,000 frames runs from
    // 87,845 to 131,768, its first frame's g 87,846 and the one half way 109,807, as 10.7 says.
    //
    // @relation(CAT-SVF-028, scope=function)
    TYPED_TEST(svf_fixed_formats, ARampsWordsAreItsLaw) {
        using sample = TypeParam;
        const auto start =
            svf_reference::made<sample, 2>(spec<sample>(svf_response::lowpass, 0.01, 1.0, 0.0, 0.0, 0.2));
        const auto higher =
            svf_reference::made<sample, 2>(spec<sample>(svf_response::highpass, 0.2, 1.0, 0.0, 0.0, 0.9));
        for (const std::uint32_t frames : {1U, 2U, 7U, 480U, 5000U}) {
            EXPECT_TRUE(ramp_is_the_law(start, higher.with_ramp_frames(frames))) << frames << " frames";
            EXPECT_TRUE(ramp_is_the_law(higher, start.with_ramp_frames(frames))) << frames << " frames, back";
        }
        const auto twenty = svf_reference::made<sample, 1>(spec<sample>(svf_response::lowpass, 20.0 / 48000.0, 0.7071));
        const auto thirty = svf_reference::made<sample, 1>(
            spec<sample>(svf_response::lowpass, 30.0 / 48000.0, 0.7071, 0.0, 0.0, 0.0, 48000));
        const std::int64_t step  = law_step(twenty.rows()[0][0], thirty.rows()[0][0], 48000);
        const std::int32_t first = law_word(thirty.rows()[0][0], step, 47999);
        const std::int32_t half  = law_word(thirty.rows()[0][0], step, 24000);
        std::printf("a ramp of g from 20 to 30 Hz at 48 kHz over 48,000 frames: %lld to %lld, its first frame's "
                    "%lld, half way %lld\n",
                    static_cast<long long>(twenty.rows()[0][0]), static_cast<long long>(thirty.rows()[0][0]),
                    static_cast<long long>(first), static_cast<long long>(half));
        EXPECT_EQ(twenty.rows()[0][0], 87845);
        EXPECT_EQ(thirty.rows()[0][0], 131768);
        EXPECT_EQ(first, 87846);
        EXPECT_EQ(half, 109807);
        rig<sample, 1, 1>          one(twenty);
        std::vector<raw_t<sample>> in(1);
        std::vector<raw_t<sample>> out;
        one.stage.set_design(thirty);
        one.run(in, out);
        EXPECT_EQ(catenae::detail::svf_ramp_row(one.st.goal[0], one.st.step[0], one.st.remaining)[0], first);
    }

    // In fixed point the reciprocal of a ramp's frame, two Newton steps from the frame before's
    // or the quotient and one, is never above 2^82 / d and within its stated bound below it, on
    // every frame of random ramps between random words. It prints how many frames took each way.
    //
    // @relation(CAT-SVF-029, scope=function)
    TEST(svf_fixed, TheReciprocalOfEveryRampFrameIsWithinItsBound) {
        catenae_test::signal noise(0x6c8e9cf5u);
#if defined(CATENAE_TEST_EMULATED)
        const int           ramps   = 20;
        const std::uint32_t longest = 2048;
#else
        const int           ramps   = 300;
        const std::uint32_t longest = 16384;
#endif
        double      worst  = 0.0;
        std::size_t above  = 0;
        std::size_t steps  = 0;
        std::size_t total  = 0;
        auto        design = [&](std::uint32_t frames) {
            const std::int32_t         g = log_uniform(noise, least_g, most_word);
            const std::int32_t         k = log_uniform(noise, least_k, 2.0 * 67108864.0);
            const catenae::svf_numbers numbers{0.0f, 0.0f, 1, 1, 0.0f};
            return catenae::svf_design<q31, 1>::from_table({{{g, k, 0, 0, 67108864}}}, numbers, frames);
        };
        for (int i = 0; i < ramps; ++i) {
            const auto              from   = design(0);
            const std::uint32_t     frames = 1 + noise.next<std::uint32_t>() % longest;
            const auto              to     = design(frames);
            rig<q31, 1, 1>          one(from);
            std::vector<raw_t<q31>> in(1);
            std::vector<raw_t<q31>> out;
            one.run(in, out);
            one.stage.set_design(to);
            std::uint64_t before = catenae::detail::svf_divisor(from.rows()[0][0], from.rows()[0][1]);
            for (std::uint32_t f = 0; f < frames; ++f) {
                one.run(in, out);
                const auto row        = catenae::detail::svf_ramp_row(one.st.goal[0], one.st.step[0], one.st.remaining);
                const std::uint64_t d = catenae::detail::svf_divisor(row[0], row[1]);
                const std::uint64_t moved = d > before ? d - before : before - d;
                steps += one.st.remaining > 0 && moved <= (before >> 8u) ? 1 : 0;
                before         = d;
                const double b = below_quotient(static_cast<std::uint32_t>(one.st.derived[0][0]), d);
                above += b < 0.0 ? 1 : 0;
                worst = std::max(worst, b);
                ++total;
            }
        }
        std::printf("the reciprocal over %zu frames of %d random ramps: at most %.6f of a bit below the quotient, "
                    "above it %zu times; %zu frames took the two steps, %zu the quotient or the design's own\n",
                    total, ramps, worst, above, steps, total - steps);
        EXPECT_EQ(above, 0U);
        EXPECT_LE(worst, ramp_reciprocal_bound);
#if !defined(CATENAE_TEST_EMULATED)
        // The requirement's figures: 1.163 at worst, to its last digit, over 2,574,435 frames of
        // 300 ramps, 2,567,346 of which took the two steps.
        EXPECT_NEAR(worst, 1.163, 0.0005);
        EXPECT_EQ(total, 2574435U);
        EXPECT_EQ(steps, 2567346U);
#endif
    }

    // --- Saturation --------------------------------------------------------------------------

    /// The largest magnitude of each channel's states over `frames` frames of `in`, a frame at a
    /// time, in a state's units.
    template <typename S, std::size_t Ch, std::size_t Sections>
    std::int64_t largest_state_over(rig<S, Ch, Sections>& one, const std::vector<raw_t<S>>& in) {
        std::int64_t          m = 0;
        std::vector<raw_t<S>> frame(Ch);
        std::vector<raw_t<S>> out;
        for (std::size_t n = 0; n + Ch <= in.size(); n += Ch) {
            std::copy(in.begin() + static_cast<std::ptrdiff_t>(n), in.begin() + static_cast<std::ptrdiff_t>(n + Ch),
                      frame.begin());
            one.run(frame, out);
            for (const auto& channel : one.st.ic) {
                for (const auto& section : channel) {
                    for (const std::int64_t v : section) {
                        m = std::max(m, v < 0 ? -v : v);
                    }
                }
            }
        }
        return m;
    }

    /// A full-scale square of `frames` frames at a frequency, one channel.
    template <typename S>
    std::vector<raw_t<S>> square(std::size_t frames, double f) {
        std::vector<raw_t<S>> in(frames);
        for (std::size_t n = 0; n < frames; ++n) {
            in[n] = std::fmod(static_cast<double>(n) * f, 1.0) < 0.5 ? most<S> : least<S>;
        }
        return in;
    }

    // In fixed point the two states saturate at 180 full scales, the joint at 64 and the output
    // at the sample: a refused design driven by a full-scale square at its corner reaches its
    // states' limit and no further; a resonant section whose output passes 64 full scales hands
    // the next 64, which a mix of 1/128 shows as half the sample's range; and a gain of four on a
    // full-scale input gives the sample's rail with the double model's sign, never a wrapped
    // value. The audit level checks each frame that no node leaves its word.
    //
    // @relation(CAT-SVF-026, scope=function)
    TYPED_TEST(svf_fixed_formats, TheStatesTheJointAndTheOutputSaturate) {
        using sample = TypeParam;
        const catenae::svf_numbers numbers{0.0f, 0.0f, 1, 1, 0.0f};
        // The states: a low-pass at 0.45 and Q 100, which from_spec() refuses.
        const auto sharp =
            catenae::svf_design<sample, 1>::from_table({words_of(svf_response::lowpass, 0.45, 100.0)}, numbers);
        rig<sample, 1, 1>  states(sharp);
        const std::int64_t reached = largest_state_over(states, square<sample>(20000, 0.45));
        EXPECT_EQ(reached, catenae::detail::k_svf_state_limit<state_t<sample>>) << format_name<sample>();
        // The joint: a band-pass of gain 100 at its corner, then a section that takes 1/128 of it.
        const std::array<std::int32_t, 5> pass = {1 << 26, 1 << 26, 1 << 19, 0, 0};
        const auto                        joint =
            catenae::svf_design<sample, 2>::from_table({words_of(svf_response::bandpass, 0.1, 100.0), pass}, numbers);
        rig<sample, 1, 2>          two(joint);
        std::vector<raw_t<sample>> out;
        std::vector<raw_t<sample>> tone(20000);
        for (std::size_t n = 0; n < tone.size(); ++n) {
            tone[n] = static_cast<raw_t<sample>>(
                std::lround(0.9 * static_cast<double>(most<sample>)
                            * std::sin(2.0 * svf_reference::pi * 0.1 * static_cast<double>(n))));
        }
        two.run(tone, out);
        // The joint's limit, by 1/128, in the sample's last bit.
        const auto top  = static_cast<raw_t<sample>>(catenae::detail::k_svf_joint_limit<state_t<sample>>
                                                     / 128 / (std::int64_t{1} << catenae::detail::k_svf_below<sample>));
        const auto high = *std::max_element(out.begin(), out.end());
        const auto low  = *std::min_element(out.begin(), out.end());
        std::printf("%s: states reached %.4f of the limit; the joint, by 1/128: %lld to %lld, its limit %lld\n",
                    format_name<sample>(), static_cast<double>(reached) / state_limit<sample>,
                    static_cast<long long>(low), static_cast<long long>(high), static_cast<long long>(top));
        EXPECT_EQ(high, top);
        EXPECT_EQ(low, -top);
        // The output: a low-pass at 0.1 whose m2 is 4, on a full-scale square.
        const std::array<std::int32_t, 5> loud   = {words_of(svf_response::lowpass, 0.1, 0.7071)[0],
                                                    words_of(svf_response::lowpass, 0.1, 0.7071)[1], 0, 0, 4 << 26};
        const auto                        louder = catenae::svf_design<sample, 1>::from_table({loud}, numbers);
        rig<sample, 1, 1>                 one(louder);
        const auto                        in = square<sample>(4000, 0.01);
        one.run(in, out);
        auto        model  = model_of_words(louder);
        std::size_t railed = 0;
        for (std::size_t n = 0; n < in.size(); ++n) {
            const double want = model.frame(static_cast<double>(in[n]) / unit<sample>) * unit<sample>;
            if (want > 1.01 * static_cast<double>(most<sample>)) {
                EXPECT_EQ(out[n], most<sample>) << n;
                ++railed;
            }
            else if (want < 1.01 * static_cast<double>(least<sample>)) {
                EXPECT_EQ(out[n], least<sample>) << n;
                ++railed;
            }
        }
        EXPECT_GT(railed, in.size() / 2);
    }

    // --- Error -------------------------------------------------------------------------------

    /// A design of the error tables: a response at a corner and a Q, a gain where it reads one,
    /// and what the card quotes for its error against the ideal design, in dB of 1 to a tenth:
    /// a figure of its own, the two ends the same, or the range it gives from 0.01 of the rate.
    struct case_of {
        svf_response r;
        double       f;
        double       q;
        double       gain_db;
        double       low_db;
        double       high_db;
    };

    /// A case the card quotes no figure for is held to the limit alone.
    constexpr double unquoted_db = -1000.0;

    /// The cases: from the lowest corner to 0.4 of the rate, resonant ones among them; q15's
    /// sharpest at Q 20 and 30, the most its set takes, where the others' are at 50 and 100. An
    /// emulated leg runs two others, which the card does not quote.
    template <typename S>
    std::vector<case_of> error_cases() {
#if defined(CATENAE_TEST_EMULATED)
        return {{svf_response::lowpass, 0.01, 0.7071, 0.0, unquoted_db, ideal_limit_db},
                {svf_response::peak, 0.1, 20.0, 0.0, unquoted_db, ideal_limit_db}};
#else
        // From 0.01 of the rate the card gives a range: q15's its output's rounding, the others'
        // wider.
        constexpr bool   narrow = std::is_same<S, q15>::value;
        constexpr double lo     = narrow ? -101.1 : -168.3;
        constexpr double hi     = narrow ? -101.0 : -135.4;
        constexpr double at_20  = narrow ? -81.3 : -77.8;
        constexpr double at_30  = narrow ? -80.2 : -76.6;
        constexpr double at_e3  = narrow ? -89.7 : -86.8;
        return {{svf_response::lowpass, 1e-4, 0.7071, 0.0, unquoted_db, ideal_limit_db},
                {svf_response::lowpass, 1e-4, narrow ? 20.0 : 50.0, 0.0, at_20, at_20},
                {svf_response::lowpass, 1e-4, narrow ? 30.0 : 100.0, 0.0, at_30, at_30},
                {svf_response::lowpass, 1e-3, narrow ? 30.0 : 100.0, 0.0, at_e3, at_e3},
                {svf_response::bandpass, 1e-3, 4.0, 0.0, unquoted_db, ideal_limit_db},
                {svf_response::peak, 0.01, 20.0, 0.0, lo, hi},
                {svf_response::highpass, 0.1, 0.5, 0.0, lo, hi},
                {svf_response::notch, 0.1, 10.0, 0.0, lo, hi},
                {svf_response::bell, 0.25, 2.0, 12.0, lo, hi},
                {svf_response::lowpass, 0.4, 0.7071, 0.0, lo, hi}};
#endif
    }

    /// A tone just below a case's corner, at 0.98713 of it, so that its period is no small
    /// number of frames and the output's roundings do not repeat, whose output from the ideal
    /// design is at most half of 1 in amplitude.
    template <typename S>
    std::vector<raw_t<S>> tone_for(const case_of& c, std::size_t frames) {
        const double f = 0.98713 * c.f;
        const double gain =
            std::pow(10.0, svf_reference::gain_db({svf_reference::row_of(c.r, c.f, c.q, c.gain_db)}, f) / 20.0);
        const double          level = 0.5 / std::max(gain, 1.0);
        std::vector<raw_t<S>> in(frames);
        for (std::size_t n = 0; n < frames; ++n) {
            const double x = level * std::sin(2.0 * svf_reference::pi * f * static_cast<double>(n));
            in[n]          = static_cast<raw_t<S>>(std::llround(x * unit<S>));
        }
        return in;
    }

    /// The rms of what a stage gives less what a model gives on the same input, from frame
    /// `from` on, and the rms of the model's output there, each in the units of 1.
    template <typename S, std::size_t Sections>
    std::pair<double, double> error_against(const catenae::svf_design<S, Sections>& d, double_model<Sections> model,
                                            const std::vector<raw_t<S>>& in, std::size_t from) {
        rig<S, 1, Sections>   one(d);
        std::vector<raw_t<S>> out;
        one.run(in, out);
        double e = 0.0;
        double p = 0.0;
        for (std::size_t n = 0; n < in.size(); ++n) {
            const double want = model.frame(static_cast<double>(in[n]) / unit<S>);
            const double diff = static_cast<double>(out[n]) / unit<S> - want;
            e += n < from ? 0.0 : diff * diff;
            p += n < from ? 0.0 : want * want;
        }
        const auto count = static_cast<double>(in.size() - from);
        return {std::sqrt(e / count), std::sqrt(p / count)};
    }

    /// The frames an error case waits before it measures: five of its design's time
    /// constants, 5 Q / (pi f), so that what it measures is the steady response.
    inline std::size_t settle_for(const case_of& c) {
        return static_cast<std::size_t>(5.0 * c.q / (svf_reference::pi * c.f));
    }

    /// The frames an error case runs: its settling, then its tone's period eight times, at
    /// least 2^15.
    inline std::size_t frames_for(const case_of& c) {
        return settle_for(c) + std::max<std::size_t>(32768, static_cast<std::size_t>(8.0 / c.f));
    }

    // In fixed point the stage is the double model of its own rounded words, a tone through
    // each case from the lowest corner to 0.4 of the rate, within the format's stated floor; it
    // prints each error in dB of 1 (a q15's or q31's full scale, a sixteenth of Q4.27's range),
    // beside what rounding to the sample's last bit alone gives.
    //
    // @relation(CAT-SVF-022, scope=function)
    TYPED_TEST(svf_fixed_formats, TheStageIsTheModelOfItsWords) {
        using sample          = TypeParam;
        const double rounding = 20.0 * std::log10(1.0 / (unit<sample> * std::sqrt(12.0)));
        double       worst    = -1000.0;
        std::printf("%s: the stage against the double model of its own words, dB of 1 (rounding alone %.1f):\n",
                    format_name<sample>(), rounding);
        for (const case_of& c : error_cases<sample>()) {
            const auto   d  = svf_reference::made<sample, 1>(spec<sample>(c.r, c.f, c.q, c.gain_db));
            const auto   e  = error_against(d, model_of_words(d), tone_for<sample>(c, frames_for(c)), settle_for(c));
            const double db = 20.0 * std::log10(e.first);
            std::printf("  %-10s %-8g Q %-6g %6.1f\n", svf_reference::name_of(c.r), c.f, c.q, db);
            worst = std::max(worst, db);
#if !defined(CATENAE_TEST_EMULATED)
            // The requirement's range for the format, each case within it to its tenth.
            EXPECT_GE(db, words_range<sample>()[0] - 0.05) << svf_reference::name_of(c.r) << " at " << c.f;
            EXPECT_LE(db, words_range<sample>()[1] + 0.05) << svf_reference::name_of(c.r) << " at " << c.f;
#endif
        }
        EXPECT_LE(worst, word_floor<sample>()) << format_name<sample>();
#if !defined(CATENAE_TEST_EMULATED)
        // What rounding alone gives, the requirement's figure to its tenth.
        EXPECT_NEAR(rounding, words_range<sample>()[2], 0.05) << format_name<sample>();
#endif
    }

    // In fixed point the stage against the ideal design, the card's row in double with its exact
    // a1 and a2, differs by what its words hold: it prints, for each case, the error in dB of 1
    // for a tone whose ideal output is half of 1, each the card's figure to its tenth where it
    // quotes one, and the worst of them under the limit.
    //
    // @relation(CAT-SVF-023, scope=function)
    TYPED_TEST(svf_fixed_formats, AgainstTheIdealDesignTheErrorIsTheWords) {
        using sample = TypeParam;
        double worst = -1000.0;
        std::printf("%s: the stage against the ideal design, dB of 1:\n", format_name<sample>());
        for (const case_of& c : error_cases<sample>()) {
            const auto d = svf_reference::made<sample, 1>(spec<sample>(c.r, c.f, c.q, c.gain_db));
            const auto e =
                error_against(d, ideal_of(c.r, c.f, c.q, c.gain_db), tone_for<sample>(c, frames_for(c)), settle_for(c));
            const double db = 20.0 * std::log10(e.first);
            std::printf("  %-10s %-8g Q %-6g %6.1f\n", svf_reference::name_of(c.r), c.f, c.q, db);
            EXPECT_GE(db, c.low_db - 0.05) << svf_reference::name_of(c.r) << " at " << c.f << ", Q " << c.q;
            EXPECT_LE(db, c.high_db + 0.05) << svf_reference::name_of(c.r) << " at " << c.f << ", Q " << c.q;
            worst = std::max(worst, db);
        }
        EXPECT_LE(worst, ideal_limit_db) << format_name<sample>();
    }

    // --- The kernel's bits -------------------------------------------------------------------

    /// The pin of a run: FNV-1a-64, one word a step.
    struct fingerprint {
        std::uint64_t value = 0xCBF29CE484222325ull;

        void add(std::int64_t word) {
            value = (value ^ static_cast<std::uint64_t>(word)) * 0x100000001B3ull;
        }
    };

    /// What a pinned run gives: its fingerprint, and the largest state it reached in full scales.
    struct pinned_run {
        std::uint64_t pin;
        double        largest;
    };

    /// Sections of these words, written here so that no maths library is in the pin, on a full-scale
    /// square of `period` frames: 4,000 frames from reset, each frame's output and states hashed.
    template <typename S, std::size_t Sections>
    pinned_run pinned(const std::array<std::array<std::int32_t, 5>, Sections>& rows, std::size_t period) {
        rig<S, 1, Sections>   one(catenae::svf_design<S, Sections>::from_table(rows, {0.0f, 0.0f, 1, 1, 0.0f}));
        fingerprint           h;
        double                largest = 0.0;
        std::vector<raw_t<S>> in(1);
        std::vector<raw_t<S>> out;
        for (std::size_t n = 0; n < 4000; ++n) {
            in[0] = n % period < period / 2 ? most<S> : least<S>;
            one.run(in, out);
            h.add(out[0]);
            for (const auto& section : one.st.ic[0]) {
                for (const state_t<S> v : section) {
                    h.add(v);
                }
            }
            largest = std::max(largest, one.largest_state(0));
        }
        return {h.value, largest};
    }

    /// The three pinned cases, each the words from_spec() gives a resonant design at its square's
    /// frequency: a peak of two sections at a sixth of the rate and a resonance of 0.99, one of one
    /// section at an eighth and Q 32, and a morph of two at a sixth and 0.98. q15 accepts the last two
    /// and not the first, whose states saturate in it.
    template <typename S>
    std::array<pinned_run, 3> pinned_runs() {
        using words            = std::array<std::int32_t, 5>;
        const words peak       = {27797402, 2122169, 67108864, -2122169, -134217728};
        const words flat_peak  = {38745324, 124001008, 67108864, -124001008, -134217728};
        const words sharp_peak = {38745324, 671089, 67108864, -671089, -134217728};
        const words flat       = {38745324, 124001008, 13421776, 28886880, -13421776};
        const words sharp      = {38745324, 1027257, 13421776, 53481636, -13421776};
        return {
            {pinned<S, 2>({{flat_peak, sharp_peak}}, 6), pinned<S, 1>({{peak}}, 8), pinned<S, 2>({{flat, sharp}}, 6)}};
    }

    // The kernel's bits, the output's and every state's, against their pins, on full-scale squares at
    // the corners of resonant designs, so that a state passes half its word and `v2` a clamp that is
    // too tight: 128 full scales in q31 and Q4.27, 32 in q15.
    //
    // @relation(CAT-SVF-041, scope=function)
    TEST(svf_fixed, TheKernelsPinsHold) {
        const char* const names[] = {"peaks_6", "peak_8", "morph_6"};
        const auto        in_q15  = pinned_runs<q15>();
        const auto        in_q31  = pinned_runs<q31>();
        const auto        in_q4   = pinned_runs<q4_27>();
        for (std::size_t i = 0; i < 3; ++i) {
            std::printf(
                "[ pin svf ] {\"%s\", 0x%016llxull, 0x%016llxull, 0x%016llxull}, // states to %.1f, %.1f, %.1f\n",
                names[i], static_cast<unsigned long long>(in_q15[i].pin),
                static_cast<unsigned long long>(in_q31[i].pin), static_cast<unsigned long long>(in_q4[i].pin),
                in_q15[i].largest, in_q31[i].largest, in_q4[i].largest);
            const catenae_test::svf_fixed_fingerprints::row& pin = catenae_test::svf_fixed_fingerprints::rows[i];
            EXPECT_STREQ(names[i], pin.name);
            EXPECT_EQ(in_q15[i].pin, pin.q15) << names[i];
            EXPECT_EQ(in_q31[i].pin, pin.q31) << names[i];
            EXPECT_EQ(in_q4[i].pin, pin.q4_27) << names[i];
        }
        EXPECT_GT(in_q31[0].largest, 128.0);
        EXPECT_LT(in_q31[0].largest, limit_scales<q31>) << "short of the limit, so the kernel's own bits";
        EXPECT_GT(in_q15[1].largest, 32.0);
        EXPECT_LT(in_q15[1].largest, limit_scales<q15>);
    }

    // A frame's output sum over int64 states is its three products exactly, at the largest mixes a
    // design may hold, where the three low halves together pass an int64: against the same sum with a
    // carry after every product.
    //
    // @relation(CAT-SVF-041, scope=function)
    TEST(svf_fixed, AFramesOutputSumIsExactAtTheLargestMixes) {
        using catenae::detail::low_word;
        constexpr catenae::detail::svf_row<std::int32_t> row = {1 << 26, 1 << 26, 2147483647, 1900000000, 1900000000};
        static_assert(catenae::detail::svf_sum_fits(row), "mixes a design may hold");
        const auto           derived = catenae::detail::svf_derived(row[0], row[1]);
        catenae_test::signal noise(41);
        const auto           within = [&noise](std::int64_t limit) {
            const auto high = static_cast<std::int64_t>(noise.next<std::int32_t>());
            return high * (limit / 2147483648) + noise.next<std::int32_t>() / 4;
        };
        int past = 0;
        for (int i = 0; i < 20000; ++i) {
            catenae::detail::svf_pair<std::int64_t> ic    = {within(catenae::detail::k_svf_state_limit<std::int64_t>),
                                                             within(catenae::detail::k_svf_state_limit<std::int64_t>)};
            const std::int64_t                      v0    = within(catenae::detail::k_svf_joint_limit<std::int64_t>);
            auto                                    again = ic;
            const auto                              nodes = catenae::detail::svf_advance(row[0], derived, again, v0);
            const auto                              sum   = catenae::detail::svf_frame(row, derived, ic, v0);
            EXPECT_EQ(ic, again) << "the frame's states are its advance's";
            catenae::detail::svf_sum want{0, 0};
            std::int64_t             halves = 0; // half of the low halves' sum, which no int64 of them holds
            for (const auto& [mix, node] :
                 {std::pair<std::int32_t, std::int64_t>{row[2], v0}, {row[3], nodes.v1}, {row[4], nodes.v2}}) {
                want.add(mix, node);
                want.carry();
                halves += static_cast<std::int64_t>(mix) * low_word(node) / 2;
            }
            past += halves > std::numeric_limits<std::int64_t>::max() / 2
                            || halves < std::numeric_limits<std::int64_t>::min() / 2
                        ? 1
                        : 0;
            auto got = sum;
            got.carry();
            ASSERT_TRUE(got.high == want.high && got.low == want.low) << "frame " << i;
        }
        std::printf("the low halves of a frame's three products passed an int64 in %d of 20,000 frames\n", past);
        EXPECT_GT(past, 100);
    }

} // namespace
