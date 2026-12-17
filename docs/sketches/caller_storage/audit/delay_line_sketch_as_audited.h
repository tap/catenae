/// @file delay_line_sketch_as_audited.h
/// Throwaway (docs/sketches/caller_storage/audit): the sketch's stage as the audit of 2026-12-16
/// read it, at 2e2835f, kept for the lead's programs. The delay docs/design/caller_storage.md designs, as
/// a stage over the library's public headers, its line in a backing the caller supplies. Its
/// reset takes the backing as the design's section 3.1 says, so a chain holds it only over the
/// contract's patch (`backing.patch`); the counted workloads call it directly. Not library code.
///
/// A read at d whole frames and a fraction f is the input d + f frames ago. The line is written
/// before it is read, so a truncated or linear read reaches d = 0 and Hermite's d = 1. Each read
/// is a fixed filter of 1, 2 or 4 weights the designer computes from f once (the design's D1),
/// applied oldest frame first. A change of time is a crossfade (M7), linear (M11); a design set
/// while one runs is faded in against the running blend at once (M10); one set while three
/// reads run waits for the third fade to end (M15).
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_SKETCH_DELAY_LINE_SKETCH_AS_AUDITED_H
#define CATENAE_SKETCH_DELAY_LINE_SKETCH_AS_AUDITED_H

#include <cmath>

#include "catenae/expected.h"
#include "catenae/stage.h"

namespace sketch {

    using catenae::span;

    enum class delay_read : std::int32_t { truncated = 0, linear = 1, hermite = 2 };

    /// The frames past the longest time the line holds, and the least whole time a read takes.
    template <delay_read Read>
    inline constexpr std::uint32_t reach = Read == delay_read::truncated ? 1u : Read == delay_read::linear ? 2u : 3u;

    template <delay_read Read>
    inline constexpr std::uint32_t least_frames = Read == delay_read::hermite ? 1u : 0u;

    template <delay_read Read>
    inline constexpr std::size_t taps = Read == delay_read::truncated ? 1u : Read == delay_read::linear ? 2u : 4u;

    /// What a delay is designed from, in frames and in the stage's type (D3).
    template <typename S>
    struct delay_line_spec {
        std::uint32_t frames;         ///< the time's whole frames
        S             fraction;       ///< its fraction of a frame, [0, 1)
        std::uint32_t longest_frames; ///< the longest whole time its states are bound for
        std::uint32_t fade_frames;    ///< a crossfade's length; 0 jumps
    };

    /// One read: its whole frames and its weights, oldest frame first.
    template <typename S, delay_read Read>
    struct delay_read_weights {
        std::uint32_t                frames;
        S                            fraction;
        std::array<S, taps<Read>>    w;
    };

    /// The weights of a read at fraction f, oldest frame first: Hermite's are the 4-point,
    /// 3rd-order interpolator's over x[n-d-2], x[n-d-1], x[n-d], x[n-d+1].
    template <typename S, delay_read Read>
    delay_read_weights<S, Read> weights_of(std::uint32_t frames, S f) noexcept {
        delay_read_weights<S, Read> r{frames, f, {}};
        if constexpr (Read == delay_read::truncated) {
            r.w[0] = S(1);
        }
        else if constexpr (Read == delay_read::linear) {
            r.w[0] = f;        // x[n-d-1]
            r.w[1] = S(1) - f; // x[n-d]
        }
        else {
            const S f2 = f * f;
            const S f3 = f2 * f;
            r.w[0] = S(-0.5) * f2 + S(0.5) * f3;                     // x[n-d-2]
            r.w[1] = S(0.5) * f + S(2) * f2 - S(1.5) * f3;           // x[n-d-1]
            r.w[2] = S(1) - S(2.5) * f2 + S(1.5) * f3;               // x[n-d]
            r.w[3] = S(-0.5) * f + f2 - S(0.5) * f3;                 // x[n-d+1]
        }
        return r;
    }

    /// A delay's design: its read, its longest, its fade.
    template <typename S, delay_read Read>
    class delay_line_design {
      public:
        using read_type = delay_read_weights<S, Read>;

        static catenae::expected<delay_line_design, catenae::status> from_spec(const delay_line_spec<S>& spec) noexcept {
            const S f = spec.fraction;
            if (!(f >= S(0) && f < S(1)) || (Read == delay_read::truncated && f != S(0))) {
                return catenae::unexpected(catenae::status::invalid_argument);
            }
            if (spec.frames < least_frames<Read> || spec.frames > spec.longest_frames
                || spec.longest_frames > 0xFFFFFFFFu - reach<Read>) {
                return catenae::unexpected(catenae::status::out_of_range);
            }
            delay_line_design d;
            d.m_read    = weights_of<S, Read>(spec.frames, f);
            d.m_longest = spec.longest_frames;
            d.m_fade    = spec.fade_frames;
            d.m_inverse = spec.fade_frames == 0 ? S(0) : S(1) / static_cast<S>(spec.fade_frames);
            return d;
        }

        constexpr const read_type& read() const noexcept {
            return m_read;
        }

        constexpr std::uint32_t longest_frames() const noexcept {
            return m_longest;
        }

        constexpr std::uint32_t fade_frames() const noexcept {
            return m_fade;
        }

        constexpr S inverse_fade() const noexcept {
            return m_inverse;
        }

      private:
        delay_line_design() noexcept = default;

        read_type     m_read{};
        std::uint32_t m_longest{};
        std::uint32_t m_fade{};
        S             m_inverse{};
    };

    /// The delay, its line in the caller's backing.
    template <typename S, std::size_t Ch, delay_read Read = delay_read::hermite>
    class delay_line : public catenae::one_to_one {
        using value_type = catenae::storage_t<S>;
        using read_type  = delay_read_weights<S, Read>;

      public:
        static constexpr bool           has_exact_latency = false; ///< the design's time, not the type's
        static constexpr catenae::ratio exact_latency{0, 1};

        using input_port     = catenae::port<S, Ch>;
        using output_port    = catenae::port<S, Ch>;
        using design_type    = delay_line_design<S, Read>;
        using backing_value  = value_type;
        using workspace      = catenae::no_workspace;

        static constexpr bool is_in_place = true;

        enum : std::uint32_t { at_rest = 0, two_reads = 1, three_reads = 2 };

        struct state {
            value_type*   line;   ///< the backing, frame-interleaved; null until reset
            std::uint32_t length; ///< the frames it was bound with
            std::uint32_t write;  ///< the frame the next input is written to
            std::uint32_t phase;  ///< at_rest, two_reads or three_reads
            std::uint32_t k;      ///< frames of the running fade done
            std::uint32_t fade;   ///< its length
            S             inverse;
            S             held;   ///< in three_reads, the gain B had when C began
            read_type     reads[3];
        };

        explicit constexpr delay_line(const design_type& design) noexcept
        : m_design(design) {}

        const design_type& design() const noexcept {
            return m_design;
        }

        void set_design(const design_type& design) noexcept {
            m_design = design;
        }

        /// The design's time, nominal; a crossfade's output has no single latency (a Limit).
        catenae::stage_latency latency() const noexcept {
            const read_type& r = m_design.read();
            return {static_cast<float>(r.frames) + static_cast<float>(r.fraction), 0.0f};
        }

        /// Every read the line can hold: the longest time and the read's reach.
        std::size_t tail_frames() const noexcept {
            return static_cast<std::size_t>(m_design.longest_frames()) + reach<Read>;
        }

        /// The design's time, its reach and a fade.
        std::size_t practical_tail_frames() const noexcept {
            return static_cast<std::size_t>(m_design.read().frames) + reach<Read> + m_design.fade_frames();
        }

        /// A delay adds nothing to a silence.
        static constexpr float flush_residue() noexcept {
            return 0.0f;
        }

        /// The values one state needs.
        std::size_t backing_size() const noexcept {
            return (static_cast<std::size_t>(m_design.longest_frames()) + reach<Read>) * Ch;
        }

        /// Binds `backing` and brings the state to rest. The caller's length check is the chain's
        /// (the boundary); here a short backing is the caller's broken precondition.
        void reset(state& st, span<value_type> backing) const noexcept {
            const std::size_t size = backing_size();
            for (std::size_t i = 0; i < size; ++i) {
                backing[i] = value_type{};
            }
            st          = state{};
            st.line     = backing.data();
            st.length   = m_design.longest_frames() + reach<Read>;
            st.reads[0] = clamped(st, m_design.read());
        }

        std::size_t run(state& st, workspace&, span<const value_type> in, span<value_type> out) const noexcept {
            take_design(st);
            const std::size_t frames = in.size() / Ch;
            std::size_t       done   = 0;
            while (done < frames) {
                const std::size_t n = frames - done;
                if (st.phase == at_rest) {
                    rest(st, in.data() + done * Ch, out.data() + done * Ch, n);
                    done += n;
                }
                else {
                    const std::size_t left = st.fade - st.k;
                    const std::size_t m    = n < left ? n : left;
                    if (st.phase == two_reads) {
                        fade2(st, in.data() + done * Ch, out.data() + done * Ch, m);
                    }
                    else {
                        fade3(st, in.data() + done * Ch, out.data() + done * Ch, m);
                    }
                    done += m;
                    if (st.k == st.fade) {
                        st.reads[0] = st.reads[st.phase == two_reads ? 1 : 2];
                        st.phase    = at_rest;
                    }
                }
            }
            return frames;
        }

      private:
        /// A design whose time passes what the state holds is clamped to it (section 3.5).
        static read_type clamped(const state& st, read_type r) noexcept {
            if (r.frames > st.length - reach<Read>) {
                r.frames = st.length - reach<Read>;
            }
            return r;
        }

        static bool same(const read_type& a, const read_type& b) noexcept {
            return a.frames == b.frames && a.fraction == b.fraction;
        }

        /// At the top of a call: start a fade where the design's time is not the latest read's.
        void take_design(state& st) const noexcept {
            const read_type next = clamped(st, m_design.read());
            const std::uint32_t fade = m_design.fade_frames();
            if (st.phase == at_rest) {
                if (same(st.reads[0], next)) {
                    return;
                }
                if (fade == 0) {
                    st.reads[0] = next;
                    return;
                }
                st.reads[1] = next;
                st.phase    = two_reads;
            }
            else if (st.phase == two_reads) {
                if (same(st.reads[1], next)) {
                    return;
                }
                if (fade == 0) {
                    st.reads[0] = next;
                    st.phase    = at_rest;
                    return;
                }
                st.held     = static_cast<S>(st.k) * st.inverse;
                st.reads[2] = next;
                st.phase    = three_reads;
            }
            else {
                return; // M15: the newest waits for the third fade to end
            }
            st.k       = 0;
            st.fade    = fade;
            st.inverse = m_design.inverse_fade();
        }

        /// The read r of channel c at the frame just written, whose index is w.
        static CATENAE_ALWAYS_INLINE S read_at(const state& st, const read_type& r, std::uint32_t w, std::size_t c) noexcept {
            const std::uint32_t L    = st.length;
            const std::uint32_t back = r.frames + static_cast<std::uint32_t>(taps<Read> == 4 ? 2 : taps<Read> - 1);
            std::uint32_t       b    = w >= back ? w - back : w + L - back; // the oldest frame read
            const value_type*   x    = st.line;
            if constexpr (taps<Read> == 1) {
                return static_cast<S>(x[b * Ch + c]);
            }
            else {
                S y = S(0);
                if (b + taps<Read> <= L) {
                    for (std::size_t j = 0; j < taps<Read>; ++j) {
                        y += r.w[j] * x[(b + j) * Ch + c];
                    }
                }
                else {
                    for (std::size_t j = 0; j < taps<Read>; ++j) {
                        y += r.w[j] * x[b * Ch + c];
                        b = b + 1 == L ? 0 : b + 1;
                    }
                }
                return y;
            }
        }

        static CATENAE_ALWAYS_INLINE std::uint32_t write_frame(state& st, const value_type* in) noexcept {
            const std::uint32_t w = st.write;
            for (std::size_t c = 0; c < Ch; ++c) {
                st.line[w * Ch + c] = in[c];
            }
            st.write = w + 1 == st.length ? 0 : w + 1;
            return w;
        }

        static void rest(state& st, const value_type* in, value_type* out, std::size_t n) noexcept {
            const read_type r = st.reads[0];
            for (std::size_t f = 0; f < n; ++f) {
                const std::uint32_t w = write_frame(st, in + f * Ch);
                for (std::size_t c = 0; c < Ch; ++c) {
                    out[f * Ch + c] = read_at(st, r, w, c);
                }
            }
        }

        static void fade2(state& st, const value_type* in, value_type* out, std::size_t n) noexcept {
            const read_type a = st.reads[0];
            const read_type b = st.reads[1];
            for (std::size_t f = 0; f < n; ++f) {
                const std::uint32_t w = write_frame(st, in + f * Ch);
                st.k += 1;
                const S g = st.k == st.fade ? S(1) : static_cast<S>(st.k) * st.inverse;
                for (std::size_t c = 0; c < Ch; ++c) {
                    const S ya       = read_at(st, a, w, c);
                    const S yb       = read_at(st, b, w, c);
                    out[f * Ch + c]  = (S(1) - g) * ya + g * yb; // exactly yb on the fade's last frame
                }
            }
        }

        static void fade3(state& st, const value_type* in, value_type* out, std::size_t n) noexcept {
            const read_type a = st.reads[0];
            const read_type b = st.reads[1];
            const read_type c3 = st.reads[2];
            const S         h = st.held;
            for (std::size_t f = 0; f < n; ++f) {
                const std::uint32_t w = write_frame(st, in + f * Ch);
                st.k += 1;
                const S g = st.k == st.fade ? S(1) : static_cast<S>(st.k) * st.inverse;
                for (std::size_t c = 0; c < Ch; ++c) {
                    const S ya       = read_at(st, a, w, c);
                    const S yb       = read_at(st, b, w, c);
                    const S yc       = read_at(st, c3, w, c);
                    const S blend    = (S(1) - h) * ya + h * yb;
                    out[f * Ch + c]  = (S(1) - g) * blend + g * yc;
                }
            }
        }

        design_type m_design;
    };

} // namespace sketch


namespace catenae {

    template <typename S, std::size_t Ch, sketch::delay_read Read>
    struct is_stage<sketch::delay_line<S, Ch, Read>> : std::true_type {};

} // namespace catenae

#endif // CATENAE_SKETCH_DELAY_LINE_SKETCH_AS_AUDITED_H
