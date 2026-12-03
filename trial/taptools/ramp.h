/// @file ramp.h
/// @brief TapTools' parameter ramp as a plain state: a value that moves to a target linearly
/// over a set number of frames (the house pattern of its kernels, e.g. svf.h's `ramp`).
// Copyright 2026 Timothy Place and the catenae contributors
//
// In TapTools a setter calls ramp_to() on the kernel, which holds target and current together.
// Here the target is the configuration's and the ramp is the state's (D34), so a stage's run
// compares the two before its first frame and starts a ramp where they differ: a change takes
// effect at the next call (D44), which is where a host calls a setter anyway.
#ifndef CATENAE_TRIAL_TAPTOOLS_RAMP_H
#define CATENAE_TRIAL_TAPTOOLS_RAMP_H

#include <cstdint>

namespace catenae_trial {

    /// One parameter's ramp. All zero is a ramp at 0 that is not moving.
    template <typename S>
    struct ramp {
        S            current;   ///< the value this frame
        S            target;    ///< where it is going
        S            inc;       ///< what a frame adds
        std::int32_t remaining; ///< frames until it arrives
    };

    /// Whether two values are equal, as TapTools' `==` finds them, written without it: the
    /// warning sets refuse `==` on a floating value (-Wfloat-equal).
    template <typename S>
    constexpr bool same(S a, S b) noexcept {
        return !(a < b) && !(a > b);
    }

    /// The ramp at `value`, not moving.
    template <typename S>
    constexpr void ramp_snap(ramp<S>& r, S value) noexcept {
        r.current   = value;
        r.target    = value;
        r.inc       = S{0};
        r.remaining = 0;
    }

    /// Toward `target` over `frames` frames: TapTools' ramp_to, its arithmetic unchanged.
    template <typename S>
    constexpr void ramp_to(ramp<S>& r, S target, std::int32_t frames) noexcept {
        if (frames < 1 || same(target, r.current)) {
            ramp_snap(r, target);
        }
        else {
            r.target    = target;
            r.inc       = (target - r.current) / static_cast<S>(frames);
            r.remaining = frames;
        }
    }

    /// One frame on; returns whether the value moved.
    template <typename S>
    constexpr bool ramp_tick(ramp<S>& r) noexcept {
        if (r.remaining <= 0) {
            return false;
        }
        r.current += r.inc;
        if (--r.remaining == 0) {
            r.current = r.target;
        }
        return true;
    }

    /// TapTools' flush of a value too small to matter (its anti_denormal idiom).
    template <typename S>
    constexpr S flush_small(S x) noexcept {
        return (x < S(1e-15) && x > S(-1e-15)) ? S{0} : x;
    }

    /// `value` held within [low, high].
    template <typename T>
    constexpr T held(T value, T low, T high) noexcept {
        return value < low ? low : (value > high ? high : value);
    }

    /// `ms` at `rate` as a count of frames, truncated as TapTools truncates it.
    constexpr std::int32_t frames_of(double ms, double rate) noexcept {
        const double frames = ms * 0.001 * rate;
        return frames >= 2147483647.0 ? 2147483647 : (frames > 0.0 ? static_cast<std::int32_t>(frames) : 0);
    }

} // namespace catenae_trial

#endif // CATENAE_TRIAL_TAPTOOLS_RAMP_H
