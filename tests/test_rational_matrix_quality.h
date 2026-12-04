/// @file test_rational_matrix_quality.h
/// @brief The coverage matrix's 92 rows within a family, each measured on catenae's own chain:
/// a tone battery at a profile (CAT-RATIONAL-CHAIN-004) and the impulse against the latency,
/// which a file a profile runs (tests/test_rational_matrix_quality_*.cpp).
//
// Copyright 2026 Timothy Place
//
// Carried from SampleRateTap's rational/tests/test_matrix.cpp at 4496888 (NOTICE.md):
// Matrix.EveryRowMeetsSuperEconomy, EveryRowMeetsEconomy, EveryRowMeetsBalanced and
// EveryRowMeetsTransparent, and Matrix.EveryRowStreamsExactlyAndPeaksAtItsLatency. The rows are
// the carried table's (tests/support/rational_matrix_rows.h); the chains are catenae's own types,
// built from each row's ratios as tests/test_rational_matrix.cpp builds them; and the amplitudes
// are read by the battery's instrument (catenae_test/analysis.h).
//
// The measurement is SampleRateTap's. A tone at an exact bin of the analysis window goes through
// the chain, and the amplitude is read at its own bin and at every bin an image or an alias can
// land on, |k R_j +- f| folded to the output's Nyquist over every rate R_j of the chain, that
// lies at or below the profile's f_pass: the promise is the passband's, and between f_pass and
// the output's Nyquist the output is unspecified. The window is n output frames after the
// transient, n a multiple of every R_j / f_out's denominator, so every such frequency is a bin,
// the fit's two columns are orthogonal over it, and each component is read without leakage,
// which is what resolves -120 dB beside a tone at -6 dBFS.
//
// SampleRateTap's other 90 rows go through bridge: tests/test_bridge_matrix_quality.h runs this
// measurement over them.
//
// SampleRateTap runs it in double. Here it runs in float too: float's four partial sums are
// catenae's own arithmetic, which no fingerprint of SampleRateTap's reaches.
//
// A file a profile, as the references are: a translation unit holds one profile's chains in the
// two formats, not all four's.

#ifndef CATENAE_TESTS_TEST_RATIONAL_MATRIX_QUALITY_H
#define CATENAE_TESTS_TEST_RATIONAL_MATRIX_QUALITY_H

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <numeric>
#include <set>
#include <type_traits>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/profile.h"
#include "catenae/rational_chain.h"
#include "catenae_test/analysis.h"
#include "rational_matrix_rows.h"
#include "test_rational_quality.h"

// Under an emulator the battery is left to the hosted legs: 92 chains a profile in software
// double, each tone's fit a sine and a cosine a frame, is hours there, and the arithmetic it
// measures is every target's (the references pin the same chains' bits on every leg).
#if !defined(CATENAE_TEST_EMULATED)

namespace catenae_test {

    namespace rational_matrix_quality {

        namespace m  = catenae_test::rational_matrix;
        namespace an = catenae_test::analysis;
        namespace q  = catenae_test::rational_quality;

        constexpr std::size_t row_count = sizeof m::rows / sizeof m::rows[0];

        // ---- A row's chain, as catenae's type ------------------------------------------------

        template <std::size_t Row, bool Tier120>
        constexpr m::stage stage_at(std::size_t k) {
            return Tier120 ? m::rows[Row].tier120[k] : m::rows[Row].tier70[k];
        }

        template <std::size_t Row, bool Tier120>
        constexpr std::size_t stages_of() {
            return Tier120 ? m::rows[Row].tier120_stages : m::rows[Row].tier70_stages;
        }

        /// Stage K of a row's chain at a tier as catenae's ratio: variable templates, so a pack
        /// of K expands in a template argument list on every compiler
        /// (tests/test_rational_matrix.cpp).
        template <std::size_t Row, bool Tier120, std::size_t K>
        constexpr std::uint32_t stage_up = stage_at<Row, Tier120>(K).up;
        template <std::size_t Row, bool Tier120, std::size_t K>
        constexpr std::uint32_t stage_down = stage_at<Row, Tier120>(K).down;
        template <std::size_t Row, bool Tier120, std::size_t K>
        using stage_ratio = catenae::ratio_t<stage_up<Row, Tier120, K>, stage_down<Row, Tier120, K>>;

        template <typename S, std::size_t Row, bool Tier120, typename Profile, typename Index>
        struct row_chain;

        template <typename S, std::size_t Row, bool Tier120, typename Profile, std::size_t... K>
        struct row_chain<S, Row, Tier120, Profile, std::index_sequence<K...>> {
            using type = catenae::rational_chain<S, 1, Profile, stage_ratio<Row, Tier120, K>...>;
        };

        /// A row's chain at a profile, mono: the 120 dB tier's at transparent, the 70 dB tier's
        /// at the other three, as the matrix runs them.
        template <typename S, std::size_t Row, typename Profile>
        using row_chain_at = typename row_chain<
            S, Row, std::is_same<Profile, catenae::transparent>::value, Profile,
            std::make_index_sequence<stages_of<Row, std::is_same<Profile, catenae::transparent>::value>()>>::type;

        // ---- The chains behind one interface -------------------------------------------------

        /// A chain with its type erased: many rows share a chain's type, so the measurement is
        /// written once against this and a row's own code is its factory alone.
        template <typename V>
        class any_chain {
          public:
            any_chain()                            = default;
            any_chain(const any_chain&)            = delete;
            any_chain& operator=(const any_chain&) = delete;
            virtual ~any_chain()                   = default;

            virtual void                       reset()                                                = 0;
            virtual std::size_t                outputs_for(std::size_t n) const                       = 0;
            virtual std::size_t                frames_needed(std::size_t k) const                     = 0;
            virtual std::size_t                process(const std::vector<V>& in, std::vector<V>& out) = 0;
            virtual std::size_t                flush_outputs() const                                  = 0;
            virtual std::size_t                flush(std::vector<V>& out)                             = 0;
            virtual double                     latency() const                                        = 0;
            virtual std::unique_ptr<any_chain> clone() const                                          = 0;
        };

        template <typename Chain>
        class chain_of final : public any_chain<typename Chain::input_port::value_type> {
            using v = typename Chain::input_port::value_type;

          public:
            chain_of()
            : m_memory(std::make_unique<catenae::memory_of<Chain>>()) {
                m_chain.reset(m_memory->state);
            }

            void reset() override {
                m_chain.reset(m_memory->state);
            }

            std::size_t outputs_for(std::size_t n) const override {
                return m_chain.outputs_for(m_memory->state, n);
            }

            std::size_t frames_needed(std::size_t k) const override {
                return m_chain.frames_needed(m_memory->state, k);
            }

            /// Every frame of `in` in one call; `out` is sized to what it writes.
            std::size_t process(const std::vector<v>& in, std::vector<v>& out) override {
                out.resize(m_chain.outputs_for(m_memory->state, in.size()));
                return m_chain.process(*m_memory, catenae::span<const v>(in.data(), in.size()),
                                       catenae::span<v>(out.data(), out.size()));
            }

            /// What a flush from here writes: the outputs of the exact tail's frames.
            std::size_t flush_outputs() const override {
                return m_chain.outputs_for(m_memory->state,
                                           m_chain.flush_remaining(m_memory->state, catenae::tail::exact));
            }

            /// The whole tail, the exact one; `out` is sized to what it writes.
            std::size_t flush(std::vector<v>& out) override {
                const std::size_t burst = Chain::max_outputs_for(1);
                out.assign(Chain::max_outputs_for(m_chain.flush_remaining(m_memory->state, catenae::tail::exact))
                               + burst,
                           v{0});
                std::size_t made = 0;
                while (m_chain.flush_remaining(m_memory->state, catenae::tail::exact) > 0
                       && out.size() - made >= burst) {
                    made += m_chain.flush(*m_memory, catenae::span<v>(out.data() + made, out.size() - made),
                                          catenae::tail::exact);
                }
                out.resize(made);
                return made;
            }

            double latency() const override {
                return static_cast<double>(Chain::exact_latency.up) / static_cast<double>(Chain::exact_latency.down);
            }

            std::unique_ptr<any_chain<v>> clone() const override {
                auto copy       = std::make_unique<chain_of>();
                *copy->m_memory = *m_memory;
                return copy;
            }

          private:
            Chain                                      m_chain{};
            std::unique_ptr<catenae::memory_of<Chain>> m_memory;
        };

        template <typename V>
        using factory = std::unique_ptr<any_chain<V>> (*)();

        template <typename S, std::size_t Row, typename Profile>
        std::unique_ptr<any_chain<catenae::storage_t<S>>> build() {
            return std::make_unique<chain_of<row_chain_at<S, Row, Profile>>>();
        }

        template <typename S, typename Profile, std::size_t... Row>
        std::array<factory<catenae::storage_t<S>>, sizeof...(Row)> factories_of(std::index_sequence<Row...>) {
            return {{&build<S, Row, Profile>...}};
        }

        /// Every row's factory at a profile, in the rows' order.
        template <typename S, typename Profile>
        std::array<factory<catenae::storage_t<S>>, row_count> factories() {
            return factories_of<S, Profile>(std::make_index_sequence<row_count>{});
        }

        /// The rates along a row's chain at a tier, in Hz: before each stage, and after the last.
        /// A row is this matrix's or the one through bridge's (tests/test_bridge_matrix_quality.h).
        template <typename Row>
        std::vector<std::size_t> rates_of(const Row& r, bool tier120) {
            const auto*              stages = tier120 ? r.tier120 : r.tier70;
            const std::size_t        count  = tier120 ? r.tier120_stages : r.tier70_stages;
            std::vector<std::size_t> rates{r.src_hz};
            for (std::size_t k = 0; k < count; ++k) {
                EXPECT_EQ(rates.back() * stages[k].up % stages[k].down, 0u) << "a rate along the chain is whole";
                rates.push_back(rates.back() * stages[k].up / stages[k].down);
            }
            EXPECT_EQ(rates.back(), r.dst_hz) << r.src_hz << " -> " << r.dst_hz << ": the chain's ratio is the pair's";
            return rates;
        }

        // ---- The measurement -----------------------------------------------------------------

        /// The analysis length: a multiple of every denominator of R_j / f_out, at least `target`.
        inline std::size_t analysis_length(const std::vector<std::size_t>& rates, std::size_t target) {
            const std::size_t f_out = rates.back();
            std::size_t       n0    = 1;
            for (const std::size_t r : rates) {
                n0 = std::lcm(n0, f_out / std::gcd(r, f_out));
            }
            return n0 * ((target + n0 - 1) / n0);
        }

        /// What one tone measured, in dB re the input's amplitude.
        struct tone_result {
            double worst_spur_db;  ///< the largest product at or below the passband's last bin, the tone apart
            double worst_image_db; ///< the largest product anywhere, the tone apart, when asked for
            double gain_db;        ///< the tone's own bin
        };

        /// Bin b of an n-frame window, folded into [0, n / 2].
        inline std::size_t fold_bin(std::size_t b, std::size_t n) {
            const std::size_t at = b % n;
            return at > n / 2 ? n - at : at;
        }

        /// The bins a tone at `bin` can reach through a chain: its images and aliases about every
        /// multiple of every rate the chain passes through, folded.
        inline std::set<std::size_t> product_bins(const std::vector<std::size_t>& rates, std::size_t n,
                                                  std::size_t bin) {
            std::set<std::size_t> bins;
            for (const std::size_t r : rates) {
                const std::size_t ru = r * n / rates.back(); // exact by n's construction
                for (std::size_t k = 0; k * ru <= 2 * n + bin; ++k) {
                    bins.insert(fold_bin(k * ru + bin, n));
                    bins.insert(fold_bin(k * ru >= bin ? k * ru - bin : bin - k * ru, n));
                }
            }
            return bins;
        }

        /// The amplitude at bin b of a window. The instrument at an exact bin of the window is that
        /// bin of its DFT: the two columns are orthogonal over a whole number of cycles. At DC and
        /// at the output's Nyquist, where a stopband tone's own bin can fold, a sine has one column,
        /// and the bin is the plain sum a DFT gives there.
        inline double bin_amplitude(const std::vector<double>& window, std::size_t b) {
            const std::size_t n = window.size();
            if (b == 0 || 2 * b == n) {
                double sum = 0.0;
                for (std::size_t k = 0; k < n; ++k) {
                    sum += b != 0 && k % 2 == 1 ? -window[k] : window[k];
                }
                return 2.0 * std::fabs(sum) / static_cast<double>(n);
            }
            const an::tone_fit fit = an::fit_tone_fixed(an::view<double>{window.data(), window.size()},
                                                        static_cast<double>(b) / static_cast<double>(n));
            return std::hypot(fit.a, fit.b);
        }

        /// A tone of amplitude 1/2 at input frequency bin f_out / n through the chain from rest.
        template <typename V>
        tone_result measure_tone(any_chain<V>& c, const std::vector<std::size_t>& rates, std::size_t n, std::size_t bin,
                                 std::size_t skip, std::size_t pass_bin, bool everywhere) {
            const double f_in  = static_cast<double>(rates.front());
            const double f_out = static_cast<double>(rates.back());
            c.reset();
            const std::size_t n_in = c.frames_needed(skip + n);
            const double      w    = 2.0 * q::pi * static_cast<double>(bin) * f_out / static_cast<double>(n) / f_in;
            std::vector<V>    x(n_in);
            for (std::size_t i = 0; i < n_in; ++i) {
                x[i] = static_cast<V>(0.5 * std::sin(w * static_cast<double>(i)));
            }
            std::vector<V>    y;
            const std::size_t made = c.process(x, y);
            EXPECT_GE(made, skip + n);
            if (made < skip + n) {
                return {0.0, 0.0, 0.0};
            }
            std::vector<double> window(n);
            for (std::size_t k = 0; k < n; ++k) {
                window[k] = static_cast<double>(y[skip + k]);
            }
            const std::size_t           own       = fold_bin(bin, n);
            const std::set<std::size_t> bins      = product_bins(rates, n, bin);
            const auto                  amplitude = [&window](std::size_t b) { return bin_amplitude(window, b); };
            double                      worst     = 0.0;
            double                      image     = 0.0;
            for (const std::size_t b : bins) {
                if (b != own && b != 0 && (everywhere || b <= pass_bin)) {
                    const double a = amplitude(b);
                    image          = std::max(image, a);
                    worst          = b <= pass_bin ? std::max(worst, a) : worst;
                }
            }
            const double gain = amplitude(own) / 0.5;
            return {20.0 * std::log10(std::max(worst / 0.5, 1e-300)), 20.0 * std::log10(std::max(image / 0.5, 1e-300)),
                    20.0 * std::log10(std::max(gain, 1e-300))};
        }

        /// What one row measured at one profile.
        struct row_measurement {
            double      worst_spur_db   = -400.0; ///< the largest image or alias in the passband
            double      worst_image_db  = -400.0; ///< the largest image of a passband tone, anywhere
            double      worst_ripple_db = 0.0;    ///< the largest |gain| over the passband tones
            std::size_t tones           = 0;      ///< the tones it took
        };

        /// One row at one profile: seven tones over the passband, and up to five from the chain's
        /// stop edge to the input's Nyquist, where the input can hold any.
        template <typename V, typename Profile, typename Row>
        row_measurement measure_row(const Row& r, any_chain<V>& c) {
            const std::vector<std::size_t> rates = rates_of(r, std::is_same<Profile, catenae::transparent>::value);
            const double                   r_min = static_cast<double>(std::min(r.src_hz, r.dst_hz));
            const double                   f_pass =
                r_min * static_cast<double>(Profile::passband.up) / static_cast<double>(Profile::passband.down);
            const double          f_stop   = r_min - f_pass;
            const std::size_t     n        = analysis_length(rates, 8192);
            const std::size_t     skip     = static_cast<std::size_t>(2.0 * c.latency()) + 64;
            const double          bin_hz   = static_cast<double>(r.dst_hz) / static_cast<double>(n);
            const std::size_t     pass_bin = static_cast<std::size_t>(f_pass / bin_hz);
            std::set<std::size_t> bins;
            for (const double frac : {0.1, 0.3, 0.5, 0.7, 0.85, 0.95, 0.99}) {
                const std::size_t b = static_cast<std::size_t>(frac * f_pass / bin_hz);
                if (b >= 1) {
                    bins.insert(b);
                }
            }
            row_measurement got;
            for (const std::size_t b : bins) {
                const tone_result t = measure_tone(c, rates, n, b, skip, pass_bin, true);
                got.worst_spur_db   = std::max(got.worst_spur_db, t.worst_spur_db);
                got.worst_image_db  = std::max(got.worst_image_db, t.worst_image_db);
                got.worst_ripple_db = std::max(got.worst_ripple_db, std::fabs(t.gain_db));
                ++got.tones;
            }
            const double nyquist_in = static_cast<double>(r.src_hz) / 2.0;
            if (f_stop < nyquist_in) {
                std::set<std::size_t> stop_bins;
                for (const double f : {f_stop * 1.001, f_stop * 1.05, f_stop + 0.25 * (nyquist_in - f_stop),
                                       f_stop + 0.5 * (nyquist_in - f_stop), nyquist_in * 0.98}) {
                    if (f > f_stop && f < nyquist_in) {
                        stop_bins.insert(static_cast<std::size_t>(std::ceil(f / bin_hz)));
                    }
                }
                for (const std::size_t b : stop_bins) {
                    const tone_result t = measure_tone(c, rates, n, b, skip, pass_bin, false);
                    // A stopband tone must not reach the passband: its own folded bin is a product
                    // when it lands there.
                    got.worst_spur_db = std::max(got.worst_spur_db, t.worst_spur_db);
                    if (b % n <= pass_bin || n - b % n <= pass_bin) {
                        got.worst_spur_db = std::max(got.worst_spur_db, t.gain_db);
                    }
                    ++got.tones;
                }
            }
            return got;
        }

        /// Every row at a profile, in a format. The promise: every image and alias in the passband
        /// at or below the profile's -A; the passband within the sum of the stages' ripples,
        /// 0.01 dB a 70 dB stage and 0.0001 dB a transparent one (SampleRateTap's bounds: its
        /// designs' ripple candidates, PLAN.md 2.3 there). Beyond SampleRateTap's battery, a
        /// passband tone's images are read wherever they land, above f_pass too: each lies in some
        /// stage's stopband, so each is at or below -A as well (an interpolator's images all land
        /// above f_pass, where SampleRateTap's battery reads nothing).
        template <typename S, typename Profile>
        void every_row_meets() {
            using v                = catenae::storage_t<S>;
            const auto        make = factories<S, Profile>();
            const bool        t120 = std::is_same<Profile, catenae::transparent>::value;
            const double      a_db = static_cast<double>(Profile::attenuation_db);
            row_measurement   worst;
            const char* const name = q::profile_names[q::profile_index<Profile>()];
            for (std::size_t i = 0; i < row_count; ++i) {
                const m::row&                       r      = m::rows[i];
                const std::unique_ptr<any_chain<v>> c      = make[i]();
                const row_measurement               got    = measure_row<v, Profile>(r, *c);
                const std::size_t                   stages = t120 ? r.tier120_stages : r.tier70_stages;
                const double                        delta  = static_cast<double>(stages) * (t120 ? 0.0001 : 0.01);
                EXPECT_LE(got.worst_spur_db, -a_db)
                    << r.src_hz << " -> " << r.dst_hz << " at " << name << ": worst spur";
                EXPECT_LE(got.worst_ripple_db, delta) << r.src_hz << " -> " << r.dst_hz << " at " << name << ": ripple";
                EXPECT_LE(got.worst_image_db, -a_db)
                    << r.src_hz << " -> " << r.dst_hz << " at " << name << ": worst image";
                worst.worst_spur_db   = std::max(worst.worst_spur_db, got.worst_spur_db);
                worst.worst_image_db  = std::max(worst.worst_image_db, got.worst_image_db);
                worst.worst_ripple_db = std::max(worst.worst_ripple_db, got.worst_ripple_db);
                worst.tones += got.tones;
            }
            std::printf("[ measured ] matrix at %s in %s: %u tones over %u rows, worst spur %.2f dB, worst image "
                        "%.2f dB, worst passband deviation %.5f dB\n",
                        name, sizeof(v) == 8 ? "double" : "float", q::printable(worst.tones), q::printable(row_count),
                        worst.worst_spur_db, worst.worst_image_db, worst.worst_ripple_db);
        }

        // ---- Streaming -----------------------------------------------------------------------

        /// One row's chain at the profile that selects its tier: the counts from a few positions,
        /// the impulse at the latency, and silence once the tail is flushed.
        template <typename Profile, typename Row>
        void row_streams(const Row& r, any_chain<double>& c) {
            const bool        t120 = std::is_same<Profile, catenae::transparent>::value;
            const std::size_t up   = catenae::reduce(catenae::ratio{r.dst_hz, r.src_hz}).up;
            const auto        what = [&] {
                return ::testing::Message()
                       << r.src_hz << " -> " << r.dst_hz << " at the " << (t120 ? 120 : 70) << " dB tier";
            };
            const std::size_t   probe = 2 * up + 3;
            std::vector<double> x(c.frames_needed(probe) + 8, 0.25);
            std::vector<double> y;
            for (std::size_t pos = 0; pos < 3; ++pos) {
                for (std::size_t n = 0; n <= 5; ++n) {
                    const std::unique_ptr<any_chain<double>> twin = c.clone();
                    const std::vector<double> head(x.begin(), x.begin() + static_cast<std::ptrdiff_t>(n));
                    const std::size_t         want = c.outputs_for(n);
                    EXPECT_EQ(twin->process(head, y), want) << what() << ", position " << pos << ", " << n << " frames";
                }
                for (std::size_t k = 1; k <= probe; k += up) {
                    const std::size_t n = c.frames_needed(k);
                    EXPECT_GE(c.outputs_for(n), k) << what() << ", " << k << " outputs";
                    EXPECT_LT(c.outputs_for(n - 1), k) << what() << ", " << k << " outputs";
                }
                static_cast<void>(c.process(std::vector<double>(1, 0.25), y));
            }
            c.reset();
            const double latency = c.latency();
            // The one made first and the zeros appended: written into a block of a computed length,
            // GCC on arm64 warns that the block may be null.
            std::vector<double> impulse(1, 1.0);
            impulse.resize(c.frames_needed(static_cast<std::size_t>(2.0 * latency) + 16), 0.0);
            static_cast<void>(c.process(impulse, y));
            std::size_t peak = 0;
            for (std::size_t n = 1; n < y.size(); ++n) {
                if (std::fabs(y[n]) > std::fabs(y[peak])) {
                    peak = n;
                }
            }
            EXPECT_LE(std::fabs(static_cast<double>(peak) - latency), 0.5 + 1e-9)
                << what() << ": the peak is at " << peak;
            // Flushed, the chain is at rest: zeros in, zeros out.
            c.reset();
            static_cast<void>(c.process(x, y));
            const std::size_t tail = c.flush_outputs();
            EXPECT_GT(tail, 0u) << what() << ": a flush writes its tail";
            EXPECT_EQ(c.flush(y), tail) << what() << ": a flush writes the count stated for it";
            const std::vector<double> zeros(c.frames_needed(8) + 8, 0.0);
            static_cast<void>(c.process(zeros, y));
            for (const double v : y) {
                ASSERT_EQ(v, 0.0) << what() << ": after its flush";
            }
        }

        /// Every row's chain at the tier a profile selects: it counts exactly, peaks within half
        /// a frame of the row's latency, and is silent once flushed.
        template <typename Profile>
        void every_row_streams() {
            const auto make = factories<double, Profile>();
            for (std::size_t i = 0; i < row_count; ++i) {
                row_streams<Profile>(m::rows[i], *make[i]());
            }
        }

    } // namespace rational_matrix_quality

} // namespace catenae_test

#endif // !defined(CATENAE_TEST_EMULATED)

#endif // CATENAE_TESTS_TEST_RATIONAL_MATRIX_QUALITY_H
