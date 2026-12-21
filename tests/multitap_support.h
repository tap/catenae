/// @file multitap_support.h
/// @brief What the multitap's two batteries share: noise, a runner that holds a stage, its state and
/// its line, a design from its times, a read with no ring, and one tap's glide beside another's.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_TESTS_MULTITAP_SUPPORT_H
#define CATENAE_TESTS_MULTITAP_SUPPORT_H

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/multitap.h"

namespace multitap_support {

    using catenae::delay_read;
    using catenae::multitap;
    using catenae::multitap_design;
    using catenae::tap_time;

    /// Values on [-0.5, 0.5) from a linear congruential sequence of `seed`, one at a time, so a test
    /// that runs long holds none of them.
    template <typename S>
    struct noise_source {
        std::uint32_t seed = 12345u;

        S next() {
            seed = (seed * 1664525u) + 1013904223u;
            return static_cast<S>(((static_cast<double>(seed >> 8) * (1.0 / 8388608.0)) - 1.0) * 0.5);
        }
    };


    /// `n` values of `noise_source`, from `seed`.
    template <typename S>
    std::vector<S> noise(std::size_t n, std::uint32_t seed = 12345u) {
        noise_source<S> source{seed};
        std::vector<S>  v(n);
        for (S& x : v) {
            x = source.next();
        }
        return v;
    }

    /// Whether two values are the same bits, two NaNs counted the same: two orders may spell one
    /// with different bits.
    template <typename S>
    bool same(S a, S b) {
        return std::memcmp(&a, &b, sizeof(S)) == 0 || (std::isnan(a) && std::isnan(b));
    }

    /// The design of `times` at `longest` and `glide`; the battery asks only for designs that can be
    /// made.
    template <typename S, std::size_t Taps, delay_read Read>
    multitap_design<S, Taps, Read> design(const std::array<tap_time<S>, Taps>& times, std::uint32_t longest,
                                          std::uint32_t glide) {
        const auto d = multitap_design<S, Taps, Read>::from_spec({times, longest, glide});
        EXPECT_TRUE(d.has_value());
        return *d;
    }

    /// A stage, its state on the heap and its line, reset at construction over exactly its backing.
    template <typename Stage>
    struct runner {
        using value = typename Stage::backing_value;

        Stage                                  stage;
        std::unique_ptr<typename Stage::state> st = std::make_unique<typename Stage::state>();
        std::vector<value>                     line;

        explicit runner(const Stage& s)
        : stage(s)
        , line(s.backing_size(), value{99}) {
            reset();
        }

        void reset() {
            stage.reset(*st, catenae::span<value>(line.data(), line.size()));
        }

        /// `frames` frames of `in` to `out`, in one call.
        void run(const value* in, value* out, std::size_t frames) {
            constexpr std::size_t ch  = Stage::input_port::channels;
            constexpr std::size_t och = Stage::output_port::channels;
            catenae::no_workspace ws{};
            const std::size_t     got = stage.run(*st, ws, catenae::span<const value>(in, frames * ch),
                                                  catenae::span<value>(out, frames * och));
            EXPECT_EQ(got, frames);
        }

        /// Tap `t`'s read point, in frames.
        long double position(std::size_t t) const {
            return static_cast<long double>(st->taps[t].position) / 4294967296.0L;
        }
    };

    /// What a tap reads at `whole` frames and `fraction` from frame `n` of channel `c` of `in`, of
    /// `ch` channels, with no ring: the input before its first frame is 0. Its weights and sum in the
    /// stage's own order.
    template <typename S, delay_read Read>
    S read_without_ring(const std::vector<S>& in, std::size_t ch, std::size_t c, long n, std::uint32_t whole,
                        S fraction) {
        const auto r      = catenae::delay_weights<S, Read>(whole, fraction);
        const long oldest = n - static_cast<long>(whole) - static_cast<long>(catenae::delay_read_before<Read>);
        const auto x      = [&](long k) { return k < 0 ? S{0} : in[(static_cast<std::size_t>(k) * ch) + c]; };
        if constexpr (catenae::delay_read_points<Read> == 1u) {
            return x(oldest);
        }
        else {
            S y = S{0};
            for (std::size_t j = 0; j < catenae::delay_read_points<Read>; ++j) {
                y += r.weights[j] * x(oldest + static_cast<long>(j));
            }
            return y;
        }
    }

    /// What `own_glide` measures: when each tap rests after its change, and tap 0's values.
    struct glided {
        std::size_t   rest0 = 0; ///< frames from tap 0's change to its rest
        std::size_t   rest1 = 0; ///< frames from tap 1's change to its rest, or 0 where it has none
        std::uint64_t tap0  = 0; ///< tap 0's output, its values' bits by FNV-1a 64: no target holds them all
    };

    /// Two Hermite taps at 9,000 and 4,000 frames and 0.37; at frame 10,000 tap 0 glides to 1,000 at
    /// a `glide_frames` of 480 and, where `change`, 72 frames in tap 1 to 6,000 at `second`, a frame
    /// a call over 300,000 frames of noise.
    template <typename S>
    glided own_glide(bool change, std::uint32_t second) {
        using stage_type = multitap<S, 1, 2>;
        const S    f     = static_cast<S>(0.37);
        const auto make  = [&](std::uint32_t t0, std::uint32_t t1, std::uint32_t g) {
            return design<S, 2, delay_read::hermite>({{{t0, f}, {t1, f}}}, 9600, g);
        };
        runner<stage_type> r(stage_type(make(9000, 4000, 480)));
        const std::size_t  frames = 300000;
        noise_source<S>    source;
        S                  out[2] = {S{0}, S{0}};
        glided             g;
        g.tap0 = 14695981039346656037u;
        for (std::size_t n = 0; n < frames; ++n) {
            if (n == 10000u) {
                r.stage.set_design(make(1000, 4000, 480));
            }
            if (change && n == 10072u) {
                r.stage.set_design(make(1000, 6000, second));
            }
            const S x = source.next();
            r.run(&x, out, 1);
            unsigned char bytes[sizeof(S)];
            std::memcpy(bytes, &out[0], sizeof(S));
            for (const unsigned char b : bytes) {
                g.tap0 = (g.tap0 ^ b) * 1099511628211u;
            }
            if (g.rest0 == 0 && n >= 10000u && r.st->taps[0].gliding == 0u) {
                g.rest0 = n + 1 - 10000u;
            }
            if (change && g.rest1 == 0 && n >= 10072u && r.st->taps[1].gliding == 0u) {
                g.rest1 = n + 1 - 10072u;
            }
        }
        return g;
    }

} // namespace multitap_support

#endif // CATENAE_TESTS_MULTITAP_SUPPORT_H
