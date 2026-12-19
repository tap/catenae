/// @file multitap_sketch.h
/// Throwaway (docs/sketches/taps): a multitap over the public line of `line.patch`, as
/// docs/design/taps.md measures it. `Taps` reads of one line, each at its own time, each gliding
/// to a new time as the feedback delay's read point does. `Summed` false, a frame out is the
/// `Taps x Ch` values the taps read, tap by tap; `Summed` true, it is two channels, each tap's
/// first channel times a gain to each, summed. `Chunk` 0, each frame is written and then read at
/// every tap; `Chunk` N, up to N frames are written and then each tap reads them all, its line N - 1
/// frames longer, the same bits. Float and double. It declares no ports and is called directly; it
/// is not a stage of the library's and nothing is copied from it unread.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_SKETCH_TAPS_MULTITAP_SKETCH_H
#define CATENAE_SKETCH_TAPS_MULTITAP_SKETCH_H

#include <array>
#include <cstddef>
#include <cstdint>

#include "catenae/delay_line.h"
#include "catenae/feedback_delay.h"

namespace sketch {

    using catenae::delay_read;

    /// A tap's time.
    template <typename S>
    struct tap_time {
        std::uint32_t frames;   ///< its whole frames
        S             fraction; ///< its fraction of a frame, on [0, 1)
    };

    /// What the stage is configured by: the times, by value, and the glide's two words.
    template <typename S, std::size_t Taps>
    struct multitap_design {
        std::array<tap_time<S>, Taps> taps;           ///< each tap's time
        std::uint32_t                 longest_frames; ///< the longest whole time its states are bound for
        std::uint32_t                 glide_frames;   ///< how long a glide lasts; 0 jumps
        S                             decay;          ///< the glide's 1 - 2a
        S                             pull;           ///< the glide's a^2

        static multitap_design make(const std::array<tap_time<S>, Taps>& taps, std::uint32_t longest,
                                    std::uint32_t glide) noexcept {
            const auto g = catenae::detail::feedback_delay_glide_of(glide, S{});
            return multitap_design{taps, longest, glide, g.decay, g.pull};
        }
    };

    /// The same with a gain to each of two outputs for each tap: the summed form's.
    template <typename S, std::size_t Taps>
    struct multitap_gains {
        std::array<std::array<S, 2>, Taps> gains;
    };

    template <typename S, std::size_t Ch, std::size_t Taps, delay_read Read = delay_read::hermite, bool Summed = false,
              std::size_t Chunk = 0>
    class multitap {
      public:
        using design_type = multitap_design<S, Taps>;
        using read_type   = catenae::delay_line_read<S, Read>;
        using line_type   = catenae::line<S, Ch>;

        static constexpr std::size_t   out_channels = Summed ? 2u : Taps * Ch;
        static constexpr std::uint32_t least        = catenae::delay_read_after<Read>;

        /// One tap's read point and its glide.
        struct tap_state {
            std::int64_t  position; ///< the read point, Q32.32
            std::int64_t  goal;     ///< the time it glides to, Q32.32
            S             speed;    ///< frames a frame
            std::uint32_t gliding;  ///< 1 while the read point moves
            read_type     target;   ///< the time it glides to, and its weights
        };

        struct state {
            line_type                   line; ///< the backing's view and the frame written next
            std::array<tap_state, Taps> taps; ///< each tap's
            std::uint32_t               any;  ///< the taps gliding
        };

        explicit multitap(const design_type& design, const multitap_gains<S, Taps>& gains = {}) noexcept
        : m_design(design)
        , m_gains(gains) {}

        void set_design(const design_type& design) noexcept {
            m_design = design;
        }

        /// The line's frames: the longest time's, and a chunk's less one where taps read by the chunk.
        std::uint32_t line_frames() const noexcept {
            const auto slack = static_cast<std::uint32_t>(Chunk == 0u ? 0u : Chunk - 1u);
            return line_type::template frames_for<Read>(m_design.longest_frames + slack);
        }

        std::size_t backing_size() const noexcept {
            return line_type::values_for(line_frames());
        }

        void reset(state& st, catenae::span<S> backing) const noexcept {
            st = state{};
            st.line.bind(backing, line_frames());
            for (std::size_t t = 0; t < Taps; ++t) {
                st.taps[t].target   = held(m_design.taps[t].frames, m_design.taps[t].fraction, m_design.longest_frames);
                st.taps[t].position = position_of(st.taps[t].target);
                st.taps[t].goal     = st.taps[t].position;
            }
        }

        /// Each frame is written, then every tap reads it.
        std::size_t run(state& st, catenae::span<const S> in, catenae::span<S> out) const noexcept {
            take_design(st);
            const std::size_t frames = in.size() / Ch;
            if constexpr (Chunk != 0u) {
                for (std::size_t at = 0; at < frames; at += Chunk) {
                    const std::size_t n = frames - at < Chunk ? frames - at : Chunk;
                    run_chunk(st, in.data() + (at * Ch), out.data() + (at * out_channels), n);
                }
            }
            else if (st.any == 0u) {
                run_rest(st, in.data(), out.data(), frames);
            }
            else {
                run_gliding(st, in.data(), out.data(), frames);
            }
            return frames;
        }

      private:
        static constexpr S k_two_32  = S(4294967296.0);
        static constexpr S k_two_m32 = S(1.0 / 4294967296.0);
        static constexpr S k_end     = S(1.0 / 1048576.0);
        static constexpr S k_fastest = S(2147483648.0);

        static std::int64_t position_of(const read_type& r) noexcept {
            const auto q = static_cast<std::uint32_t>(r.fraction * k_two_32);
            return static_cast<std::int64_t>((std::uint64_t{r.frames} << 32u) | q);
        }

        /// The read at `whole` frames and a fraction, held to the least time and the longest.
        static CATENAE_ALWAYS_INLINE read_type held(std::int64_t whole, S fraction, std::uint32_t most) noexcept {
            if (whole < std::int64_t{least}) {
                return catenae::delay_weights<S, Read>(least, S{0});
            }
            if (whole >= std::int64_t{most}) {
                return catenae::delay_weights<S, Read>(most, S{0});
            }
            return catenae::delay_weights<S, Read>(static_cast<std::uint32_t>(whole), fraction);
        }

        /// A design's time held to the least time and the longest, where a fraction is dropped.
        static tap_time<S> held_time(const tap_time<S>& t, std::uint32_t most) noexcept {
            if (t.frames < least) {
                return {least, S{0}};
            }
            if (t.frames >= most) {
                return {most, S{0}};
            }
            return {t.frames, t.fraction > S{0} ? t.fraction : S{0}};
        }

        /// At the top of a call: a tap whose time is new starts its glide from where it is, and
        /// only that tap's weights are made.
        void take_design(state& st) const noexcept {
            std::uint32_t any = 0u;
            for (std::size_t t = 0; t < Taps; ++t) {
                tap_state&        tap  = st.taps[t];
                const tap_time<S> next = held_time(m_design.taps[t], m_design.longest_frames);
                if (next.frames != tap.target.frames || !catenae::detail::same_bits(next.fraction, tap.target.fraction)) {
                    tap.target  = catenae::delay_weights<S, Read>(next.frames, next.fraction);
                    tap.goal    = position_of(tap.target);
                    tap.gliding = 1u;
                }
                if (m_design.glide_frames == 0u && tap.gliding != 0u) {
                    tap.position = tap.goal;
                    tap.speed    = S{0};
                    tap.gliding  = 0u;
                }
                any += tap.gliding;
            }
            st.any = any;
        }

        /// One step of the feedback delay's glide (`feedback_delay::step`), on a tap.
        static CATENAE_ALWAYS_INLINE void step(tap_state& tap, S e, S decay, S pull) noexcept {
            const S    v             = tap.speed;
            const bool down          = v < S{0};
            S          m             = down ? -v : v;
            m                        = m < k_fastest ? m : k_fastest;
            const auto          k    = static_cast<std::uint32_t>(m);
            const S             s    = (m - static_cast<S>(k)) * k_two_32;
            const auto          u    = static_cast<std::uint32_t>(s);
            const std::uint64_t size = (std::uint64_t{k} << 32u) + u + (static_cast<S>(u) < s ? 1u : 0u);
            tap.position =
                down ? tap.position - static_cast<std::int64_t>(size) : tap.position + static_cast<std::int64_t>(size);
            tap.speed = (decay * v) - (pull * e);
            if (e < k_end && e > -k_end && v < k_end && v > -k_end) {
                tap.position = tap.goal;
                tap.speed    = S{0};
                tap.gliding  = 0u;
            }
        }

        /// What tap `t` reads of the frame just written at `w`, into the frame at `out`.
        CATENAE_ALWAYS_INLINE void emit(const state& st, const read_type& r, std::uint32_t w, std::size_t t,
                                        S* out) const noexcept {
            if constexpr (Summed) {
                const S y = st.line.template read<Read>(r, w, 0);
                out[0] += m_gains.gains[t][0] * y;
                out[1] += m_gains.gains[t][1] * y;
            }
            else {
                for (std::size_t c = 0; c < Ch; ++c) {
                    out[(t * Ch) + c] = st.line.template read<Read>(r, w, c);
                }
            }
        }

        void run_rest(state& st, const S* in, S* out, std::size_t frames) const noexcept {
            for (std::size_t f = 0; f < frames; ++f) {
                const std::uint32_t w = st.line.push(in + (f * Ch));
                S*                  y = out + (f * out_channels);
                if constexpr (Summed) {
                    y[0] = S{0};
                    y[1] = S{0};
                }
                for (std::size_t t = 0; t < Taps; ++t) {
                    emit(st, st.taps[t].target, w, t, y);
                }
            }
        }

        void run_gliding(state& st, const S* in, S* out, std::size_t frames) const noexcept {
            const S             decay = m_design.decay;
            const S             pull  = m_design.pull;
            const std::uint32_t most  = m_design.longest_frames;
            for (std::size_t f = 0; f < frames; ++f) {
                const std::uint32_t w = st.line.push(in + (f * Ch));
                S*                  y = out + (f * out_channels);
                if constexpr (Summed) {
                    y[0] = S{0};
                    y[1] = S{0};
                }
                for (std::size_t t = 0; t < Taps; ++t) {
                    tap_state& tap = st.taps[t];
                    if (tap.gliding == 0u) {
                        emit(st, tap.target, w, t, y);
                        continue;
                    }
                    const std::int64_t whole = catenae::shift_right(tap.position, 32);
                    const S            q =
                        static_cast<S>(static_cast<std::uint32_t>(static_cast<std::uint64_t>(tap.position) & 0xFFFFFFFFu));
                    emit(st, held(whole, q * k_two_m32, most), w, t, y);
                    const std::int64_t goal_whole = catenae::shift_right(tap.goal, 32);
                    const S            goal_fraction =
                        static_cast<S>(static_cast<std::uint32_t>(static_cast<std::uint64_t>(tap.goal) & 0xFFFFFFFFu));
                    step(tap, static_cast<S>(whole - goal_whole) + ((q - goal_fraction) * k_two_m32), decay, pull);
                }
            }
        }

        /// A gliding tap's frame: its read at its point, then its step.
        CATENAE_ALWAYS_INLINE void glide_frame(const state& st, tap_state& tap, std::uint32_t w, std::size_t t, S* y,
                                               S decay, S pull, std::uint32_t most) const noexcept {
            const std::int64_t whole = catenae::shift_right(tap.position, 32);
            const S q = static_cast<S>(static_cast<std::uint32_t>(static_cast<std::uint64_t>(tap.position) & 0xFFFFFFFFu));
            emit(st, held(whole, q * k_two_m32, most), w, t, y);
            const std::int64_t goal_whole = catenae::shift_right(tap.goal, 32);
            const S            goal_fraction =
                static_cast<S>(static_cast<std::uint32_t>(static_cast<std::uint64_t>(tap.goal) & 0xFFFFFFFFu));
            step(tap, static_cast<S>(whole - goal_whole) + ((q - goal_fraction) * k_two_m32), decay, pull);
        }

        /// Up to `Chunk` frames written, then each tap's reads of them, tap by tap.
        void run_chunk(state& st, const S* in, S* out, std::size_t n) const noexcept {
            const std::uint32_t first = st.line.write;
            for (std::size_t f = 0; f < n; ++f) {
                st.line.push(in + (f * Ch));
            }
            if constexpr (Summed) {
                for (std::size_t i = 0; i < n * 2u; ++i) {
                    out[i] = S{0};
                }
            }
            const S             decay = m_design.decay;
            const S             pull  = m_design.pull;
            const std::uint32_t most  = m_design.longest_frames;
            for (std::size_t t = 0; t < Taps; ++t) {
                tap_state&    tap = st.taps[t];
                std::uint32_t w   = first;
                if (tap.gliding == 0u) {
                    const read_type r = tap.target;
                    for (std::size_t f = 0; f < n; ++f) {
                        emit(st, r, w, t, out + (f * out_channels));
                        w = st.line.after(w);
                    }
                }
                else {
                    for (std::size_t f = 0; f < n; ++f) {
                        if (tap.gliding == 0u) {
                            emit(st, tap.target, w, t, out + (f * out_channels));
                        }
                        else {
                            glide_frame(st, tap, w, t, out + (f * out_channels), decay, pull, most);
                        }
                        w = st.line.after(w);
                    }
                }
            }
        }

        design_type             m_design;
        multitap_gains<S, Taps> m_gains;
    };

} // namespace sketch

#endif // CATENAE_SKETCH_TAPS_MULTITAP_SKETCH_H
