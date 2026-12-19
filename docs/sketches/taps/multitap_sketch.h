/// @file multitap_sketch.h
/// Throwaway (docs/sketches/taps): a multitap over the public line of `line.patch`, as
/// docs/design/taps.md measures it, revised by the audit of 2026-12-18. `Taps` reads of one line,
/// each at its own time, each gliding to a new time as the feedback delay's read point does, on the
/// two words its own glide started with. `Summed` false, a frame out is the `Taps x Ch` values the
/// taps read, tap by tap; `Summed` true, it is two channels, each tap's first channel times a gain
/// to each, summed. `ByTap` false, each frame is written and then read at every tap; `ByTap` true,
/// up to `Chunk` frames are written and then each tap reads them all, the same bits. Either way the
/// line is `Chunk - 1` frames longer than the longest time asks, and a time is held to the line the
/// state holds. Float and double. It declares no ports and is called directly; it is not a stage of
/// the library's and nothing is copied from it unread.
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

    /// What a designer is asked for.
    template <typename S, std::size_t Taps>
    struct multitap_spec {
        std::array<tap_time<S>, Taps> taps;           ///< each tap's time
        std::uint32_t                 longest_frames; ///< the longest whole time its states are bound for
        std::uint32_t                 glide_frames;   ///< how long a glide to one of these times lasts; 0 jumps
    };

    /// What the stage is configured by: its spec and the glide's two words, and nothing else.
    template <typename S, std::size_t Taps, delay_read Read>
    struct multitap_design {
        multitap_spec<S, Taps> spec;  ///< what it was made from, a truncated read's fractions dropped
        S                      decay; ///< the glide's 1 - 2a
        S                      pull;  ///< the glide's a^2

        static constexpr std::uint32_t least_frames      = catenae::delay_read_after<Read>;
        static constexpr std::uint32_t most_glide_frames = std::uint32_t{1} << 24u;
        static constexpr std::uint32_t most_frames       = 0x7FFFFFFFu - catenae::delay_read_before<Read>;

        /// The design of `spec`, refused as the feedback delay's designer refuses: `invalid_argument`
        /// for a fraction outside [0, 1) or not a number; `out_of_range` for a glide past 2^24
        /// frames, a `longest_frames` the Q32.32 read point cannot hold, and a time below the read's
        /// least or past `longest_frames`, its fraction counted. A truncated read drops a fraction.
        static catenae::expected<multitap_design, catenae::status> make(const multitap_spec<S, Taps>& spec) noexcept {
            for (const tap_time<S>& t : spec.taps) {
                if (!(t.fraction >= S{0} && t.fraction < S{1})) {
                    return catenae::unexpected(catenae::status::invalid_argument);
                }
            }
            if (spec.glide_frames > most_glide_frames || spec.longest_frames > most_frames) {
                return catenae::unexpected(catenae::status::out_of_range);
            }
            multitap_design d{spec, S{0}, S{0}};
            for (tap_time<S>& t : d.spec.taps) {
                if constexpr (Read == delay_read::truncated) {
                    t.fraction = S{0};
                }
                if (t.frames < least_frames || t.frames > spec.longest_frames
                    || (t.frames == spec.longest_frames && t.fraction > S{0})) {
                    return catenae::unexpected(catenae::status::out_of_range);
                }
            }
            const auto g = catenae::detail::feedback_delay_glide_of(spec.glide_frames, S{});
            d.decay      = g.decay;
            d.pull       = g.pull;
            return d;
        }
    };

    /// The same with a gain to each of two outputs for each tap: the summed form's.
    template <typename S, std::size_t Taps>
    struct multitap_gains {
        std::array<std::array<S, 2>, Taps> gains;
    };

    template <typename S, std::size_t Ch, std::size_t Taps, delay_read Read = delay_read::hermite, bool Summed = false,
              std::size_t Chunk = 64, bool ByTap = Read == delay_read::hermite>
    class multitap {
        static_assert(Chunk >= 1 && Chunk <= 65536, "a chunk is 1 to 65536 frames");

      public:
        using design_type = multitap_design<S, Taps, Read>;
        using read_type   = catenae::delay_line_read<S, Read>;
        using line_type   = catenae::line<S, Ch>;

        static constexpr std::size_t out_channels = Summed ? 2u : Taps * Ch;

        /// The frames a read's `from` stands behind the newest frame held, at most: a chunk's first
        /// frame, read when its last has been written.
        static constexpr std::int32_t k_behind = -static_cast<std::int32_t>(Chunk - 1u);

        /// The least whole time: every frame is in the line before a tap reads it.
        static constexpr std::uint32_t least = catenae::line_least_frames<Read>(0);

        /// One tap's read point and its glide.
        struct tap_state {
            std::int64_t  position; ///< the read point, Q32.32
            std::int64_t  goal;     ///< the time it glides to, Q32.32
            S             speed;    ///< frames a frame
            S             decay;    ///< its glide's 1 - 2a: the design's that gave it its time
            S             pull;     ///< its glide's a^2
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

        /// The line's frames: the longest time's and a chunk's less one, in either order.
        std::uint32_t line_frames() const noexcept {
            return catenae::line_frames_for<Read>(m_design.spec.longest_frames
                                                  + static_cast<std::uint32_t>(Chunk - 1u));
        }

        std::size_t backing_size() const noexcept {
            return line_type::values_for(line_frames());
        }

        /// The longest whole time a tap is held to: the line's that `st` holds, not a design's.
        static std::uint32_t most(const state& st) noexcept {
            return catenae::line_most_frames<Read>(st.line.length, k_behind);
        }

        void reset(state& st, catenae::span<S> backing) const noexcept {
            st = state{};
            st.line.bind(backing, line_frames());
            const std::uint32_t top = most(st);
            for (std::size_t t = 0; t < Taps; ++t) {
                const tap_time<S> at = held_time(m_design.spec.taps[t], top);
                st.taps[t].target    = catenae::delay_weights<S, Read>(at.frames, at.fraction);
                st.taps[t].position  = position_of(st.taps[t].target);
                st.taps[t].goal      = st.taps[t].position;
            }
        }

        std::size_t run(state& st, catenae::span<const S> in, catenae::span<S> out) const noexcept {
            take_design(st);
            const std::size_t   frames = in.size() / Ch;
            const std::uint32_t top    = most(st);
            if constexpr (ByTap) {
                // A copy of the line, and for each chunk a copy of that. GCC 13 for the Cortex-M
                // keeps the second's three words in registers through the reads and not the
                // first's: eight Hermite taps at rest cost the M4F 239.4 instructions a frame with
                // one copy, wherever it is made, and 207.1 so. Hexagon's clang counts the two
                // within 3.5 % of each other (README.md, "The kernel's copy").
                line_type line = st.line;
                for (std::size_t at = 0; at < frames; at += Chunk) {
                    const std::size_t n   = frames - at < Chunk ? frames - at : Chunk;
                    line_type         own = line;
                    run_chunk(st, own, in.data() + (at * Ch), out.data() + (at * out_channels), n, top);
                    line.write = own.write;
                }
                st.line.write = line.write;
            }
            else if (st.any == 0u) {
                run_rest(st, in.data(), out.data(), frames);
            }
            else {
                run_gliding(st, in.data(), out.data(), frames, top);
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

        /// The read at `whole` frames and a fraction, held to the least time and the line's most.
        static CATENAE_ALWAYS_INLINE read_type held(std::int64_t whole, S fraction, std::uint32_t top) noexcept {
            if (whole < std::int64_t{least}) {
                return catenae::delay_weights<S, Read>(least, S{0});
            }
            if (whole >= std::int64_t{top}) {
                return catenae::delay_weights<S, Read>(top, S{0});
            }
            return catenae::delay_weights<S, Read>(static_cast<std::uint32_t>(whole), fraction);
        }

        /// A design's time held to the least time and the line's most, where a fraction is dropped.
        static tap_time<S> held_time(const tap_time<S>& t, std::uint32_t top) noexcept {
            if (t.frames < least) {
                return {least, S{0}};
            }
            if (t.frames >= top) {
                return {top, S{0}};
            }
            return {t.frames, t.fraction > S{0} ? t.fraction : S{0}};
        }

        /// At the top of a call: a tap whose time is new takes the design's glide and starts from
        /// where it is, or jumps where the design's glide is 0; no other tap is touched.
        void take_design(state& st) const noexcept {
            const std::uint32_t top = most(st);
            std::uint32_t       any = 0u;
            for (std::size_t t = 0; t < Taps; ++t) {
                tap_state&        tap  = st.taps[t];
                const tap_time<S> next = held_time(m_design.spec.taps[t], top);
                if (next.frames != tap.target.frames
                    || !catenae::detail::same_bits(next.fraction, tap.target.fraction)) {
                    tap.target = catenae::delay_weights<S, Read>(next.frames, next.fraction);
                    tap.goal   = position_of(tap.target);
                    if (m_design.spec.glide_frames == 0u) {
                        tap.position = tap.goal;
                        tap.speed    = S{0};
                        tap.gliding  = 0u;
                    }
                    else {
                        tap.decay   = m_design.decay;
                        tap.pull    = m_design.pull;
                        tap.gliding = 1u;
                    }
                }
                any += tap.gliding;
            }
            st.any = any;
        }

        /// A two's complement word as the signed value it spells.
        static constexpr std::int64_t signed_of(std::uint64_t u) noexcept {
            return u <= std::uint64_t{0x7FFFFFFFFFFFFFFFu} ? static_cast<std::int64_t>(u)
                                                           : -static_cast<std::int64_t>(~u) - 1;
        }

        /// `p` moved by `size`, down or up, held to the word: [-2^31, 2^31) frames.
        static CATENAE_ALWAYS_INLINE std::int64_t moved(std::int64_t p, std::uint64_t size, bool down) noexcept {
            constexpr std::uint64_t top = std::uint64_t{0x7FFFFFFFFFFFFFFFu};
            const auto              u   = static_cast<std::uint64_t>(p);
            if (down) {
                return size > u + (top + 1u) ? signed_of(top + 1u) : signed_of(u - size);
            }
            return size > top - u ? signed_of(top) : signed_of(u + size);
        }

        /// One step of the feedback delay's glide (`feedback_delay::step`), on a tap and by the
        /// tap's own two words, its step into the point saturating.
        static CATENAE_ALWAYS_INLINE void step(tap_state& tap, S e) noexcept {
            const S    v             = tap.speed;
            const bool down          = v < S{0};
            S          m             = down ? -v : v;
            m                        = m < k_fastest ? m : k_fastest;
            const auto          k    = static_cast<std::uint32_t>(m);
            const S             s    = (m - static_cast<S>(k)) * k_two_32;
            const auto          u    = static_cast<std::uint32_t>(s);
            const std::uint64_t size = (std::uint64_t{k} << 32u) + u + (static_cast<S>(u) < s ? 1u : 0u);
            tap.position             = moved(tap.position, size, down);
            tap.speed                = (tap.decay * v) - (tap.pull * e);
            if (e < k_end && e > -k_end && v < k_end && v > -k_end) {
                tap.position = tap.goal;
                tap.speed    = S{0};
                tap.gliding  = 0u;
            }
        }

        /// What tap `t` reads, its time counted back from frame `w`, into the frame at `out`.
        CATENAE_ALWAYS_INLINE void emit(const line_type& line, const read_type& r, std::uint32_t w, std::size_t t,
                                        S* out) const noexcept {
            if constexpr (Summed) {
                const S y = line.read(r, w, 0);
                out[0] += m_gains.gains[t][0] * y;
                out[1] += m_gains.gains[t][1] * y;
            }
            else {
                for (std::size_t c = 0; c < Ch; ++c) {
                    out[(t * Ch) + c] = line.read(r, w, c);
                }
            }
        }

        /// A gliding tap's frame: its read at its point, held to the line, then its step.
        CATENAE_ALWAYS_INLINE void glide_frame(const line_type& line, tap_state& tap, std::uint32_t w, std::size_t t,
                                               S* y, std::uint32_t top) const noexcept {
            const std::int64_t whole = catenae::shift_right(tap.position, 32);
            const S            q =
                static_cast<S>(static_cast<std::uint32_t>(static_cast<std::uint64_t>(tap.position) & 0xFFFFFFFFu));
            emit(line, held(whole, q * k_two_m32, top), w, t, y);
            const std::int64_t goal_whole = catenae::shift_right(tap.goal, 32);
            const S            goal_fraction =
                static_cast<S>(static_cast<std::uint32_t>(static_cast<std::uint64_t>(tap.goal) & 0xFFFFFFFFu));
            step(tap, static_cast<S>(whole - goal_whole) + ((q - goal_fraction) * k_two_m32));
        }

        // Each kernel works on a copy of the line and `write` is stored back: a value it writes
        // cannot then be the line's length or its pointer, in any format. The two frame by frame
        // make their own; the one tap by tap is given `run`'s, which says why.

        /// Frame by frame, every tap at rest.
        void run_rest(state& st, const S* in, S* out, std::size_t frames) const noexcept {
            line_type line = st.line;
            for (std::size_t f = 0; f < frames; ++f) {
                const std::uint32_t w = line.push(in + (f * Ch));
                S*                  y = out + (f * out_channels);
                if constexpr (Summed) {
                    y[0] = S{0};
                    y[1] = S{0};
                }
                for (std::size_t t = 0; t < Taps; ++t) {
                    emit(line, st.taps[t].target, w, t, y);
                }
            }
            st.line.write = line.write;
        }

        /// Frame by frame, some tap gliding.
        void run_gliding(state& st, const S* in, S* out, std::size_t frames, std::uint32_t top) const noexcept {
            line_type line = st.line;
            for (std::size_t f = 0; f < frames; ++f) {
                const std::uint32_t w = line.push(in + (f * Ch));
                S*                  y = out + (f * out_channels);
                if constexpr (Summed) {
                    y[0] = S{0};
                    y[1] = S{0};
                }
                for (std::size_t t = 0; t < Taps; ++t) {
                    tap_state& tap = st.taps[t];
                    if (tap.gliding == 0u) {
                        emit(line, tap.target, w, t, y);
                    }
                    else {
                        glide_frame(line, tap, w, t, y, top);
                    }
                }
            }
            st.line.write = line.write;
        }

        /// Up to `Chunk` frames written, then each tap's reads of them, tap by tap.
        void run_chunk(state& st, line_type& line, const S* in, S* out, std::size_t n,
                       std::uint32_t top) const noexcept {
            const std::uint32_t first = line.write;
            for (std::size_t f = 0; f < n; ++f) {
                line.push(in + (f * Ch));
            }
            if constexpr (Summed) {
                for (std::size_t i = 0; i < n * 2u; ++i) {
                    out[i] = S{0};
                }
            }
            for (std::size_t t = 0; t < Taps; ++t) {
                tap_state&    tap = st.taps[t];
                std::uint32_t w   = first;
                if (tap.gliding == 0u) {
                    const read_type r = tap.target;
                    for (std::size_t f = 0; f < n; ++f) {
                        emit(line, r, w, t, out + (f * out_channels));
                        w = line.after(w);
                    }
                }
                else {
                    for (std::size_t f = 0; f < n; ++f) {
                        if (tap.gliding == 0u) {
                            emit(line, tap.target, w, t, out + (f * out_channels));
                        }
                        else {
                            glide_frame(line, tap, w, t, out + (f * out_channels), top);
                        }
                        w = line.after(w);
                    }
                }
            }
        }

        design_type             m_design;
        multitap_gains<S, Taps> m_gains;
    };

} // namespace sketch

#endif // CATENAE_SKETCH_TAPS_MULTITAP_SKETCH_H
