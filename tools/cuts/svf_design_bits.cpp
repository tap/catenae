/// @file svf_design_bits.cpp
/// @brief Every bit of the state-variable filter's designs a seed draws, to compare two trees of the library
/// by.
///
///   catenae_svf_design_bits COUNT CONTROLLED SEED
///
/// For each of the five formats it prints a line a design: `COUNT` draws of every response at one, two and four
/// sections, by `from_spec()`; as many of a caller's own rows, the rows of a drawn design with, half the
/// time, others that pass their input after them, by `from_rows()`, its latency worked out or stated; and
/// `CONTROLLED` draws of a controlled design over a range of corners, at each of the three. A corner is
/// drawn log-evenly from under the format's lowest to a quarter of the rate and, half the time, mirrored
/// about it toward Nyquist, and the ends of the range, values past them and values that are not finite are
/// among them, so refusals are drawn too. A line holds the bits of every word, `a1` and `a2` among them, the
/// latency, its deviation, both tails and the residue, and of a controlled design its control's range and
/// its factor besides; or the status. It names nothing that an earlier tree of the library lacks, so the
/// same source is compiled over two trees and the two outputs compared whole:
///
///   g++ -std=c++17 -O2 -ffp-contract=off -fno-exceptions -fno-rtti -I TREE/include -I CONFIG
///       -o bits tools/cuts/svf_design_bits.cpp TREE/src/svf_design.cpp TREE/src/handler/trap.cpp
//
// Copyright 2026 Timothy Place

#include <array>
#include <cinttypes>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>

#include "catenae/expected.h"
#include "catenae/latency_band.h"
#include "catenae/sample_format.h"
#include "catenae/svf_controlled_design.h"
#include "catenae/svf_design.h"
#include "catenae/svf_rows.h"

namespace {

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

        double between(double low, double high) noexcept {
            return low + (high - low) * (static_cast<double>(next() >> 11) * (1.0 / 9007199254740992.0));
        }

        double log_between(double low, double high) noexcept {
            return low * std::exp(std::log(high / low) * between(0.0, 1.0));
        }

      private:
        std::uint64_t m_state;
    };

    struct tally {
        std::size_t made    = 0;
        std::size_t refused = 0;
    };

    template <typename T>
    void bits(T value) {
        std::uint64_t word = 0;
        std::memcpy(&word, &value, sizeof value);
        std::printf(" %" PRIx64, word);
    }

    template <typename Design>
    void words(const Design& made) {
        for (const auto& row : made.rows()) {
            for (const auto word : row) {
                bits(word);
            }
        }
        for (const auto& pair : made.derived()) {
            bits(pair[0]);
            bits(pair[1]);
        }
    }

    template <typename Design>
    void numbers(const Design& made) {
        bits(made.latency().nominal);
        bits(made.latency().deviation);
        bits(static_cast<std::uint64_t>(made.tail_frames()));
        bits(static_cast<std::uint64_t>(made.practical_tail_frames()));
        bits(made.flush_residue());
        bits(made.ramp_frames());
        std::printf("\n");
    }

    template <typename Design>
    bool refused(const catenae::expected<Design, catenae::status>& made, tally& t) {
        if (made) {
            ++t.made;
            return false;
        }
        ++t.refused;
        std::printf("status %d\n", static_cast<int>(made.error()));
        return true;
    }

    template <typename Design>
    void line(const catenae::expected<Design, catenae::status>& made, tally& t) {
        if (!refused(made, t)) {
            words(*made);
            numbers(*made);
        }
    }

    template <typename Design>
    void controlled_line(const catenae::expected<Design, catenae::status>& made, tally& t) {
        if (!refused(made, t)) {
            words(made->design());
            bits(made->lowest());
            bits(made->highest());
            bits(made->rest());
            bits(made->factor());
            numbers(*made);
        }
    }

    /// A corner, one in sixteen of them an end of the range, a value past one or one that is not finite.
    template <typename S>
    catenae::detail::svf_real_t<S> corner(random_source& random) {
        using real      = catenae::detail::svf_real_t<S>;
        const real low  = catenae::svf_min_frequency<S>;
        const real high = catenae::svf_max_frequency<S>;
        switch (random.next() % 128U) {
        case 0:
            return low;
        case 1:
            return high;
        case 2:
            return std::nextafter(low, real{0});
        case 3:
            return std::nextafter(high, real{1});
        case 4:
            return std::numeric_limits<real>::quiet_NaN();
        case 5:
            return std::numeric_limits<real>::infinity();
        case 6:
            return static_cast<real>(0.25);
        case 7:
            return static_cast<real>(-0.1);
        default:
            break;
        }
        const double f = random.log_between(0.9 * static_cast<double>(low), 0.25);
        return static_cast<real>(random.next() % 2U == 0U ? f : 0.5 - f);
    }

    template <typename S>
    catenae::svf_spec<S> drawn(random_source& random, double most_q) {
        using real = catenae::detail::svf_real_t<S>;
        catenae::svf_spec<S> spec;
        spec.response    = static_cast<catenae::svf_response>(random.next() % 11U);
        spec.frequency   = corner<S>(random);
        spec.q           = static_cast<real>(random.log_between(0.06, most_q));
        spec.resonance   = static_cast<real>(random.next() % 4U == 0U ? 0.0 : random.between(-0.01, 1.01));
        spec.position    = static_cast<real>(random.between(-0.01, 1.01));
        spec.gain_db     = static_cast<real>(random.between(-25.0, 25.0));
        spec.ramp_frames = static_cast<std::uint32_t>(random.next() % 4096U);
        return spec;
    }

    /// A caller's rows: those of a design drawn in the designer's own type, and then `Idle` that pass their input.
    template <typename S, std::size_t Sections, std::size_t Idle>
    void rows_of(random_source& random, tally& t) {
        using real                 = catenae::detail::svf_real_t<S>;
        catenae::svf_spec<S>    in = drawn<S>(random, 100.0);
        catenae::svf_spec<real> spec;
        spec.response    = in.response;
        spec.frequency   = in.frequency;
        spec.q           = in.q;
        spec.resonance   = in.resonance;
        spec.position    = in.position;
        spec.gain_db     = in.gain_db;
        spec.ramp_frames = in.ramp_frames;
        const auto made  = catenae::svf_design<real, Sections>::from_spec(spec);
        if (!made) {
            std::printf("none\n");
            return;
        }
        catenae::svf_rows<S, Sections + Idle> rows;
        for (std::size_t s = 0; s < Sections + Idle; ++s) {
            rows.rows[s] = s < Sections ? made->rows()[s]
                                        : std::array<real, 5>{made->rows()[0][0], real{2}, real{1}, real{0}, real{0}};
        }
        rows.reference_frequency = random.next() % 2U == 0U ? real{0} : spec.frequency;
        rows.band = random.next() % 2U == 0U ? catenae::latency_band::everywhere : catenae::latency_band::passband;
        rows.ramp_frames = spec.ramp_frames;
        using design     = catenae::svf_design<S, Sections + Idle>;
        line(random.next() % 4U == 0U ? design::from_rows(rows, {12.5f, 3.0f}) : design::from_rows(rows), t);
    }

    template <typename S, std::size_t Sections>
    void controlled(random_source& random, tally& t) {
        using real                               = catenae::detail::svf_real_t<S>;
        const catenae::svf_spec<S>          spec = drawn<S>(random, 20.0);
        const real                          low  = spec.frequency * static_cast<real>(random.between(0.1, 1.01));
        const real                          high = spec.frequency * static_cast<real>(random.between(0.99, 4.0));
        const catenae::svf_control_range<S> range{random.next() % 4U == 0U ? real{0} : low,
                                                  random.next() % 4U == 0U ? real{0} : high};
        controlled_line(catenae::svf_controlled_design<S, Sections>::from_spec(spec, range), t);
    }

    template <typename S>
    void every_family(const char* format, long count, long ranged, std::uint64_t seed) {
        random_source random(seed);
        tally         t;
        for (long i = 0; i < count; ++i) {
            line(catenae::svf_design<S, 1>::from_spec(drawn<S>(random, 105.0)), t);
            line(catenae::svf_design<S, 2>::from_spec(drawn<S>(random, 105.0)), t);
            line(catenae::svf_design<S, 4>::from_spec(drawn<S>(random, 105.0)), t);
            rows_of<S, 1, 0>(random, t);
            rows_of<S, 2, 0>(random, t);
            rows_of<S, 4, 0>(random, t);
            rows_of<S, 1, 1>(random, t);
            rows_of<S, 2, 2>(random, t);
            rows_of<S, 1, 3>(random, t);
        }
        for (long i = 0; i < ranged; ++i) {
            controlled<S, 1>(random, t);
            controlled<S, 2>(random, t);
            controlled<S, 4>(random, t);
        }
        std::fprintf(stderr, "%s: %zu made, %zu refused\n", format, t.made, t.refused);
    }

} // namespace


int main(int argc, char** argv) {
    const long          count  = argc > 1 ? std::strtol(argv[1], nullptr, 10) : 100;
    const long          ranged = argc > 2 ? std::strtol(argv[2], nullptr, 10) : 10;
    const std::uint64_t seed   = argc > 3 ? std::strtoull(argv[3], nullptr, 10) : 1;
    every_family<float>("float", count, ranged, seed);
    every_family<double>("double", count, ranged, seed);
    every_family<catenae::q15>("q15", count, ranged, seed);
    every_family<catenae::q31>("q31", count, ranged, seed);
    every_family<catenae::q4_27>("q4_27", count, ranged, seed);
    return 0;
}
