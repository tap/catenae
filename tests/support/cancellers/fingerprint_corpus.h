/// @file fingerprint_corpus.h
/// @brief The cancellers' fingerprint corpus: MuTap's harness's far end and microphone, and the
/// scenes catenae adds to it, hop by hop from integer state.
//
// Copyright 2026 Timothy Place
//
// Carried from MuTap's tests/fingerprint_harness.cpp at c6ce7a7 (NOTICE.md): xorshift32 to a
// 24-bit uniform value, the far end a noise under a slow triangular sweep, the microphone a
// three-tap echo of it with a near end every third stretch of 40 hops from hop 40 and a small
// floor, each rounded once to float, and FNV-1a-64 over the raw bytes of what a canceller writes.
// MuTap's own `fd_kalman` line is this corpus whole; its `postfilter` line is the pair a converged
// canceller would hand a suppressor, the residual the microphone less 95 % of the echo and the
// estimate the echo itself, each rounded once to float. Two scenes reach what that line does not: in
// `narrowband` the far end is a sine of 16 frames' period, from a table of floats, in hops 100
// to 349, so the narrowband guard trips and holds; and a scene at another hop runs the same
// stream in hops of 128, where MuTap's preset turns the novelty discount and the decay prior on.
// docs/sketches/cancellers/oracle/scenes.sh prints each scene's line through MuTap's own classes,
// and the battery holds catenae's canceller to it. Plain C++17 over the standard library, so the
// oracle's program includes it too.

#ifndef CATENAE_TESTS_SUPPORT_CANCELLERS_FINGERPRINT_CORPUS_H
#define CATENAE_TESTS_SUPPORT_CANCELLERS_FINGERPRINT_CORPUS_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace catenae_test {

    namespace cancellers {

        /// The corpus's hop, frames: MuTap's certified geometry, 256 at 48 kHz.
        inline constexpr std::size_t corpus_hop = 256;

        /// The corpus's length in hops (about 2.1 s at 48 kHz).
        inline constexpr std::size_t corpus_hops = 400;

        /// xorshift32 to a uniform value in [-1, 1), a 24-bit integer times a power of two, so
        /// float holds it exactly.
        class xorshift32 {
          public:
            explicit xorshift32(std::uint32_t seed) noexcept
            : m_s(seed) {}

            double next() noexcept {
                m_s ^= m_s << 13u;
                m_s ^= m_s >> 17u;
                m_s ^= m_s << 5u;
                const auto q = static_cast<std::int32_t>(m_s >> 8u) - 8388608;
                return static_cast<double>(q) * (1.0 / 8388608.0);
            }

          private:
            std::uint32_t m_s;
        };


        /// FNV-1a-64 over raw sample bytes: a unit in the last place of any sample moves it.
        class fingerprint {
          public:
            template <typename T>
            void mix(const T* v, std::size_t n) noexcept {
                unsigned char bytes[sizeof(T)];
                for (std::size_t i = 0; i < n; ++i) {
                    std::memcpy(bytes, &v[i], sizeof(T));
                    for (const unsigned char b : bytes) {
                        m_h = (m_h ^ b) * 1099511628211ULL;
                    }
                }
            }

            std::uint64_t value() const noexcept {
                return m_h;
            }

          private:
            std::uint64_t m_h = 1469598103934665603ULL;
        };


        /// Which scene the corpus plays.
        enum class scene {
            corpus,     ///< MuTap's corpus as it is
            narrowband, ///< its far end a sine of 16 frames' period in hops 100 to 349
        };


        /// One sine period of 16 frames, sin(2 pi k / 16) to float, written out so that no
        /// target's maths library moves it.
        inline constexpr std::array<float, 16> sine16 = {
            0.0f, 0.38268343f,  0.70710678f,  0.92387953f,  1.0f,  0.92387953f,  0.70710678f,  0.38268343f,
            0.0f, -0.38268343f, -0.70710678f, -0.92387953f, -1.0f, -0.92387953f, -0.70710678f, -0.38268343f};


        /// The corpus, a hop of `corpus_hop` frames at a time, from fixed integer state.
        template <typename Sample>
        class corpus_source {
          public:
            explicit corpus_source(scene which = scene::corpus) noexcept
            : m_scene(which) {}

            /// Hop `blk` of the scene into x() and y().
            void generate(std::size_t blk) noexcept {
                const std::size_t p    = blk % 200;
                const double      tri  = static_cast<double>(p < 100 ? p : 200 - p) * 0.01;
                const double      amp  = 0.05 + 0.1 * tri;
                const bool        dt   = (blk / 40) % 3 == 1;
                const bool        tone = m_scene == scene::narrowband && blk >= 100 && blk < 350;
                for (std::size_t i = 0; i < corpus_hop; ++i) {
                    double far = amp * m_far.next();
                    if (tone) {
                        far = 0.1 * static_cast<double>(sine16[(blk * corpus_hop + i) % 16]);
                    }
                    for (std::size_t k = k_history - 1; k > 0; --k) { // newest at index 0
                        m_history[k] = m_history[k - 1];
                    }
                    m_history[0]      = far;
                    const double echo = 0.25 * m_history[corpus_hop / 2] - 0.12 * m_history[corpus_hop]
                                        + 0.06 * m_history[3 * corpus_hop / 2];
                    double near = 0.0;
                    if (dt) {
                        m_colored = 0.9 * m_colored + 0.1 * m_near.next();
                        near      = 0.6 * m_colored + 0.03 * m_near.next();
                    }
                    const double floor = 0.001 * m_floor.next();
                    m_x[i]             = static_cast<Sample>(static_cast<float>(far));
                    m_y[i]             = static_cast<Sample>(static_cast<float>(echo + near + floor));
                    m_e[i]             = static_cast<Sample>(static_cast<float>(0.05 * echo + near + floor));
                    m_yhat[i]          = static_cast<Sample>(static_cast<float>(echo));
                }
            }

            /// The far end of the hop.
            const Sample* x() const noexcept {
                return m_x.data();
            }

            /// The microphone of the hop.
            const Sample* y() const noexcept {
                return m_y.data();
            }

            /// A converged canceller's residual of the hop: the microphone less 95 % of its echo.
            const Sample* e() const noexcept {
                return m_e.data();
            }

            /// That canceller's estimate of the hop: the echo itself.
            const Sample* yhat() const noexcept {
                return m_yhat.data();
            }

          private:
            static constexpr std::size_t k_history = 3 * corpus_hop / 2 + 1;

            scene                          m_scene;
            xorshift32                     m_far{0x12345u};
            xorshift32                     m_near{0x9E3779B9u};
            xorshift32                     m_floor{0x2545F491u};
            std::array<double, k_history>  m_history{};
            double                         m_colored = 0.0;
            std::array<Sample, corpus_hop> m_x{};
            std::array<Sample, corpus_hop> m_y{};
            std::array<Sample, corpus_hop> m_e{};
            std::array<Sample, corpus_hop> m_yhat{};
        };

    } // namespace cancellers

} // namespace catenae_test

#endif // CATENAE_TESTS_SUPPORT_CANCELLERS_FINGERPRINT_CORPUS_H
