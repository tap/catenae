/// @file design_bits.cpp
/// @brief Every bit of the biquad designs a seed draws, to compare two trees of the library by.
///
///   catenae_design_bits COUNT SEED
///
/// For each of the five formats it prints what `COUNT` draws of each family come to, a line a design:
/// even-order Butterworth low-passes of orders 2 to 16, cookbook sections of every response,
/// K-weightings, and cascades of two to four drawn sections, with sections at their end that pass their
/// input, by `from_rows()`. A corner is drawn log-evenly from under the format's lowest to a quarter of
/// the rate and, half the time, mirrored about it toward Nyquist, and the ends of the range, values past
/// them and values that are not finite are among them, so refusals are drawn too. A line holds the bits
/// of every coefficient, the gain shift, the latency, its deviation, both tails and the residue, or the
/// status. It names nothing that an earlier tree of the library lacks, so the same source is compiled
/// over two trees and the two outputs compared whole:
///
///   g++ -std=c++17 -O2 -ffp-contract=off -fno-exceptions -fno-rtti -I TREE/include -I CONFIG
///       -o bits tools/cuts/design_bits.cpp TREE/src/biquad_design.cpp TREE/src/biquad_rows.cpp
///       TREE/src/loudness_design.cpp TREE/src/handler/trap.cpp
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

#include "catenae/biquad_design.h"
#include "catenae/biquad_rows.h"
#include "catenae/expected.h"
#include "catenae/loudness_design.h"
#include "catenae/sample_format.h"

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
    void line(const catenae::expected<Design, catenae::status>& made, tally& t) {
        if (!made) {
            ++t.refused;
            std::printf("status %d\n", static_cast<int>(made.error()));
            return;
        }
        ++t.made;
        for (const auto& row : made->table()) {
            for (const auto c : row) {
                bits(c);
            }
        }
        std::printf(" k%d", made->gain_shift());
        bits(made->latency().nominal);
        bits(made->latency().deviation);
        bits(static_cast<std::uint64_t>(made->tail_frames()));
        bits(static_cast<std::uint64_t>(made->practical_tail_frames()));
        bits(made->flush_residue());
        std::printf("\n");
    }

    /// A corner, one in sixteen of them an end of the range, a value past one or one that is not finite.
    template <typename S>
    double corner(random_source& random) {
        const double low = catenae::min_frequency<S>;
        switch (random.next() % 128U) {
        case 0:
            return low;
        case 1:
            return 0.5 - low;
        case 2:
            return std::nextafter(low, 0.0);
        case 3:
            return std::nextafter(0.5 - low, 1.0);
        case 4:
            return std::numeric_limits<double>::quiet_NaN();
        case 5:
            return std::numeric_limits<double>::infinity();
        case 6:
            return 0.25;
        case 7:
            return -0.1;
        default:
            break;
        }
        const double f = random.log_between(0.9 * low, 0.25);
        return random.next() % 2U == 0U ? f : 0.5 - f;
    }

    template <typename S, std::size_t Order>
    void butterworth(random_source& random, tally& t) {
        line(catenae::butterworth_design<S, Order>::from_spec({corner<S>(random)}), t);
    }

    template <typename S>
    catenae::biquad_spec section(random_source& random) {
        catenae::biquad_spec spec;
        spec.response  = static_cast<catenae::biquad_response>(random.next() % 9U);
        spec.frequency = corner<S>(random);
        spec.q         = random.log_between(0.05, 50.0);
        spec.gain_db   = random.between(-18.0, 18.0);
        return spec;
    }

    template <typename S>
    void cascade(random_source& random, tally& t) {
        catenae::biquad_rows<4> rows{};
        const std::size_t       count = 2 + random.next() % 3U;
        for (std::size_t s = 0; s < count; ++s) {
            const auto one = catenae::biquad_design<double>::from_spec(section<S>(random));
            if (one) {
                rows.rows[s] = one->table()[0];
            }
        }
        line(catenae::biquad_design<S, 4>::from_rows(rows), t);
    }

    template <typename S>
    void format(const char* name, std::size_t count, std::uint64_t seed) {
        random_source random(seed);
        tally         butterworths;
        tally         sections;
        tally         weightings;
        tally         cascades;
        for (std::size_t n = 0; n < count; ++n) {
            butterworth<S, 2>(random, butterworths);
            butterworth<S, 4>(random, butterworths);
            butterworth<S, 6>(random, butterworths);
            butterworth<S, 8>(random, butterworths);
            butterworth<S, 10>(random, butterworths);
            butterworth<S, 12>(random, butterworths);
            butterworth<S, 14>(random, butterworths);
            butterworth<S, 16>(random, butterworths);
            line(catenae::biquad_design<S>::from_spec(section<S>(random)), sections);
            line(
                catenae::k_weighting_design<S>::from_spec(catenae::loudness_spec{random.log_between(8000.0, 768000.0)}),
                weightings);
            cascade<S>(random, cascades);
        }
        std::fprintf(stderr,
                     "%s: Butterworths %zu made and %zu refused, cookbook sections %zu and %zu, K-weightings %zu and "
                     "%zu, cascades of a caller's rows %zu and %zu\n",
                     name, butterworths.made, butterworths.refused, sections.made, sections.refused, weightings.made,
                     weightings.refused, cascades.made, cascades.refused);
    }

} // namespace


int main(int argc, char** argv) {
    if (argc != 3) {
        std::fprintf(stderr, "usage: %s COUNT SEED\n", argv[0]);
        return 2;
    }
    const auto          count = static_cast<std::size_t>(std::strtoull(argv[1], nullptr, 10));
    const std::uint64_t seed  = std::strtoull(argv[2], nullptr, 10);
    format<float>("float", count, seed);
    format<double>("double", count, seed);
    format<catenae::q15>("q15", count, seed);
    format<catenae::q31>("q31", count, seed);
    format<catenae::q4_27>("Q4.27", count, seed);
    return 0;
}
