/// @file feedback_delay_fixed_support.h
/// @brief The feedback delay in q15, q31 and Q4.27 written again from its requirements, over the
/// whole input and no ring, with 128-bit arithmetic of its own: the reference its fixed-point
/// battery and the DC blocker's hold the stage to, bit for bit.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_TESTS_FEEDBACK_DELAY_FIXED_SUPPORT_H
#define CATENAE_TESTS_FEEDBACK_DELAY_FIXED_SUPPORT_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <type_traits>
#include <vector>

#include "catenae/feedback_delay.h"

namespace feedback_delay_fixed_support {

    // ---- 128-bit arithmetic in two words, on every compiler ----

    /// A signed 128-bit value in two's complement.
    struct wide {
        std::uint64_t hi;
        std::uint64_t lo;
    };

    inline wide from(std::int64_t v) {
        return {v < 0 ? ~std::uint64_t{0} : 0u, static_cast<std::uint64_t>(v)};
    }

    inline wide add(wide a, wide b) {
        const std::uint64_t lo = a.lo + b.lo;
        return {a.hi + b.hi + (lo < a.lo ? 1u : 0u), lo};
    }

    inline wide negate(wide a) {
        return add({~a.hi, ~a.lo}, from(1));
    }

    inline bool negative(wide a) {
        return (a.hi >> 63u) != 0u;
    }

    inline std::uint64_t magnitude(std::int64_t v) {
        return v < 0 ? ~static_cast<std::uint64_t>(v) + 1u : static_cast<std::uint64_t>(v);
    }

    /// a b exactly, for any two signed 64-bit values.
    inline wide mul(std::int64_t a, std::int64_t b) {
        const std::uint64_t x = magnitude(a), y = magnitude(b);
        const std::uint64_t x0 = x & 0xffffffffu, x1 = x >> 32u, y0 = y & 0xffffffffu, y1 = y >> 32u;
        const std::uint64_t p00 = x0 * y0, p01 = x0 * y1, p10 = x1 * y0, p11 = x1 * y1;
        const std::uint64_t mid = (p00 >> 32u) + (p01 & 0xffffffffu) + (p10 & 0xffffffffu);
        const wide          p = {p11 + (p01 >> 32u) + (p10 >> 32u) + (mid >> 32u), (mid << 32u) | (p00 & 0xffffffffu)};
        return (a < 0) != (b < 0) ? negate(p) : p;
    }

    /// floor(a / 2^s), s from 1 to 63.
    inline wide floor_shift(wide a, unsigned s) {
        const std::uint64_t fill = negative(a) ? ~std::uint64_t{0} << (64u - s) : 0u;
        return {(a.hi >> s) | fill, (a.lo >> s) | (a.hi << (64u - s))};
    }

    /// a / 2^s rounded half up, s from 1 to 63, as a 64-bit value it must fit.
    inline std::int64_t half_up(wide a, unsigned s) {
        const wide r = floor_shift(add(a, from(static_cast<std::int64_t>(std::uint64_t{1} << (s - 1u)))), s);
        return static_cast<std::int64_t>(r.lo);
    }

    /// a / 2^s rounded toward zero, s from 1 to 63.
    inline std::int64_t toward_zero(wide a, unsigned s) {
        if (negative(a)) {
            return -static_cast<std::int64_t>(floor_shift(negate(a), s).lo);
        }
        return static_cast<std::int64_t>(floor_shift(a, s).lo);
    }

    // ---- The formats ----

    /// A format's word, its range and the DC blocker's joint: q15's Q2.29 from 14 bits up, q31's
    /// and Q4.27's 64-bit joint from 29.
    template <typename S>
    struct format {
        using word                        = catenae::storage_t<S>;
        static constexpr unsigned k_joint = std::is_same<word, std::int16_t>::value ? 14u : 29u;

        static word saturated(std::int64_t v) {
            const std::int64_t lo = std::numeric_limits<word>::min(), hi = std::numeric_limits<word>::max();
            return static_cast<word>(v < lo ? lo : (v > hi ? hi : v));
        }
    };

    constexpr std::int64_t k_one = std::int64_t{1} << 30; ///< 1 in Q1.30

    // ---- The reads' weights, oldest frame first, Q1.30, summing to 2^30 (CAT-DELAY-LINE-025) ----

    inline std::vector<std::int64_t> weights(catenae::delay_read read, std::uint32_t q) {
        if (read == catenae::delay_read::truncated) {
            return {k_one};
        }
        if (read == catenae::delay_read::linear) {
            const std::int64_t w0 = (std::int64_t{q} + 2) / 4; // q / 4 half up: q is not negative
            return {w0, k_one - w0};
        }
        const std::int64_t  one = std::int64_t{1} << 32;
        const std::uint64_t u   = q;
        const std::int64_t  f1  = static_cast<std::int64_t>(u);
        const auto          f2  = static_cast<std::int64_t>(((u * u) + (std::uint64_t{1} << 31u)) >> 32u); // below 2^64
        const auto          f3 =
            static_cast<std::int64_t>((static_cast<std::uint64_t>(f2) * u + (std::uint64_t{1} << 31u)) >> 32u);
        const std::int64_t        two[4] = {-f2 + f3, f1 + (4 * f2) - (3 * f3), (2 * one) - (5 * f2) + (3 * f3),
                                            -f1 + (2 * f2) - f3};
        std::vector<std::int64_t> w(4);
        std::int64_t              sum  = 0;
        std::size_t               most = 0;
        for (std::size_t j = 0; j < 4; ++j) {
            // (t + 4) / 8 rounded down, t of either sign.
            const std::int64_t t = two[j] + 4;
            w[j]                 = t >= 0 ? t / 8 : -((-t + 7) / 8);
            sum += w[j];
            const auto size = [](std::int64_t v) { return v < 0 ? -v : v; };
            if (size(w[j]) > size(w[most])) {
                most = j;
            }
        }
        w[most] += k_one - sum;
        return w;
    }

    // ---- The DC blocker: one section of the fixed biquad kernel (CAT-DC-BLOCKER-006) ----

    template <typename S>
    struct dc_model {
        static constexpr std::int64_t k_b0 = 1073204953; ///< (1 + R)/2 in Q2.30
        static constexpr std::int64_t k_r  = 1072668082; ///< R in Q2.30
        std::int64_t                  v1   = 0;
        std::int64_t                  y1   = 0;

        catenae::storage_t<S> run(catenae::storage_t<S> x) {
            const unsigned     g = format<S>::k_joint;
            const std::int64_t v = std::int64_t{x} * (std::int64_t{1} << g);
            const wide         s = add(mul(k_b0, v - v1), mul(k_r, y1));
            const std::int64_t y = toward_zero(s, 30u);
            v1                   = v;
            y1                   = y;
            return format<S>::saturated(half_up(from(y), g));
        }
    };

    // ---- The mix's gain in Q1.30 (CAT-FEEDBACK-DELAY-029) ----

    inline std::int64_t mix_gain(std::int64_t x) {
        const auto&        r = catenae::detail::k_mix_quotient_q31;
        const std::int64_t u = half_up(mul(x, x), 30u);
        std::int64_t       q = r[4];
        for (std::size_t k = 4; k-- > 0;) {
            q = r[k] + half_up(mul(q, u), 30u);
        }
        const std::int64_t t = k_one + half_up(mul(u, q), 31u);
        return half_up(mul(k_one - u, t), 30u);
    }

    // ---- The glide (CAT-FEEDBACK-DELAY-027 and 036) ----

    /// A glide's one word: a = mantissa 2^-shift, the speed's fraction 32 + sigma bits.
    struct glide_word {
        std::uint32_t mantissa; ///< 0 for a glide of 0
        int           shift;
        int           sigma;
    };

    /// The speed, of 32 + `from` bits of fraction, at 32 + `to`: the quotient toward zero where
    /// the scale narrows, the product held to 2^61 in magnitude where it widens.
    inline std::int64_t speed_at(std::int64_t v, int from, int to) {
        const std::int64_t most = std::int64_t{1} << 61u;
        if (to < from) {
            return v / (std::int64_t{1} << static_cast<unsigned>(from - to));
        }
        const wide product = mul(v, std::int64_t{1} << static_cast<unsigned>(to - from));
        const wide size    = negative(product) ? negate(product) : product;
        if (size.hi != 0u || size.lo > static_cast<std::uint64_t>(most)) {
            return negative(product) ? -most : most;
        }
        return static_cast<std::int64_t>(product.lo);
    }

    /// `x` held to int64.
    inline std::int64_t in_word(wide x) {
        constexpr std::int64_t least = std::numeric_limits<std::int64_t>::min();
        constexpr std::int64_t most  = std::numeric_limits<std::int64_t>::max();
        if (negative(x)) {
            return x.hi != ~std::uint64_t{0} || (x.lo >> 63u) == 0u ? least : static_cast<std::int64_t>(x.lo);
        }
        return x.hi != 0u || (x.lo >> 63u) != 0u ? most : static_cast<std::int64_t>(x.lo);
    }

    /// One step of a glide on the word `g` from where the read point is: P by v rounded away from zero and
    /// held to its word, then v' = v - a (2 v + a e), each product of a rounded half up, held to
    /// 2^61 in magnitude, e the error held to its word; the end where the error and the speed
    /// were both under 2^-20 frames. Where the glide does not end and v and v' are both 0, v' is
    /// one unit toward the time: down for a point past it, up for one short of it.
    inline void glide_step(std::int64_t& position, std::int64_t& speed, bool& gliding, std::int64_t goal,
                           const glide_word& g) {
        const std::int64_t  e     = in_word(add(from(position), negate(from(goal))));
        const std::int64_t  v     = speed;
        const int           sigma = g.sigma;
        const std::uint64_t mag   = magnitude(v);
        std::uint64_t       size  = 0;
        if (sigma >= 0) {
            const std::uint64_t unit = std::uint64_t{1} << static_cast<unsigned>(sigma);
            size                     = (mag / unit) + (mag % unit != 0u ? 1u : 0u);
        }
        else {
            const auto          bits = static_cast<unsigned>(-sigma);
            const std::uint64_t most = (std::uint64_t{1} << (63u - bits)) - 1u; // under 2^31 frames a frame
            size                     = (mag < most ? mag : most) * (std::uint64_t{1} << bits);
        }
        const wide moved     = {0u, size}; // a size is under 2^63
        position             = in_word(add(from(position), v < 0 ? negate(moved) : moved));
        const bool ended     = e < 4096 && e > -4096 && mag < (std::uint64_t{1} << static_cast<unsigned>(12 + sigma));
        const std::int64_t w = half_up(mul(g.mantissa, e), static_cast<unsigned>(g.shift - sigma));
        const std::int64_t most = std::int64_t{1} << 61u;
        const std::int64_t next = v - half_up(mul(g.mantissa, (2 * v) + w), static_cast<unsigned>(g.shift));
        speed                   = next > most ? most : (next < -most ? -most : next);
        if (ended) {
            position = goal;
            speed    = 0;
            gliding  = false;
        }
        else if (v == 0 && speed == 0) {
            speed = e > 0 ? -1 : 1; // toward the time: the point crawls there
        }
    }

    // ---- The stage ----

    /// What a design gives the model: its time, longest, glide word, feedback, mix and ramp.
    struct settings {
        std::uint32_t frames;
        std::uint32_t fraction; ///< 2^-32 frames; dropped by a truncated read
        std::uint32_t longest;
        std::uint32_t mantissa; ///< the glide's word, 0 for a glide of 0
        int           shift;
        int           sigma;
        std::int64_t  feedback; ///< Q1.30
        std::int64_t  mix;      ///< Q1.30
        std::uint32_t ramp;
    };

    /// The settings a stage's design holds.
    template <typename Design>
    settings settings_of(const Design& d) {
        const auto& g = d.glide();
        return {d.read().frames, d.read().fraction, d.longest_frames(), g.mantissa, g.shift, g.sigma,
                d.feedback(),    d.mix(),           d.ramp_frames()};
    }

    /// The feedback delay over `Ch` channels with the DC blocker in its loop, frame by frame over
    /// the whole history: each frame reads its time from what was written before it, the DC
    /// blocker runs over the read, the line takes the input plus the feedback times the blocker's
    /// output rounded toward zero and saturated, and the output is the input and the read mixed,
    /// rounded half up once and saturated. A new design takes effect at the next call.
    template <typename S, std::size_t Ch, catenae::delay_read Read>
    class model {
      public:
        using word = catenae::storage_t<S>;

        model(const settings& s, std::uint32_t least)
        : m_set(s)
        , m_least(least) {
            m_goal     = goal_of(s);
            m_position = m_goal;
            m_fb       = s.feedback;
            m_mix      = s.mix;
        }

        /// The next call's design.
        void set(const settings& s) {
            m_next     = s;
            m_has_next = true;
        }

        /// A call of `frames` frames; `time`, where given, is a control of Q23.8 a frame.
        std::vector<word> run(const std::vector<word>& in, const std::int32_t* time = nullptr) {
            take();
            const std::size_t frames = in.size() / Ch;
            std::vector<word> out(in.size());
            for (std::size_t f = 0; f < frames; ++f) {
                std::uint32_t whole = 0;
                std::uint32_t q     = 0;
                if (time != nullptr) {
                    const std::int64_t least = std::int64_t{m_least} * 256, most = std::int64_t{m_set.longest} * 256;
                    std::int64_t       t = time[f];
                    t                    = t < least ? least : (t > most ? most : t);
                    whole                = static_cast<std::uint32_t>(t / 256);
                    q                    = static_cast<std::uint32_t>(t % 256) << 24u;
                }
                else {
                    held(m_position, whole, q);
                }
                frame(in.data() + (f * Ch), out.data() + (f * Ch), whole, q);
                if (time == nullptr && m_gliding) {
                    step();
                }
            }
            return out;
        }

        /// The read point, Q32.32.
        std::int64_t position() const {
            return m_position;
        }

        /// The speed's word, its fraction 32 + the last design's sigma bits.
        std::int64_t speed() const {
            return m_speed;
        }

        bool gliding() const {
            return m_gliding;
        }

        /// One step of the glide alone, from a read point, a time and a speed the caller gives, for
        /// a test of the step: the state after it is `position()`, `speed()` and `gliding()`.
        void step_from(std::int64_t position, std::int64_t goal, std::int64_t speed) {
            m_position = position;
            m_goal     = goal;
            m_speed    = speed;
            m_gliding  = true;
            step();
        }

      private:
        static constexpr std::uint32_t k_span = Read == catenae::delay_read::truncated ? 0u
                                                : Read == catenae::delay_read::linear  ? 1u
                                                                                       : 2u;

        static std::int64_t goal_of(const settings& s) {
            const std::uint32_t q = Read == catenae::delay_read::truncated ? 0u : s.fraction;
            return static_cast<std::int64_t>((std::uint64_t{s.frames} << 32u) | q);
        }

        /// The read at a point, held to the least time and the longest, a held one at no fraction.
        void held(std::int64_t p, std::uint32_t& whole, std::uint32_t& q) const {
            const std::int64_t w = p >= 0 ? p / (std::int64_t{1} << 32) : -1 - ((-1 - p) / (std::int64_t{1} << 32));
            if (w < std::int64_t{m_least}) {
                whole = m_least;
                q     = 0u;
            }
            else if (w >= std::int64_t{m_set.longest}) {
                whole = m_set.longest;
                q     = 0u;
            }
            else {
                whole = static_cast<std::uint32_t>(w);
                q     = static_cast<std::uint32_t>(static_cast<std::uint64_t>(p) & 0xFFFFFFFFu);
            }
        }

        /// At the top of a call: the speed is taken to the new glide's scale, a new time glides (or
        /// jumps where the glide is 0), a new feedback or mix ramps from where each is.
        void take() {
            if (!m_has_next) {
                return;
            }
            m_has_next           = false;
            const settings& next = m_next;
            if (next.sigma != m_set.sigma) {
                m_speed = speed_at(m_speed, m_set.sigma, next.sigma);
            }
            const std::int64_t goal = goal_of(next);
            if (goal != m_goal) {
                m_goal    = goal;
                m_gliding = true;
            }
            if (next.mantissa == 0u && m_gliding) {
                m_position = m_goal;
                m_speed    = 0;
                m_gliding  = false;
            }
            if (next.feedback != m_set.feedback || next.mix != m_set.mix) {
                const std::int64_t fb_now = m_fb, mix_now = m_mix;
                m_fb_from  = fb_now;
                m_mix_from = mix_now;
                m_k        = 0;
                m_ramp     = next.ramp;
                if (m_ramp == 0u) {
                    m_fb  = next.feedback;
                    m_mix = next.mix;
                }
            }
            m_set = next;
        }

        /// floor(a / b) for b positive.
        static std::int64_t floor_div(std::int64_t a, std::int64_t b) {
            return a >= 0 ? a / b : -((-a + b - 1) / b);
        }

        void frame(const word* in, word* out, std::uint32_t whole, std::uint32_t q) {
            if (m_k < m_ramp) {
                m_k += 1u;
                const std::int64_t l = m_ramp;
                m_fb                 = m_fb_from + floor_div((m_set.feedback - m_fb_from) * m_k, l);
                m_mix                = m_mix_from + floor_div((m_set.mix - m_mix_from) * m_k, l);
            }
            else {
                m_fb  = m_set.feedback;
                m_mix = m_set.mix;
            }
            const std::int64_t dry = mix_gain(m_mix), wet = mix_gain(k_one - m_mix);
            const auto         w = weights(Read, q);
            const std::size_t  n = m_line.size() / Ch; // this frame's index
            for (std::size_t c = 0; c < Ch; ++c) {
                wide sum = from(0);
                for (std::size_t j = 0; j < w.size(); ++j) {
                    const std::int64_t at = static_cast<std::int64_t>(n) - static_cast<std::int64_t>(whole + k_span)
                                            + static_cast<std::int64_t>(j);
                    const std::int64_t x = at >= 0 ? m_line[(static_cast<std::size_t>(at) * Ch) + c] : 0;
                    sum                  = add(sum, mul(w[j], x));
                }
                const word         read   = format<S>::saturated(half_up(sum, 30u));
                const word         shaped = m_dc[c].run(read);
                const std::int64_t x      = in[c];
                m_line.push_back(format<S>::saturated(x + toward_zero(mul(m_fb, shaped), 30u)));
                out[c] = format<S>::saturated(half_up(add(mul(dry, x), mul(wet, read)), 30u));
            }
        }

        void step() {
            glide_step(m_position, m_speed, m_gliding, m_goal, {m_set.mantissa, m_set.shift, m_set.sigma});
        }

        settings                    m_set;
        settings                    m_next{};
        bool                        m_has_next = false;
        std::uint32_t               m_least;
        std::int64_t                m_goal     = 0;
        std::int64_t                m_position = 0;
        std::int64_t                m_speed    = 0;
        bool                        m_gliding  = false;
        std::int64_t                m_fb       = 0;
        std::int64_t                m_mix      = 0;
        std::int64_t                m_fb_from  = 0;
        std::int64_t                m_mix_from = 0;
        std::uint32_t               m_k        = 0;
        std::uint32_t               m_ramp     = 0;
        std::vector<word>           m_line;
        std::array<dc_model<S>, Ch> m_dc{};
    };

} // namespace feedback_delay_fixed_support

#endif // CATENAE_TESTS_FEEDBACK_DELAY_FIXED_SUPPORT_H
