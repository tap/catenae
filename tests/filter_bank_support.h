/// @file filter_bank_support.h
/// @brief What the filter bank's batteries share: shapes and lists of bands, makers of both forms and
/// of both sizes of design, a stage held with its state, comparisons bit for bit, the response a bank
/// has in exact arithmetic, and the most a tone comes out at while a band moves.
//
// Copyright 2026 Timothy Place
//
// The closed forms are worked from the definitions: a band's two edges from its centre and its Q, its
// centre and width through the tangent, the Butterworth low-pass prototype's `1 / sqrt(1 + w^(2 n))`,
// and a section's response from its words. They are in long double, which is double on MSVC, on
// Apple's Arm and on the Cortex-M targets, so what is held against them is held to a double's digits.

#ifndef CATENAE_TESTS_FILTER_BANK_SUPPORT_H
#define CATENAE_TESTS_FILTER_BANK_SUPPORT_H

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/bands.h"
#include "catenae/compiler.h"
#include "catenae/detail/residue.h"
#include "catenae/filter_bank.h"
#include "catenae/filter_bank_design.h"
#include "catenae/stage.h"
#include "catenae_test/harness.h"

namespace filter_bank_support {

    using catenae::band_fit;
    using catenae::band_section;
    using catenae::filter_bank;
    using catenae::filter_bank_design;
    using catenae::filter_bank_numbers;
    using catenae::filter_bank_spec;
    using catenae::filter_bank_table;
    using catenae::ramped_filter_bank_design;
    using catenae::redesign;
    using cplx = std::complex<long double>;

    // --- Where a test runs, and what it prints ---------------------------------------------------

#if defined(CATENAE_TEST_EMULATED)
    constexpr bool emulated = true; // on a Cortex-M under QEMU a sweep strides, and its test says so
#else
    constexpr bool emulated = false;
#endif

    /// `host` on a hosted target and `board` on a Cortex-M under QEMU: a sweep's length, or a count of
    /// frames.
    template <typename T>
    constexpr T sized(T host, T board) {
        return emulated ? board : host;
    }

    constexpr long double pi_long = 3.141592653589793238462643383279502884L;
    constexpr double      pi      = 3.14159265358979323846;
    constexpr double      rate    = 48000.0; ///< what a frequency in hertz is of, where none is named

    template <typename S>
    const char* name_of() {
        return std::is_same<S, float>::value ? "float" : "double";
    }

    /// A count as printf takes it on every target: newlib's does not read `%zu`.
    inline unsigned long count(std::size_t n) {
        return static_cast<unsigned long>(n);
    }

    inline double decibels(long double ratio) {
        return static_cast<double>(20.0L * std::log10(ratio));
    }

    /// A residue as a double, by its bits: a double stage's is float's smallest positive value, which a
    /// thread that flushes to zero reads as 0 in any arithmetic, a conversion included.
    inline double residue_of(float residue) {
        const std::uint32_t bits = catenae::detail::residue_bits(residue);
        if (((bits >> 23U) & 0xFFU) == 0) {
            return std::ldexp(static_cast<double>(bits & 0x7FFFFFU), -149);
        }
        return static_cast<double>(residue);
    }

    // --- Shapes ----------------------------------------------------------------------------------

    /// One shape of bank, for a typed test: its two stages, their designs and the storage a design that
    /// views is written into.
    template <typename S, std::size_t Ch, std::size_t Bands, std::size_t Sections>
    struct shape {
        using sample = S;                                                    ///< the sample type
        using filter = filter_bank_design<S, Bands, Sections>;               ///< the static form's design
        using ramped = ramped_filter_bank_design<S, Bands, Sections>;        ///< the moving form's
        using steps  = filter_bank<S, Ch, Bands, Sections>;                  ///< the static form
        using ramps  = filter_bank<S, Ch, Bands, Sections, redesign::ramps>; ///< the moving form
        using spec   = filter_bank_spec<S, Bands>;                           ///< what both are made from
        using rows   = std::array<band_section<S>, Bands * Sections>;        ///< every section's words

        static constexpr std::size_t ch       = Ch;               ///< channels in
        static constexpr std::size_t bands    = Bands;            ///< bands out
        static constexpr std::size_t sections = Sections;         ///< a band's
        static constexpr std::size_t count    = Bands * Sections; ///< the bank's
        static constexpr std::size_t wide     = Bands * Ch;       ///< values a frame of the output
    };

    /// A bank's shape and form, read from its type.
    template <typename Stage>
    struct shape_of;

    template <typename S, std::size_t Ch, std::size_t Bands, std::size_t Sections, redesign Form>
    struct shape_of<filter_bank<S, Ch, Bands, Sections, Form>> : shape<S, Ch, Bands, Sections> {
        static constexpr redesign form = Form;
    };

    // --- Lists -----------------------------------------------------------------------------------

    /// The ten octave bands from 31.5 Hz to 16 kHz, at `at` hertz.
    template <typename S>
    filter_bank_spec<S, 10> octaves(double at = rate) {
        filter_bank_spec<S, 10> spec{};
        const auto              list = catenae::standard_bands<10>(S(31.5), S(16000));
        const auto              made = catenae::at_rate<S>(*list, S(at));
        EXPECT_TRUE(made.has_value());
        return made.has_value() ? spec.with_bands(*made) : spec;
    }

    /// The 31 third-octave bands from 20 Hz to 20 kHz, at `at` hertz.
    template <typename S>
    filter_bank_spec<S, 31> third_octaves(double at = rate) {
        filter_bank_spec<S, 31> spec{};
        const auto              list = catenae::standard_bands<31>(S(20), S(20000));
        const auto              made = catenae::at_rate<S>(*list, S(at));
        EXPECT_TRUE(made.has_value());
        return made.has_value() ? spec.with_bands(*made) : spec;
    }

    /// A vocoder's 24 bands, evenly in ratio from 50 Hz to 12 kHz, each of Q 20 with its peak on its
    /// centre.
    template <typename S>
    filter_bank_spec<S, 24> vocoder() {
        const auto list = catenae::spaced_bands<24>(S(50), S(12000));
        return {*catenae::at_rate<S>(list->with_q(S(20)), S(rate)), band_fit::centre};
    }

    /// One band, its centre in hertz at 48 kHz.
    template <typename S>
    filter_bank_spec<S, 1> one_band(double hertz, double q, band_fit fit) {
        return {{{static_cast<S>(hertz / rate)}, {static_cast<S>(q)}}, fit};
    }

    /// Four places a bank of any count of bands may stand: the default list; that a third of an octave
    /// up, its top centre kept under the held edge; that an octave down and twice as sharp; and that read
    /// by its centres at a Q of 8.
    enum class place { list, up, down, sharp };

    template <typename S, std::size_t Bands>
    filter_bank_spec<S, Bands> spec_at(place where) {
        filter_bank_spec<S, Bands> spec{};
        for (std::size_t b = 0; b < Bands; ++b) {
            S& centre = spec.bands.centre[b];
            S& q      = spec.bands.q[b];
            switch (where) {
            case place::list:
                break;
            case place::up:
                centre = std::min(centre * S(1.25), S(0.47));
                break;
            case place::down:
                centre *= S(0.5);
                q *= S(2);
                break;
            case place::sharp:
                q = S(8);
                break;
            }
        }
        return where == place::sharp ? spec.with_fit(band_fit::centre) : spec;
    }

    // --- Makers ----------------------------------------------------------------------------------

    /// What `Made::from_spec()` gives of `spec` and what follows it (a ramp's length, or nothing),
    /// whichever way the design is held: by value, or viewing `rows`.
    template <typename Made, typename Spec, typename Rows, typename... Length>
    catenae::expected<Made, catenae::status> asked_for(const Spec& spec, Rows& rows, Length... length) {
        if constexpr (!catenae::holds_view<Made>::value) {
            static_cast<void>(rows);
            return Made::from_spec(spec, length...);
        }
        else {
            return Made::from_spec(spec, rows, length...);
        }
    }

    /// The static form's design of `spec`, which the test expects to be made; one refused is that one
    /// failed expectation, and the test goes on with the default spec's.
    template <typename S, std::size_t Bands, std::size_t Sections>
    filter_bank_design<S, Bands, Sections> filter_of(const filter_bank_spec<S, Bands>&              spec,
                                                     std::array<band_section<S>, Bands * Sections>& rows) {
        using design    = filter_bank_design<S, Bands, Sections>;
        const auto made = asked_for<design>(spec, rows);
        EXPECT_TRUE(made.has_value()) << name_of<S>() << ", " << Bands << " bands of " << Sections;
        return made.has_value() ? *made : *asked_for<design>(filter_bank_spec<S, Bands>{}, rows);
    }

    /// The table of `spec`, which the test expects to be made.
    template <std::size_t Sections, typename S, std::size_t Bands>
    filter_bank_table<S, Bands, Sections> table_of(const filter_bank_spec<S, Bands>& spec) {
        const auto made = filter_bank_table<S, Bands, Sections>::from_spec(spec);
        EXPECT_TRUE(made.has_value()) << name_of<S>() << ", " << Bands << " bands of " << Sections;
        return made.has_value() ? *made : filter_bank_table<S, Bands, Sections>{};
    }

    /// The design of either form that runs `filter`, reached over `ramp_frames` by the moving one; the
    /// static one has no length and leaves it out.
    template <typename Stage>
    typename Stage::design_type design_for(const typename shape_of<Stage>::filter& filter,
                                           std::uint32_t                           ramp_frames = 0) {
        if constexpr (shape_of<Stage>::form == redesign::ramps) {
            return typename Stage::design_type(filter, ramp_frames);
        }
        else {
            static_cast<void>(ramp_frames);
            return filter;
        }
    }

    // --- Bits ------------------------------------------------------------------------------------

    /// A value's bits.
    template <typename T>
    std::uint64_t bits_of(T x) {
        static_assert(std::is_trivially_copyable<T>::value && sizeof(T) <= sizeof(std::uint64_t),
                      "a value of 64 bits at most");
        std::uint64_t out = 0;
        std::memcpy(&out, &x, sizeof(T));
        return out;
    }

    /// How many values of two things differ in a bit: a value, an array of things that differ, or a
    /// section's words.
    template <typename T, typename = std::enable_if_t<std::is_arithmetic<T>::value>>
    std::size_t differing(T a, T b) {
        return bits_of(a) != bits_of(b) ? std::size_t{1} : std::size_t{0};
    }

    template <typename S>
    std::size_t differing(const band_section<S>& a, const band_section<S>& b) {
        return differing(a.g, b.g) + differing(a.k, b.k) + differing(a.m1, b.m1) + differing(a.a1, b.a1)
               + differing(a.a2, b.a2);
    }

    template <typename T, std::size_t N>
    std::size_t differing(const std::array<T, N>& a, const std::array<T, N>& b) {
        std::size_t out = 0;
        for (std::size_t i = 0; i < N; ++i) {
            out += differing(a[i], b[i]);
        }
        return out;
    }

    /// Two runs of different lengths differ in all of them.
    template <typename T>
    std::size_t differing(const std::vector<T>& a, const std::vector<T>& b) {
        if (a.size() != b.size()) {
            return a.size() + b.size();
        }
        std::size_t out = 0;
        for (std::size_t i = 0; i < a.size(); ++i) {
            out += differing(a[i], b[i]);
        }
        return out;
    }

    /// A design's sections as an array of their own.
    template <typename S, std::size_t Bands, std::size_t Sections>
    std::array<band_section<S>, Bands * Sections> rows_of(const filter_bank_design<S, Bands, Sections>& design) {
        std::array<band_section<S>, Bands * Sections> out{};
        for (std::size_t i = 0; i < out.size(); ++i) {
            out[i] = design.data()[i];
        }
        return out;
    }

    // --- Signals ---------------------------------------------------------------------------------

    /// Values in [-1, 1) from a 32-bit xorshift of the test's own, the same on every target.
    class noise {
      public:
        explicit noise(std::uint32_t seed)
        : m_state(seed == 0 ? 0x9E3779B9U : seed) {}

        double next() {
            m_state ^= m_state << 13U;
            m_state ^= m_state >> 17U;
            m_state ^= m_state << 5U;
            return static_cast<double>(m_state) / 2147483648.0 - 1.0;
        }

      private:
        std::uint32_t m_state;
    };


    /// `values` values of `noise` within `peak`: a value for each channel of a frame.
    template <typename S>
    std::vector<S> noise_of(std::size_t values, std::uint32_t seed, double peak = 0.5) {
        noise          source(seed);
        std::vector<S> out(values);
        for (S& v : out) {
            v = static_cast<S>(peak * source.next());
        }
        return out;
    }

    // --- A stage and its state -------------------------------------------------------------------

    /// A bank of either form with its state, whose storage holds rubbish until it is reset, which is at
    /// construction.
    template <typename Stage>
    struct rig {
        using sample = typename shape_of<Stage>::sample;
        using filter = typename shape_of<Stage>::filter;

        static constexpr std::size_t ch   = shape_of<Stage>::ch;
        static constexpr std::size_t wide = shape_of<Stage>::wide;

        Stage                 stage;
        typename Stage::state st;

        explicit rig(const Stage& made)
        : stage(made) {
            std::memset(static_cast<void*>(&st), 0x5A, sizeof(st));
            reset();
        }

        /// One of `goal`, whose moving form holds a length of 0.
        explicit rig(const filter& goal, std::uint32_t ramp_frames = 0)
        : rig(Stage(design_for<Stage>(goal, ramp_frames))) {}

        void reset() {
            catenae::stage_traits<Stage>::reset(stage, st);
        }

        /// A new design between calls, ramped to over `ramp_frames` by the moving form.
        void set(const filter& goal, std::uint32_t ramp_frames = 0) {
            stage.set_design(design_for<Stage>(goal, ramp_frames));
        }

        /// `frames` frames of `in` to `out`, in one call.
        void run(const sample* in, std::size_t frames, sample* out) {
            catenae::no_workspace ws{};
            const std::size_t     got = stage.run(st, ws, catenae::span<const sample>(in, frames * ch),
                                                  catenae::span<sample>(out, frames * wide));
            EXPECT_EQ(got, frames);
        }

        /// Every frame of `in`, in one call. Out of line, as the crossover's battery has it.
        CATENAE_NOINLINE std::vector<sample> run(const std::vector<sample>& in) {
            std::vector<sample> out(in.size() / ch * wide);
            run(in.data(), in.size() / ch, out.data());
            return out;
        }

        /// Every frame of `in`, in calls of the lengths of `split`, taken round.
        std::vector<sample> run(const std::vector<sample>& in, const std::vector<std::size_t>& split) {
            const std::size_t   total = in.size() / ch;
            std::vector<sample> out(total * wide);
            std::size_t         call = 0;
            for (std::size_t at = 0; at < total; ++call) {
                const std::size_t n = std::min(split[call % split.size()], total - at);
                run(in.data() + at * ch, n, out.data() + at * wide);
                at += n;
            }
            return out;
        }

        /// `frames` frames of one value on every channel, a piece at a time; the largest output of them.
        double hold(sample value, std::size_t frames) {
            const std::size_t         piece = std::min(frames, std::size_t{512});
            const std::vector<sample> in(piece * ch, value);
            std::vector<sample>       out(piece * wide);
            double                    most = 0.0;
            for (std::size_t left = frames; left > 0;) {
                const std::size_t n = std::min(left, piece);
                run(in.data(), n, out.data());
                for (std::size_t i = 0; i < n * wide; ++i) {
                    most = std::max(most, std::fabs(static_cast<double>(out[i])));
                }
                left -= n;
            }
            return most;
        }
    };

    // --- The closed form -------------------------------------------------------------------------

    /// The two edges of a band read by its edges, in cycles per sample, the upper one held.
    template <typename S>
    std::array<long double, 2> edges_of(S centre, S q) {
        const long double c     = static_cast<long double>(centre);
        const long double h     = 1.0L / (2.0L * static_cast<long double>(q));
        const long double reach = std::sqrt(1.0L + h * h) + h;
        return {c / reach, std::min(c * reach, static_cast<long double>(catenae::filter_bank_highest_edge<S>))};
    }

    /// Whether the designer holds a band's upper edge.
    template <typename S>
    bool is_held(S centre, S q) {
        const long double h = 1.0L / (2.0L * static_cast<long double>(q));
        return static_cast<long double>(centre) * (std::sqrt(1.0L + h * h) + h)
               > static_cast<long double>(catenae::filter_bank_highest_edge<S>);
    }

    /// A band's centre through the tangent and its width there, as the header words the two fits.
    struct band_form {
        long double g0;
        long double width;

        /// The gain at `f` cycles per sample of the Butterworth band-pass of `sections` sections: the
        /// low-pass prototype's at `(w^2 - g0^2) / (width w)`, w the tangent of pi f.
        long double gain(std::size_t sections, long double f) const {
            const long double w     = std::tan(pi_long * f);
            const long double proto = (w * w - g0 * g0) / (width * w);
            return 1.0L / std::sqrt(1.0L + std::pow(proto * proto, static_cast<long double>(sections)));
        }

        /// The frequency of the peak.
        long double peak() const {
            return std::atan(g0) / pi_long;
        }
    };

    template <typename S>
    band_form form_of(S centre, S q, band_fit fit) {
        if (fit == band_fit::centre) {
            const long double g0 = std::tan(pi_long * static_cast<long double>(centre));
            return {g0, g0 / static_cast<long double>(q)};
        }
        const std::array<long double, 2> edge = edges_of(centre, q);
        const long double                low  = std::tan(pi_long * edge[0]);
        const long double                high = std::tan(pi_long * edge[1]);
        return {std::sqrt(low * high), high - low};
    }

    /// The response at `f` cycles per sample of `sections` sections from the one at `words`: each one's
    /// band node through the bilinear map, `m1 x / (x^2 + k x + 1)` at x = j w / g.
    template <typename S>
    cplx response_of(const band_section<S>* words, std::size_t sections, long double f) {
        const long double w = std::tan(pi_long * f);
        cplx              h(1.0L, 0.0L);
        for (std::size_t s = 0; s < sections; ++s) {
            const long double x = w / static_cast<long double>(words[s].g);
            const cplx        jx(0.0L, x);
            h *= static_cast<long double>(words[s].m1) * jx
                 / (cplx(1.0L - x * x, 0.0L) + static_cast<long double>(words[s].k) * jx);
        }
        return h;
    }

    /// The group delay of the same sections there, in frames, by its definition: less the slope of the
    /// response's phase against the angle, across a 2^24th of `f` either side.
    template <typename S>
    long double delay_of(const band_section<S>* words, std::size_t sections, long double f) {
        const long double step = f / 16777216.0L;
        const cplx        up   = response_of(words, sections, f + step);
        const cplx        down = response_of(words, sections, f - step);
        return -std::arg(up / down) / (4.0L * pi_long * step);
    }

    // --- Measured on the stage -------------------------------------------------------------------

    /// One output channel's transform at a frequency, and its group delay there: the transform weighted
    /// by the frame's index over it.
    struct transform {
        cplx h;
        cplx weighted;

        long double gain() const {
            return std::abs(h);
        }

        long double delay() const {
            return (weighted / h).real();
        }
    };

    template <typename S>
    transform transform_at(const std::vector<S>& out, std::size_t wide, std::size_t channel, long double f) {
        const cplx turn(std::cos(2.0L * pi_long * f), -std::sin(2.0L * pi_long * f));
        cplx       at(1.0L, 0.0L);
        transform  t{};
        for (std::size_t n = 0; n < out.size() / wide; ++n) {
            const long double v = static_cast<long double>(out[n * wide + channel]);
            t.h += v * at;
            t.weighted += (v * static_cast<long double>(n)) * at;
            at *= turn;
            if ((n & 1023U) == 1023U) {
                // The rotation again from its angle, so its error does not gather.
                const long double angle = 2.0L * pi_long * std::fmod(f * static_cast<long double>(n + 1), 1.0L);
                at                      = {std::cos(angle), -std::sin(angle)};
            }
        }
        return t;
    }

    /// What an impulse of 1 on every channel gives from a reset, `frames` frames of the output.
    template <typename Stage>
    std::vector<typename shape_of<Stage>::sample> impulse_of(const Stage& stage, std::size_t frames) {
        using sample = typename shape_of<Stage>::sample;
        std::vector<sample> in(frames * shape_of<Stage>::ch, sample{0});
        std::fill(in.begin(), in.begin() + static_cast<std::ptrdiff_t>(frames == 0 ? 0 : shape_of<Stage>::ch),
                  sample{1});
        return rig<Stage>(stage).run(in);
    }

    // --- A band that moves under a tone ----------------------------------------------------------

    /// What a tone saw of a move, its level before and after being the two designs' own.
    struct seen {
        double      peak;    ///< the most its envelope reached, dB
        std::size_t settled; ///< the frames after which it stands within a hundredth of its new level
    };

    /// One band given a tone of `hertz` at 48 kHz, `before` frames of it on the first design of `designs`
    /// and then each other design in turn, each reached over `length` frames and held as long (a step's
    /// one frame), and `after` frames more. The two channels are the tone a quarter turn apart, so the
    /// magnitude of the two outputs is its envelope at that frame.
    template <typename S, std::size_t Sections>
    seen moved_under(const std::vector<filter_bank_spec<S, 1>>& designs, std::uint32_t length, double hertz,
                     std::size_t before, std::size_t after) {
        using form           = shape<S, 2, 1, Sections>;
        using ramped         = typename form::ramped;
        const auto design_of = [&](std::size_t i) -> ramped {
            typename form::rows rows{};
            return ramped(filter_of<S, 1, Sections>(designs[i], rows), length);
        };
        rig<typename form::ramps> mine(typename form::ramps(design_of(0)));
        const std::size_t         each  = std::max<std::size_t>(length, 1);
        const std::size_t         total = before + (designs.size() - 1) * each + after;
        const cplx                goal  = [&]() -> cplx {
            const ramped last = design_of(designs.size() - 1);
            return response_of(last.filter.data(), Sections, static_cast<long double>(hertz) / 48000.0L);
        }();
        seen             got{0.0, 0};
        std::array<S, 2> y{};
        double           peak = 0.0;
        for (std::size_t n = 0; n < total; ++n) {
            if (n >= before && (n - before) % each == 0 && (n - before) / each + 1 < designs.size()) {
                mine.stage.set_design(design_of((n - before) / each + 1));
            }
            const double           turn = 2.0 * pi * std::fmod(hertz / rate * static_cast<double>(n), 1.0);
            const std::array<S, 2> x    = {static_cast<S>(std::cos(turn)), static_cast<S>(std::sin(turn))};
            mine.run(x.data(), 1, y.data());
            if (n >= before) {
                const std::complex<double> now(static_cast<double>(y[0]), static_cast<double>(y[1]));
                peak = std::max(peak, std::abs(now));
                const std::complex<double> want =
                    std::complex<double>(goal) * std::complex<double>(std::cos(turn), std::sin(turn));
                if (std::abs(now - want) > 0.01) {
                    got.settled = n - before + 1;
                }
            }
        }
        got.peak = decibels(static_cast<long double>(peak));
        return got;
    }

    /// Designs from one band to another, `steps` of them after the first, even in the logarithms of the
    /// centre and of Q.
    template <typename S>
    std::vector<filter_bank_spec<S, 1>> between(double hertz, double q, double to_hertz, double to_q, band_fit fit,
                                                std::size_t steps = 1) {
        std::vector<filter_bank_spec<S, 1>> out;
        for (std::size_t i = 0; i <= steps; ++i) {
            const double along = static_cast<double>(i) / static_cast<double>(steps);
            out.push_back(one_band<S>(hertz * std::pow(to_hertz / hertz, along), q * std::pow(to_q / q, along), fit));
        }
        return out;
    }

} // namespace filter_bank_support

#endif // CATENAE_TESTS_FILTER_BANK_SUPPORT_H
