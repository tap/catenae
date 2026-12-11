/// @file howl_detector.h
/// @brief MuTap's howl detector, carried as it is into the battery in the howl guard's detector
/// interface, until the library's own (the design's 12.5).
//
// Copyright 2026 Timothy Place
//
// MuTap's `howl_detector.h` at c6ce7a7 (NOTICE.md): a bank of log-spaced resonators over the
// residual, each band's envelope, each band's prominence over the mean of the others, a line's
// level fitted over a window of blocks for its growth, and a level catch at a ceiling or over a
// programme level. Its arithmetic is MuTap's, expression for expression: the coefficients made in
// double and rounded, as its constructor makes them, here at `reset()` into the state, so that its
// configuration is a few numbers (the design's choice B); its decision per block in the sample's
// type through the maths library, which the battery may call. What the guard reads of it is its
// interface (`catenae/howl_guard.h`): `trigger`, `caught` (the guard's level catch of MuTap's
// `update()`), `verdict`, `power` (its block power in decibels, which the guard orders), `peak_band`
// and `band_level` (a band's envelope, linear), and `with_loop_period`.

#ifndef CATENAE_TESTS_SUPPORT_CANCELLERS_HOWL_DETECTOR_H
#define CATENAE_TESTS_SUPPORT_CANCELLERS_HOWL_DETECTOR_H

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <utility>

#include "catenae/howl_guard.h"

namespace catenae_test {

    /// MuTap's detector's configuration in physical units: its `config` without the rate and the
    /// block, which the guard gives, and with its bands a template argument.
    template <typename S>
    struct mutap_detector_spec {
        S    f_lo_hz;             ///< the lowest band's centre, hertz
        S    f_hi_hz;             ///< the highest's, below the rate's half
        S    q;                   ///< each resonator's Q
        S    attack;              ///< seconds: a band envelope's attack
        S    release;             ///< seconds: its release
        S    loop_period;         ///< seconds: one trip round the loop
        S    growth_window;       ///< seconds: a line's fit, 3 blocks at least
        S    prominence_db;       ///< a growing line's prominence
        S    growth_db_per_pass;  ///< a block counts if its slope reaches this a pass
        S    linearity_db;        ///< and its fit's residual is at most this
        S    rise_db;             ///< the integrated growth that trips
        bool level_catch;         ///< the level catch on
        S    ceiling_db;          ///< a block's power at which it trips, dB re 1
        S    level_db;            ///< a block over the programme level by this trips
        S    level_prominence_db; ///< gated on this prominence
        S    program;             ///< seconds: the programme tracker's time constant
        S    hold;                ///< seconds: a trip holds this long after its cause

        /// MuTap's defaults.
        static constexpr mutap_detector_spec defaults() noexcept {
            return {S(150), S(16000), S(14), S(0.005), S(0.050), S(0.010), S(0.0213), S(18), S(0.3),
                    S(3),   S(20),    true,  S(-6),    S(25),    S(18),    S(4),      S(0.2)};
        }
    };

    /// MuTap's detector over `Bands` bands, its line fit at most `Slots` blocks: a configuration.
    template <typename S, std::size_t Bands = 32, std::size_t Slots = 64>
    class mutap_detector {
        static_assert(Bands >= 3, "a detector has three bands at least");

      public:
        using spec_type = mutap_detector_spec<S>;

        /// What one detector remembers: its coefficients, its bank's states, and its decision's.
        struct state {
            std::array<S, Bands>         a1;
            std::array<S, Bands>         a2;
            std::array<S, Bands>         g;
            std::array<S, Bands>         hz;
            std::array<S, Bands>         w1;
            std::array<S, Bands>         w2;
            std::array<S, Bands>         env;
            std::array<S, Slots>         slope_w;
            std::array<S, Bands>         level_db;
            std::array<S, Bands>         prom;
            std::array<S, Slots * Bands> ring;
            std::array<S, Bands>         rise;
            std::array<S, Bands>         rise_prev;
            std::size_t                  ring_pos;
            std::size_t                  ring_count;
            S                            program;
            bool                         program_ok;
            std::size_t                  hold_left;
            std::size_t                  peak_band;
            std::size_t                  line_band;
            S                            prominence;
            S                            growth;
            S                            max_rise;
            S                            level;
            S                            power_db;
            S                            conf;
            bool                         raw;
            bool                         tripped;
            catenae::howl_trigger        trigger;
            std::size_t                  pos;
            S                            block_sq;
        };

        /// MuTap's detector at `rate` and `block`, or why not: its `validated()` and its check
        /// that each rounded resonator is stable.
        static catenae::expected<mutap_detector, catenae::status> make(const spec_type& c, S rate,
                                                                       std::size_t block) noexcept {
            const double fs = static_cast<double>(rate);
            if (!std::isfinite(fs) || !(fs > 0.0) || block == 0) {
                return catenae::unexpected(catenae::status::invalid_argument);
            }
            if (!std::isfinite(c.f_lo_hz) || !std::isfinite(c.f_hi_hz) || !(c.f_lo_hz > S(0))
                || !(c.f_hi_hz > c.f_lo_hz) || !(static_cast<double>(c.f_hi_hz) < 0.5 * fs)) {
                return catenae::unexpected(catenae::status::out_of_range);
            }
            for (const S t : {c.q, c.attack, c.release, c.loop_period, c.program}) {
                if (!std::isfinite(t) || !(t > S(0))) {
                    return catenae::unexpected(catenae::status::out_of_range);
                }
            }
            if (!std::isfinite(c.hold) || !(c.hold >= S(0))
                || !(static_cast<double>(c.growth_window) * fs >= 3.0 * static_cast<double>(block))) {
                return catenae::unexpected(catenae::status::out_of_range);
            }
            mutap_detector d{};
            d.m_rate          = fs;
            d.m_block         = block;
            d.m_f_lo          = c.f_lo_hz;
            d.m_f_hi          = c.f_hi_hz;
            d.m_q             = c.q;
            const double tick = static_cast<double>(block) / fs;
            d.m_att           = static_cast<S>(std::exp(-1.0 / (static_cast<double>(c.attack) * fs)));
            d.m_rel           = static_cast<S>(std::exp(-1.0 / (static_cast<double>(c.release) * fs)));
            d.m_slots         = std::max<std::size_t>(
                static_cast<std::size_t>(std::lround(static_cast<double>(c.growth_window) / tick)), 3);
            if (d.m_slots > Slots) {
                return catenae::unexpected(catenae::status::out_of_range);
            }
            d.m_prominence = c.prominence_db;
            d.m_growth     = c.growth_db_per_pass;
            d.m_growth_tick =
                static_cast<S>(static_cast<double>(c.growth_db_per_pass) * tick / static_cast<double>(c.loop_period));
            d.m_linearity     = c.linearity_db;
            d.m_rise          = c.rise_db;
            d.m_level_catch   = c.level_catch;
            d.m_ceiling_db    = c.ceiling_db;
            d.m_ceiling_pow   = static_cast<S>(std::pow(10.0, static_cast<double>(c.ceiling_db) / 10.0));
            d.m_level         = c.level_db;
            d.m_level_prom    = c.level_prominence_db;
            d.m_program_coef  = static_cast<S>(1.0 - std::exp(-tick / static_cast<double>(c.program)));
            d.m_hold_ticks    = static_cast<std::size_t>(std::lround(static_cast<double>(c.hold) / tick));
            const double hold = static_cast<double>(c.hold);
            d.m_conf_att      = hold > 0.0 ? static_cast<S>(std::exp(-tick / hold)) : S(0);
            d.m_conf_rel      = hold > 0.0 ? static_cast<S>(std::exp(-tick / (4.0 * hold))) : S(0);
            state probe{};
            d.coefficients(probe);
            for (std::size_t b = 0; b < Bands; ++b) {
                if (!(probe.a2[b] < S(1)) || !(std::abs(probe.a1[b]) < S(1) + probe.a2[b])) {
                    return catenae::unexpected(catenae::status::out_of_range);
                }
            }
            return d;
        }

        /// The same detector reading a loop of `frames` frames, as MuTap's harness gives its
        /// loop period in seconds.
        mutap_detector with_loop_period(std::uint32_t frames) const noexcept {
            mutap_detector d    = *this;
            const auto     lp   = static_cast<S>(static_cast<double>(frames) / m_rate);
            const double   tick = static_cast<double>(m_block) / m_rate;
            d.m_growth_tick     = static_cast<S>(static_cast<double>(m_growth) * tick / static_cast<double>(lp));
            return d;
        }

        /// Its coefficients, as MuTap's constructor makes them, and every state cleared.
        void reset(state& st) const noexcept {
            coefficients(st);
            st.w1.fill(S(0));
            st.w2.fill(S(0));
            st.env.fill(k_env_floor);
            st.level_db.fill(S(0));
            st.prom.fill(S(0));
            st.ring.fill(S(0));
            st.rise.fill(S(0));
            st.rise_prev.fill(S(0));
            st.ring_pos   = 0;
            st.ring_count = 0;
            st.program    = S(0);
            st.program_ok = false;
            st.hold_left  = 0;
            st.peak_band  = 0;
            st.line_band  = 0;
            st.prominence = S(0);
            st.growth     = S(0);
            st.max_rise   = S(0);
            st.level      = S(0);
            st.power_db   = S(0);
            st.conf       = S(0);
            st.raw        = false;
            st.tripped    = false;
            st.trigger    = catenae::howl_trigger::none;
            st.pos        = 0;
            st.block_sq   = S(0);
        }

        /// `frames` values `stride` apart: MuTap's `process_block`, a decision each block.
        void run(state& st, const S* in, std::size_t frames, std::size_t stride) const noexcept {
            std::size_t i = 0;
            while (i < frames) {
                const std::size_t room = m_block - st.pos;
                const std::size_t len  = (frames - i > room) ? room : frames - i;
                bank(st, in + i * stride, len, stride);
                i += len;
                st.pos += len;
                if (st.pos == m_block) {
                    decide(st, st.block_sq * static_cast<S>(1.0 / static_cast<double>(m_block)));
                    st.block_sq = S(0);
                    st.pos      = 0;
                }
            }
        }

        catenae::howl_trigger trigger(const state& st) const noexcept {
            return st.trigger;
        }

        /// The guard's level catch of MuTap's `update()`: the ceiling or the level path, or,
        /// beside a growth verdict, the level catch's own test on the same block.
        bool caught(const state& st) const noexcept {
            const catenae::howl_trigger tr = st.trigger;
            bool now                       = tr == catenae::howl_trigger::ceiling || tr == catenae::howl_trigger::level;
            if (tr == catenae::howl_trigger::growth && m_level_catch) {
                now = st.power_db >= m_ceiling_db || (st.level >= m_level && st.prominence >= m_level_prom);
            }
            return now;
        }

        bool verdict(const state& st) const noexcept {
            return st.raw;
        }

        /// The block's power in decibels, as MuTap's guard orders the microphones by.
        S power(const state& st) const noexcept {
            return st.power_db;
        }

        std::size_t peak_band(const state& st) const noexcept {
            return st.peak_band;
        }

        /// Band b's envelope.
        S band_level(const state& st, std::size_t b) const noexcept {
            return st.env[b];
        }

        /// The block length it decides at.
        std::size_t block() const noexcept {
            return m_block;
        }

        /// The fitted slots.
        std::size_t slots() const noexcept {
            return m_slots;
        }

        /// The growth threshold a block, dB.
        S growth_tick() const noexcept {
            return m_growth_tick;
        }

      private:
        static constexpr S k_bias      = S(1e-20);
        static constexpr S k_env_floor = S(1e-20);

        /// MuTap's constructor's coefficients and slope weights.
        void coefficients(state& st) const noexcept {
            const double lo    = static_cast<double>(m_f_lo);
            const double hi    = static_cast<double>(m_f_hi);
            const double q     = static_cast<double>(m_q);
            const double ratio = hi / lo;
            const double pi    = 3.14159265358979323846;
            for (std::size_t b = 0; b < Bands; ++b) {
                const double fc = lo * std::pow(ratio, static_cast<double>(b) / static_cast<double>(Bands - 1));
                const double k  = std::tan(pi * fc / m_rate);
                const double a0 = 1.0 + k / q + k * k;
                st.hz[b]        = static_cast<S>(fc);
                st.g[b]         = static_cast<S>((k / q) / a0);
                st.a1[b]        = static_cast<S>(2.0 * (k * k - 1.0) / a0);
                st.a2[b]        = static_cast<S>((1.0 - k / q + k * k) / a0);
            }
            const double mean = 0.5 * static_cast<double>(m_slots - 1);
            double       sxx  = 0.0;
            for (std::size_t k = 0; k < m_slots; ++k) {
                sxx += (static_cast<double>(k) - mean) * (static_cast<double>(k) - mean);
            }
            st.slope_w.fill(S(0));
            for (std::size_t k = 0; k < m_slots; ++k) {
                st.slope_w[k] = static_cast<S>((static_cast<double>(k) - mean) / sxx);
            }
        }

        /// MuTap's `run_bank` over `len` values `stride` apart.
        void bank(state& st, const S* in, std::size_t len, std::size_t stride) const noexcept {
            S sq = st.block_sq;
            for (std::size_t i = 0; i < len; ++i) {
                const S x  = in[i * stride];
                const S xb = x + k_bias;
                sq += x * x;
                for (std::size_t b = 0; b < Bands; ++b) {
                    const S w = xb - st.a1[b] * st.w1[b] - st.a2[b] * st.w2[b];
                    const S y = std::abs(st.g[b] * (w - st.w2[b])) + k_env_floor;
                    st.w2[b]  = st.w1[b];
                    st.w1[b]  = w;
                    const S c = (y > st.env[b]) ? m_att : m_rel;
                    st.env[b] = y + c * (st.env[b] - y);
                }
            }
            st.block_sq = sq;
        }

        /// MuTap's `fit`: band b's least-squares slope and its RMS residual over the ring.
        void fit(const state& s, std::size_t b, S& slope, S& residual) const noexcept {
            const std::size_t nb   = Bands;
            const std::size_t m    = m_slots;
            S                 mean = S(0);
            std::size_t       k    = s.ring_pos;
            for (std::size_t i = 0; i < m; ++i) {
                mean += s.ring[k * nb + b];
                k = (k + 1 == m) ? 0 : k + 1;
            }
            mean /= static_cast<S>(m);
            S sl = S(0);
            S ss = S(0);
            k    = s.ring_pos;
            for (std::size_t i = 0; i < m; ++i) {
                const S d = s.ring[k * nb + b] - mean;
                sl += s.slope_w[i] * d;
                ss += d * d;
                k = (k + 1 == m) ? 0 : k + 1;
            }
            const S sxx = static_cast<S>(m) * static_cast<S>(m * m - 1) / S(12);
            const S rss = std::max(ss - sl * sl * sxx, S(0));
            slope       = sl;
            residual    = std::sqrt(rss / static_cast<S>(m));
        }

        /// MuTap's `decide`: one block from the band envelopes and the block's mean square, in
        /// its four steps, each expression MuTap's.
        void decide(state& s, S power) const noexcept {
            const std::size_t peak = levels(s);
            push_slot(s);
            const rising r = rise(s, peak, s.ring_count == m_slots);
            s.max_rise     = r.max_rise;
            s.line_band    = r.growing ? r.line : peak;
            const S pw     = power + S(1e-30);
            track_program(s, pw, r.growing);
            set_trigger(s, r.max_rise, pw);
        }

        /// What the bands' growth found this block.
        struct rising {
            S           max_rise = S(0);
            std::size_t line     = 0;
            bool        growing  = false;
        };

        /// Each band's level and prominence over the others; @return the peak band.
        std::size_t levels(state& s) const noexcept {
            constexpr S       eps        = S(1e-9);
            const std::size_t nb         = Bands;
            const auto        inv_others = static_cast<S>(1.0 / static_cast<double>(nb - 1));
            const S*          env        = s.env.data();
            S                 sum        = S(0);
            std::size_t       peak       = 0;
            for (std::size_t b = 0; b < nb; ++b) {
                sum += env[b];
                s.level_db[b] = S(20) * std::log10(env[b]);
                if (env[b] > env[peak]) {
                    peak = b;
                }
            }
            for (std::size_t b = 0; b < nb; ++b) {
                const S others = std::max(sum - env[b], S(0)) * inv_others;
                s.prom[b]      = S(20) * std::log10((env[b] + eps) / (others + eps));
            }
            s.peak_band  = peak;
            s.prominence = s.prom[peak];
            return peak;
        }

        /// Each band's level, the largest of it and its neighbours', into the history's next slot.
        void push_slot(state& s) const noexcept {
            const std::size_t nb   = Bands;
            S*                slot = &s.ring[s.ring_pos * nb];
            for (std::size_t b = 0; b < nb; ++b) {
                const std::size_t lo = (b == 0) ? 0 : b - 1;
                const std::size_t hi = (b + 1 == nb) ? b : b + 1;
                S                 m  = s.level_db[lo];
                for (std::size_t k = lo + 1; k <= hi; ++k) {
                    m = std::max(m, s.level_db[k]);
                }
                slot[b] = m;
            }
            s.ring_pos = (s.ring_pos + 1 == m_slots) ? 0 : s.ring_pos + 1;
            if (s.ring_count < m_slots) {
                ++s.ring_count;
            }
        }

        /// Each prominent band's growth over the full history, its rise carried from the block
        /// before; the peak band's slope is the growth.
        rising rise(state& s, std::size_t peak, bool full) const noexcept {
            const std::size_t nb = Bands;
            std::swap(s.rise, s.rise_prev);
            rising r;
            s.growth = S(0);
            for (std::size_t b = 0; b < nb; ++b) {
                s.rise[b] = S(0);
                if (!full) {
                    continue;
                }
                const std::size_t lo = (b == 0) ? 0 : b - 1;
                const std::size_t hi = (b + 1 == nb) ? b : b + 1;
                S                 pm = s.prom[lo];
                S                 rp = s.rise_prev[lo];
                for (std::size_t k = lo + 1; k <= hi; ++k) {
                    pm = std::max(pm, s.prom[k]);
                    rp = std::max(rp, s.rise_prev[k]);
                }
                if (pm < m_prominence && b != peak) {
                    continue;
                }
                S slope    = S(0);
                S residual = S(0);
                fit(s, b, slope, residual);
                if (b == peak) {
                    s.growth = slope;
                }
                if (pm >= m_prominence && slope >= m_growth_tick && residual <= m_linearity) {
                    s.rise[b] = (rp > S(0)) ? rp + slope : slope;
                    r.growing = true;
                    if (s.rise[b] > r.max_rise) {
                        r.max_rise = s.rise[b];
                        r.line     = b;
                    }
                }
            }
            return r;
        }

        /// The block's power and its level over the programme's, which follows the power while
        /// nothing grows.
        void track_program(state& s, S pw, bool growing) const noexcept {
            s.power_db = S(10) * std::log10(pw);
            if (!s.program_ok) {
                s.program    = pw;
                s.program_ok = true;
            }
            s.level = S(10) * std::log10(pw / s.program);
            if (!growing) {
                s.program += m_program_coef * (pw - s.program);
            }
        }

        /// The trigger, its hold and the confidence.
        void set_trigger(state& s, S max_rise, S pw) const noexcept {
            s.trigger = catenae::howl_trigger::none;
            if (max_rise >= m_rise) {
                s.trigger = catenae::howl_trigger::growth;
            }
            else if (m_level_catch && pw >= m_ceiling_pow) {
                s.trigger = catenae::howl_trigger::ceiling;
            }
            else if (m_level_catch && s.level >= m_level && s.prominence >= m_level_prom) {
                s.trigger = catenae::howl_trigger::level;
            }
            s.raw = s.trigger != catenae::howl_trigger::none;
            if (s.raw) {
                s.hold_left = m_hold_ticks;
                s.tripped   = true;
            }
            else if (s.hold_left > 0) {
                --s.hold_left;
                s.tripped = true;
            }
            else {
                s.tripped = false;
            }
            const S target = s.raw ? S(1) : S(0);
            const S c      = s.raw ? m_conf_att : m_conf_rel;
            s.conf         = target + c * (s.conf - target);
        }

        double      m_rate         = 48000.0;
        std::size_t m_block        = 64;
        std::size_t m_slots        = 3;
        std::size_t m_hold_ticks   = 0;
        S           m_f_lo         = S(0);
        S           m_f_hi         = S(0);
        S           m_q            = S(0);
        S           m_att          = S(0);
        S           m_rel          = S(0);
        S           m_prominence   = S(0);
        S           m_growth       = S(0);
        S           m_growth_tick  = S(0);
        S           m_linearity    = S(0);
        S           m_rise         = S(0);
        S           m_ceiling_db   = S(0);
        S           m_ceiling_pow  = S(0);
        S           m_level        = S(0);
        S           m_level_prom   = S(0);
        S           m_program_coef = S(0);
        S           m_conf_att     = S(0);
        S           m_conf_rel     = S(0);
        bool        m_level_catch  = true;
    };

} // namespace catenae_test

#endif // CATENAE_TESTS_SUPPORT_CANCELLERS_HOWL_DETECTOR_H
