/// @file async_servo.cpp
/// @brief The asynchronous converter's servo update, in float (catenae/async_servo.h).
// Copyright 2026 Timothy Place and the catenae contributors
//
// SampleRateTap's pi_servo::update at 4496888 (NOTICE.md): the smoothers, the three stages with
// their holds and hand-offs, the anti-windup clamp, in its order. Changed: float throughout, each
// smoother's alpha 1 - pole^n from a per-frame pole raised by squaring where SampleRateTap calls
// exp in double; the promotions judged on the quiet cascade's error; the estimate a stage hands
// on the plain mean over its hold, where SampleRateTap's is an average with a fifth of the hold's
// time constant; the demotions' threshold widened by half a push in make().
#include "catenae/async_servo.h"

#include <cstdint>

namespace catenae {
    inline namespace CATENAE_ABI {
        namespace detail {

            namespace {

                /// pole^n by squaring: about 2 log2 n multiplies.
                float async_power(float pole, std::uint32_t n) noexcept {
                    float result = 1.0f;
                    while (n != 0u) {
                        if ((n & 1u) != 0u) {
                            result *= pole;
                        }
                        pole *= pole;
                        n >>= 1u;
                    }
                    return result;
                }

                float async_abs(float x) noexcept {
                    return x < 0.0f ? -x : x;
                }

                float async_clamp(float x, float limit) noexcept {
                    if (x > limit) {
                        return limit;
                    }
                    if (x < -limit) {
                        return -limit;
                    }
                    return x;
                }

                /// The error within the threshold for the stage's hold, its estimate averaged
                /// meanwhile: true when the hold is complete.
                bool async_hold(const async_servo& servo, async_servo_state& st, float error,
                                std::uint32_t frames) noexcept {
                    if (async_abs(error) >= servo.lock_threshold()) {
                        st.held = 0;
                        return false;
                    }
                    if (st.held == 0u) {
                        st.average_sum = 0.0f;
                    }
                    const std::uint32_t hold = servo.hold_frames(st.stage);
                    const std::uint32_t step = hold - st.held > frames ? frames : hold - st.held;
                    st.average_sum += st.estimate * static_cast<float>(step);
                    st.held += step;
                    st.average = st.average_sum / static_cast<float>(st.held);
                    if (st.held < hold) {
                        return false;
                    }
                    st.held = 0;
                    return true;
                }

                /// The stage's promotions and demotions, in SampleRateTap's order.
                void async_advance(const async_servo& servo, async_servo_state& st, float fast_error, float quiet_error,
                                   std::uint32_t frames) noexcept {
                    switch (st.stage) {
                    case async_stage::acquire:
                        if (async_hold(servo, st, quiet_error, frames)) {
                            st.stage    = async_stage::track;
                            st.integral = async_clamp(st.average, servo.limit());
                        }
                        break;
                    case async_stage::track:
                        if (async_abs(fast_error) > servo.unlock_threshold()) {
                            st.stage = async_stage::acquire;
                            st.held  = 0;
                        }
                        else if (async_hold(servo, st, quiet_error, frames)) {
                            st.stage    = async_stage::quiet;
                            st.integral = async_clamp(st.average, servo.limit());
                        }
                        break;
                    case async_stage::quiet:
                        if (async_abs(quiet_error) > servo.unlock_threshold()) {
                            st.stage = async_stage::track;
                            st.held  = 0;
                        }
                        break;
                    }
                }

            } // namespace

            void async_servo_seed(async_servo_state& st, float value) noexcept {
                st.fast     = value;
                st.quiet[0] = value;
                st.quiet[1] = value;
                st.quiet[2] = value;
            }

            void async_servo_restart(const async_servo& servo, async_servo_state& st, bool keep_estimate,
                                     float value) noexcept {
                if (!keep_estimate) {
                    st.integral = 0.0f;
                }
                st.integral    = async_clamp(st.integral, servo.limit());
                st.estimate    = st.integral;
                st.average     = st.integral;
                st.average_sum = 0.0f;
                async_servo_seed(st, value);
                st.stage = async_stage::acquire;
                st.held  = 0;
            }

            float async_servo_update(const async_servo& servo, async_servo_state& st, float target, float backlog,
                                     std::uint32_t frames) noexcept {
                const async_stage fast_stage =
                    st.stage == async_stage::acquire ? async_stage::acquire : async_stage::track;
                st.fast += (1.0f - async_power(servo.pole(fast_stage), frames)) * (backlog - st.fast);
                const float a = 1.0f - async_power(servo.pole(async_stage::quiet), frames);
                st.quiet[0] += a * (backlog - st.quiet[0]);
                st.quiet[1] += a * (st.quiet[0] - st.quiet[1]);
                st.quiet[2] += a * (st.quiet[1] - st.quiet[2]);
                const float fast_error  = st.fast - target;
                const float quiet_error = st.quiet[2] - target;
                async_advance(servo, st, fast_error, quiet_error, frames);
                const float error = st.stage == async_stage::quiet ? quiet_error : fast_error;
                const float limit = servo.limit();
                st.integral = async_clamp(st.integral + servo.ki(st.stage) * static_cast<float>(frames) * error, limit);
                st.estimate = async_clamp(servo.kp(st.stage) * error + st.integral, limit);
                return st.estimate;
            }

        } // namespace detail
    } // namespace CATENAE_ABI
} // namespace catenae
