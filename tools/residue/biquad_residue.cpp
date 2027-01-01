/// @file biquad_residue.cpp
/// @brief The wide run behind a floating biquad design's residue: what the stage itself keeps
/// moving under flush-to-zero once its input is zero, over many designs, against the bound its
/// design would state from the rows it holds.
///
///   catenae_biquad_residue [--designs N] [--seed S] [--literal FRAMES] [--settle FRAMES] [--watch FRAMES]
///                          [--q-decades D] [--gain DB] [--cuts N]
///
/// For `float` and then `double` it makes N designs from a seed: cookbook sections alone, cascades
/// of two to eight of them (half about one corner, half anywhere), Butterworths of orders 2 to
/// 16, and K-weightings. A corner is drawn log-evenly from the format's lowest frequency to a
/// quarter of the rate and, half the time, mirrored about it toward Nyquist; a Q log-evenly from
/// 0.001 to 100, `--q-decades` further decades at each end; a gain evenly from -24 to +24 dB, or
/// over `--gain` either side of 0. Then, with `--cuts`, N Butterworths more of every order from 1
/// to 16 and either response, in the type of order 16 by the spec's `order`, drawn after the rest,
/// so that those are the same designs with it and without. Each design that is made runs as
/// `biquad<S, 1, K>` under flush-to-zero from six inputs (an impulse, a square of period 64, a
/// square of period 2, a step, a tone at the angle of the pole nearest the circle, and noise),
/// each measured twice:
///
///  - *as stated*, where the exact tail is at most `--literal` frames: the input at full scale
///    and then the exact tail of zeros.
///  - *settled*, for every design: the same input scaled by a power of two so that the state it
///    leaves is a few bits above the smallest normal value (as many bits as `--settle` frames
///    of the slowest pole's decay cross, from 6 to 80 in float and to 800 in double), and then
///    the zeros the exact tail's own search gives from that state to the smallest normal value,
///    a frame a section more. A run that would take more than 16 times `--settle` frames of them
///    is counted as too long and not run.
///
/// What a run is judged by is the largest output of what follows: zeros a frame at a time, the
/// state compared every frame (Brent's search), until the state repeats or 65,536 frames pass,
/// and then, where it has not repeated, zeros to `--watch` frames in all. A design's result is
/// its runs' largest, compared with the bound, the larger of 256 and
/// `detail::held_residue_bound()` smallest normals, as a `float` where the design states one.
/// The program prints what it made and measured, each design past the bound, and returns 1 when
/// there is one.
//
// Copyright 2026 Timothy Place

#include <array>
#include <cmath>
#include <cstdarg>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <string>
#include <vector>

#include "catenae/biquad.h"
#include "catenae/biquad_design.h"
#include "catenae/expected.h"
#include "catenae/loudness_design.h"
#include "catenae/span.h"
#include "catenae_test/floating_point.h"

namespace {

    constexpr double      k_pi     = 3.14159265358979323846;
    constexpr std::size_t k_buffer = 1024;
    constexpr std::size_t k_drive  = 4096;
    constexpr int         k_inputs = 6;

    struct options {
        std::size_t   designs = 2000;
        std::uint64_t seed    = 1;
        std::size_t   literal = 300000;
        std::size_t   settle  = 200000;
        std::size_t   watch   = 1000000;
        double        decades = 0.0;  ///< how many more a Q is drawn from, at each end
        double        gain    = 24.0; ///< dB, either side of 0
        std::size_t   cuts    = 0;    ///< Butterworths more, of every order and both responses
    };

    /// splitmix64: the run is the same on every host for one seed.
    class random_source {
      public:
        explicit random_source(std::uint64_t seed) noexcept
        : m_state(seed) {}

        std::uint64_t next() noexcept {
            m_state += 0x9e3779b97f4a7c15ull;
            std::uint64_t z = m_state;
            z               = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
            z               = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
            return z ^ (z >> 31);
        }

        /// Evenly in [0, 1).
        double unit() noexcept {
            return static_cast<double>(next() >> 11) * (1.0 / 9007199254740992.0);
        }

        double between(double low, double high) noexcept {
            return low + (high - low) * unit();
        }

        double log_between(double low, double high) noexcept {
            return low * std::exp(std::log(high / low) * unit());
        }

        /// Evenly among 0 to count - 1, to what a remainder of 2^64 leaves.
        std::uint64_t below(std::uint64_t count) noexcept {
            return next() % count;
        }

      private:
        std::uint64_t m_state;
    };

    /// What one family in one format came to.
    struct tally {
        std::size_t made       = 0;
        std::size_t refused    = 0;
        std::size_t runs       = 0;   ///< runs judged
        std::size_t stated     = 0;   ///< of them, as stated
        std::size_t repeated   = 0;   ///< of them, those whose state repeated
        std::size_t too_long   = 0;   ///< settled runs not made
        std::size_t moving     = 0;   ///< designs with a run that did not come to rest
        std::size_t past_256   = 0;   ///< designs with a run past 256 smallest normals
        std::size_t past_bound = 0;   ///< designs with a run past the bound
        double      largest    = 0.0; ///< in smallest normals
        double      nearest    = 0.0; ///< the largest result over its bound
        std::string of_largest;
        std::string of_nearest;
    };

    template <typename S>
    constexpr double k_least = static_cast<double>(std::numeric_limits<S>::min());

    /// The settled run's most bits above the smallest normal value, and the scale the first pass
    /// is driven at, far from both ends of the format.
    template <typename S>
    constexpr int k_most_bits = std::numeric_limits<S>::max_exponent > 1000 ? 800 : 80;
    template <typename S>
    constexpr int k_first_scale = std::numeric_limits<S>::max_exponent > 1000 ? -400 : -40;

    /// A stage with its state, run a buffer at a time.
    template <typename S, std::size_t K>
    class runner {
      public:
        using stage_type = catenae::biquad<S, 1, K>;
        using state_type = typename stage_type::state;

        explicit runner(const catenae::biquad_design<S, K>& design)
        : m_stage(design)
        , m_in(k_drive)
        , m_out(k_drive) {}

        void reset() noexcept {
            m_state = state_type{};
        }

        const state_type& state() const noexcept {
            return m_state;
        }

        /// The largest magnitude the state holds.
        double state_peak() const noexcept {
            double peak = 0.0;
            for (const auto z : m_state.z) {
                const double v = std::fabs(static_cast<double>(z));
                peak           = v > peak ? v : peak;
            }
            return peak;
        }

        /// The input of a kind, at a scale, through the stage.
        void drive(int kind, double scale, double tone, random_source& random) {
            std::size_t count = k_drive;
            for (std::size_t n = 0; n < k_drive; ++n) {
                double x = 0.0;
                switch (kind) {
                case 0:
                    x = n == 0 ? 1.0 : 0.0;
                    break;
                case 1:
                    x = (n % 64) < 32 ? 1.0 : -1.0;
                    break;
                case 2:
                    x = (n % 2) == 0 ? 1.0 : -1.0;
                    break;
                case 3:
                    x = 1.0;
                    break;
                case 4:
                    x = std::sin(2.0 * k_pi * tone * static_cast<double>(n));
                    break;
                default:
                    x = random.between(-1.0, 1.0);
                    break;
                }
                m_in[n] = static_cast<S>(x * scale);
            }
            if (kind == 0) {
                count = 1;
            }
            static_cast<void>(m_stage.run(m_state, m_ws, catenae::span<const S>(m_in.data(), count),
                                          catenae::span<S>(m_out.data(), count)));
        }

        /// `count` frames of zeros, at most a buffer: the largest output's magnitude.
        double rest(std::size_t count) {
            if (!m_silent) {
                for (std::size_t n = 0; n < k_buffer; ++n) {
                    m_in[n] = S{0};
                }
                m_silent = true;
            }
            static_cast<void>(m_stage.run(m_state, m_ws, catenae::span<const S>(m_in.data(), count),
                                          catenae::span<S>(m_out.data(), count)));
            double peak = 0.0;
            for (std::size_t n = 0; n < count; ++n) {
                const double v = std::fabs(static_cast<double>(m_out[n]));
                peak           = v > peak ? v : peak;
            }
            return peak;
        }

        void driven() noexcept {
            m_silent = false;
        }

        /// `frames` of zeros, unjudged.
        void pass(std::size_t frames) {
            for (std::size_t done = 0; done < frames;) {
                const std::size_t count = frames - done < k_buffer ? frames - done : k_buffer;
                static_cast<void>(rest(count));
                done += count;
            }
        }

        /// Zeros a frame at a time until the state repeats or 65,536 frames pass, and then, where
        /// it has not, zeros to `watch` frames in all: the largest output. Whether it repeated.
        bool watch(std::size_t watch, double& largest) {
            constexpr std::size_t k_stepped = 65536;
            state_type            kept      = m_state;
            std::size_t           power     = 1;
            std::size_t           since     = 0;
            const S               zero      = S{0};
            S                     y         = S{0};
            for (std::size_t done = 0; done < k_stepped; ++done) {
                static_cast<void>(
                    m_stage.run(m_state, m_ws, catenae::span<const S>(&zero, 1), catenae::span<S>(&y, 1)));
                const double peak = std::fabs(static_cast<double>(y));
                largest           = peak > largest ? peak : largest;
                ++since;
                if (std::memcmp(&kept, &m_state, sizeof(state_type)) == 0) {
                    return true;
                }
                if (since == power) {
                    kept  = m_state;
                    power = 2 * power;
                    since = 0;
                }
            }
            for (std::size_t done = k_stepped; done < watch; done += k_buffer) {
                const double peak = rest(k_buffer);
                largest           = peak > largest ? peak : largest;
            }
            return false;
        }

      private:
        stage_type            m_stage;
        state_type            m_state{};
        catenae::no_workspace m_ws{};
        std::vector<S>        m_in;
        std::vector<S>        m_out;
        bool                  m_silent = false;
    };

    /// The rows a design holds, each as the double it is.
    template <typename S, std::size_t K>
    std::array<catenae::detail::biquad_row<double>, K> held_rows(const catenae::biquad_design<S, K>& design) {
        std::array<catenae::detail::biquad_row<double>, K> held{};
        for (std::size_t s = 0; s < K; ++s) {
            for (std::size_t j = 0; j < 5; ++j) {
                held[s][j] = static_cast<double>(design.table()[s][j]);
            }
        }
        return held;
    }

    /// The largest pole radius of the rows, and the frequency of the complex pair nearest the
    /// circle (a quarter of the rate where every pole is real).
    template <std::size_t K>
    void poles_of(const std::array<catenae::detail::biquad_row<double>, K>& held, double& radius, double& tone) {
        radius       = 0.0;
        tone         = 0.25;
        double round = 0.0;
        for (const auto& c : held) {
            const double half = -0.5 * c[3];
            const double disc = half * half - c[4];
            if (disc < 0.0) {
                const double r = std::sqrt(c[4]);
                if (r > round) {
                    round = r;
                    tone  = std::acos(half / r) / (2.0 * k_pi);
                }
                radius = r > radius ? r : radius;
            }
            else {
                const double r = std::fabs(half) + std::sqrt(disc);
                radius         = r > radius ? r : radius;
            }
        }
    }

    /// As stated: the input at full scale and the exact tail, then what follows.
    template <typename S, std::size_t K>
    void as_stated(runner<S, K>& run, std::size_t tail, int kind, double tone, const options& opt,
                   random_source& random, tally& t, double& worst) {
        run.reset();
        run.driven();
        run.drive(kind, 1.0, tone, random);
        run.pass(tail);
        ++t.runs;
        ++t.stated;
        t.repeated += run.watch(opt.watch, worst) ? 1u : 0u;
    }

    /// Settled: the input scaled so that the state it leaves is `bits` above the smallest normal
    /// value, the tail the exact tail's search gives from that state, then what follows.
    template <typename S, std::size_t K>
    void settled(runner<S, K>& run, const std::array<catenae::detail::biquad_row<double>, K>& held, double bits,
                 int kind, double tone, const options& opt, random_source& random, tally& t, double& worst) {
        run.reset();
        run.driven();
        run.drive(kind, std::ldexp(1.0, k_first_scale<S>), tone, random);
        const double first = run.state_peak();
        if (!(first > 0.0)) {
            return;
        }
        int by = static_cast<int>(std::lround(std::log2(k_least<S> / first) + bits)) + k_first_scale<S>;
        by     = by > 0 ? 0 : by;
        run.reset();
        run.driven();
        run.drive(kind, std::ldexp(1.0, by), tone, random);
        const double      peak = run.state_peak();
        const std::size_t tail =
            peak > k_least<S> ? catenae::detail::decay_frames<K>(held, std::log(peak), std::log(k_least<S>)) : K;
        if (tail > 16 * opt.settle) {
            ++t.too_long;
            return;
        }
        run.pass(tail);
        ++t.runs;
        t.repeated += run.watch(opt.watch, worst) ? 1u : 0u;
    }

    /// One design through its runs.
    template <typename S, std::size_t K>
    void measure(const catenae::biquad_design<S, K>& design, const std::string& what, const options& opt,
                 random_source& random, tally& t) {
        const auto held = held_rows(design);
        // What the design would state, in smallest normals: as a float where one is stated.
        const double raw =
            catenae::detail::held_residue_bound(catenae::span<const catenae::detail::biquad_row<double>>(held));
        const double wide   = raw > 256.0 ? raw : 256.0;
        const auto   as_f   = static_cast<float>(wide * k_least<S>);
        const double bound  = as_f > 0.0f ? static_cast<double>(as_f) / k_least<S> : wide;
        double       radius = 0.0;
        double       tone   = 0.25;
        poles_of(held, radius, tone);
        const double decay = radius > 0.0 && radius < 1.0 ? -std::log(radius) : 1.0; // nepers a frame
        double       bits  = std::floor(static_cast<double>(opt.settle) * decay / std::log(2.0));
        bits               = bits < 6.0 ? 6.0 : bits;
        bits               = bits > k_most_bits<S> ? static_cast<double>(k_most_bits<S>) : bits;

        runner<S, K> run(design);
        double       worst = 0.0;
        ++t.made;
        for (int kind = 0; kind < k_inputs; ++kind) {
            if (design.tail_frames() <= opt.literal) {
                as_stated(run, design.tail_frames(), kind, tone, opt, random, t, worst);
            }
            settled(run, held, bits, kind, tone, opt, random, t, worst);
        }
        const double in_least = worst / k_least<S>;
        t.moving += worst > 0.0 ? 1u : 0u;
        t.past_256 += in_least > 256.0 ? 1u : 0u;
        if (in_least > t.largest) {
            t.largest    = in_least;
            t.of_largest = what;
        }
        if (in_least / bound > t.nearest) {
            t.nearest    = in_least / bound;
            t.of_nearest = what;
        }
        if (in_least > bound) {
            ++t.past_bound;
            std::printf("  PAST THE BOUND: %s: %.6g smallest normals, its bound %.6g\n", what.c_str(), in_least, bound);
        }
    }

    /// A corner from the format's lowest to a quarter of the rate, mirrored half the time.
    template <typename S>
    double corner(random_source& random) {
        const double f = random.log_between(catenae::min_frequency<S>, 0.25);
        return random.below(2) == 0 ? f : 0.5 - f;
    }

    std::string words(const char* format, ...) __attribute__((format(printf, 1, 2)));

    std::string words(const char* format, ...) {
        std::array<char, 512> text{};
        va_list               arguments;
        va_start(arguments, format);
        static_cast<void>(std::vsnprintf(text.data(), text.size(), format, arguments));
        va_end(arguments);
        return std::string(text.data());
    }

    /// A cascade of K cookbook sections, about one corner or anywhere.
    template <typename S, std::size_t K>
    void cookbook(const options& opt, random_source& random, tally& t) {
        typename catenae::biquad_design<S, K>::table_type  rows{};
        std::array<catenae::detail::biquad_row<double>, K> held{};
        const bool                                         about = K > 1 && random.below(2) == 0;
        const double                                       at    = corner<S>(random);
        std::string                                        what = words("%zu cookbook section%s:", K, K > 1 ? "s" : "");
        float                                              residue = 0.0f;
        for (std::size_t s = 0; s < K; ++s) {
            catenae::biquad_spec spec{};
            spec.response = static_cast<catenae::biquad_response>(random.below(9));
            if (about) {
                const double f = at * std::exp2(random.between(-1.0, 1.0));
                spec.frequency = f < catenae::min_frequency<S> ? catenae::min_frequency<S> : f;
                spec.frequency =
                    spec.frequency > 0.5 - catenae::min_frequency<S> ? 0.5 - catenae::min_frequency<S> : spec.frequency;
            }
            else {
                spec.frequency = s == 0 ? at : corner<S>(random);
            }
            spec.q       = random.log_between(1e-3 * std::pow(10.0, -opt.decades), 100.0 * std::pow(10.0, opt.decades));
            spec.gain_db = random.between(-opt.gain, opt.gain);
            const auto one = catenae::biquad_design<S, 1>::from_spec(spec);
            if (!one.has_value()) {
                ++t.refused;
                return;
            }
            rows[s] = one->table()[0];
            for (std::size_t j = 0; j < 5; ++j) {
                held[s][j] = static_cast<double>(rows[s][j]);
            }
            residue = one->flush_residue();
            what += words(" (response %d, f %.9g, Q %.9g, %.6g dB)", static_cast<int>(spec.response), spec.frequency,
                          spec.q, spec.gain_db);
        }
        const std::size_t             tail    = catenae::detail::design_tail_counts<S, K>(held, held).exact;
        const catenae::biquad_numbers numbers = {0.0f, 0.0f, tail, tail, residue};
        measure(catenae::biquad_design<S, K>::from_table(rows, numbers), what, opt, random, t);
    }

    template <typename S, std::size_t Order>
    void butterworth(const options& opt, random_source& random, tally& t) {
        const double cutoff = corner<S>(random);
        const auto   design = catenae::butterworth_design<S, Order>::from_spec(catenae::butterworth_spec{cutoff});
        if (!design.has_value()) {
            ++t.refused;
            return;
        }
        measure(*design, words("a Butterworth of order %zu at %.9g", Order, cutoff), opt, random, t);
    }

    /// A cut of any order to 16, either response, as a type that makes all of them makes it.
    template <typename S>
    void cut(const options& opt, random_source& random, tally& t) {
        const double        cutoff = corner<S>(random);
        const std::uint32_t order  = 1U + static_cast<std::uint32_t>(random.below(16));
        const bool          high   = random.below(2) == 1;
        const auto          design = catenae::butterworth_design<S, 16>::from_spec(
            {cutoff, high ? catenae::butterworth_response::highpass : catenae::butterworth_response::lowpass, order});
        if (!design.has_value()) {
            ++t.refused;
            return;
        }
        measure(*design,
                words("a Butterworth %s of order %u at %.9g", high ? "high-pass" : "low-pass",
                      static_cast<unsigned>(order), cutoff),
                opt, random, t);
    }

    template <typename S>
    void weighting(const options& opt, random_source& random, tally& t) {
        const double rate   = random.log_between(8000.0, 768000.0);
        const auto   design = catenae::k_weighting_design<S>::from_spec(catenae::loudness_spec{rate});
        if (!design.has_value()) {
            ++t.refused;
            return;
        }
        measure(*design, words("K-weighting at %.9g Hz", rate), opt, random, t);
    }

    template <typename S>
    void cascade(std::uint64_t sections, const options& opt, random_source& random, tally& t) {
        switch (sections) {
        case 2:
            cookbook<S, 2>(opt, random, t);
            break;
        case 3:
            cookbook<S, 3>(opt, random, t);
            break;
        case 4:
            cookbook<S, 4>(opt, random, t);
            break;
        case 5:
            cookbook<S, 5>(opt, random, t);
            break;
        case 6:
            cookbook<S, 6>(opt, random, t);
            break;
        case 7:
            cookbook<S, 7>(opt, random, t);
            break;
        default:
            cookbook<S, 8>(opt, random, t);
            break;
        }
    }

    template <typename S>
    void order(std::uint64_t half, const options& opt, random_source& random, tally& t) {
        switch (half) {
        case 1:
            butterworth<S, 2>(opt, random, t);
            break;
        case 2:
            butterworth<S, 4>(opt, random, t);
            break;
        case 3:
            butterworth<S, 6>(opt, random, t);
            break;
        case 4:
            butterworth<S, 8>(opt, random, t);
            break;
        case 5:
            butterworth<S, 10>(opt, random, t);
            break;
        case 6:
            butterworth<S, 12>(opt, random, t);
            break;
        case 7:
            butterworth<S, 14>(opt, random, t);
            break;
        default:
            butterworth<S, 16>(opt, random, t);
            break;
        }
    }

    void report(const char* format, const char* family, const tally& t) {
        std::printf("%s, %s: %zu designs made and %zu refused; %zu runs judged, %zu of them as stated, %zu whose "
                    "state repeated, and %zu too long to run; %zu designs keep moving, %zu past 256 smallest normals, "
                    "%zu past the bound\n",
                    format, family, t.made, t.refused, t.runs, t.stated, t.repeated, t.too_long, t.moving, t.past_256,
                    t.past_bound);
        if (t.largest > 0.0) {
            std::printf("    the largest: %.6g smallest normals, %s\n", t.largest, t.of_largest.c_str());
            std::printf("    the nearest its bound: %.6g of it, %s\n", t.nearest, t.of_nearest.c_str());
        }
    }

    /// The families in one format: three designs in ten a section alone, four a cascade, a
    /// quarter Butterworths and a twentieth K-weightings. Returns the designs past the bound.
    template <typename S>
    std::size_t format(const char* name, const options& opt) {
        random_source random(opt.seed);
        tally         alone;
        tally         cascades;
        tally         butterworths;
        tally         weightings;
        for (std::size_t n = 0; n < opt.designs; ++n) {
            const std::uint64_t draw = random.below(20);
            if (draw < 6) {
                cookbook<S, 1>(opt, random, alone);
            }
            else if (draw < 14) {
                cascade<S>(2 + random.below(7), opt, random, cascades);
            }
            else if (draw < 19) {
                order<S>(1 + random.below(8), opt, random, butterworths);
            }
            else {
                weighting<S>(opt, random, weightings);
            }
        }
        report(name, "a cookbook section alone", alone);
        report(name, "cascades of 2 to 8 cookbook sections", cascades);
        report(name, "Butterworths of orders 2 to 16", butterworths);
        report(name, "K-weightings", weightings);
        tally cuts;
        for (std::size_t n = 0; n < opt.cuts; ++n) {
            cut<S>(opt, random, cuts);
        }
        if (opt.cuts != 0) {
            report(name, "Butterworths of every order to 16, either response", cuts);
        }
        std::fflush(stdout);
        return cuts.past_bound + alone.past_bound + cascades.past_bound + butterworths.past_bound
               + weightings.past_bound;
    }

} // namespace


int main(int argc, char** argv) {
    options opt;
    for (int i = 1; i + 1 < argc; i += 2) {
        const std::string        key   = argv[i];
        const unsigned long long value = std::strtoull(argv[i + 1], nullptr, 10);
        if (key == "--designs") {
            opt.designs = static_cast<std::size_t>(value);
        }
        else if (key == "--seed") {
            opt.seed = value;
        }
        else if (key == "--literal") {
            opt.literal = static_cast<std::size_t>(value);
        }
        else if (key == "--settle") {
            opt.settle = static_cast<std::size_t>(value);
        }
        else if (key == "--watch") {
            opt.watch = static_cast<std::size_t>(value);
        }
        else if (key == "--q-decades") {
            opt.decades = static_cast<double>(value);
        }
        else if (key == "--gain") {
            opt.gain = static_cast<double>(value);
        }
        else if (key == "--cuts") {
            opt.cuts = static_cast<std::size_t>(value);
        }
        else {
            std::fprintf(stderr,
                         "usage: %s [--designs N] [--seed S] [--literal FRAMES] [--settle FRAMES] [--watch FRAMES] "
                         "[--q-decades D] [--gain DB] [--cuts N]\n",
                         argv[0]);
            return 2;
        }
    }
    const bool was = catenae_test::set_flush_to_zero(true);
    static_cast<void>(was);
    std::printf("seed %llu, %zu designs a format, as stated to %zu frames of tail, settled over %zu frames, watched "
                "for %zu\n",
                static_cast<unsigned long long>(opt.seed), opt.designs, opt.literal, opt.settle, opt.watch);
    std::size_t past = format<float>("float", opt);
    past += format<double>("double", opt);
    std::printf("designs past the bound: %zu\n", past);
    return past == 0 ? 0 : 1;
}
