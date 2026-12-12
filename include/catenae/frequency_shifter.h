/// @file frequency_shifter.h
/// @brief `frequency_shifter`: every partial moved by a set number of hertz, one sideband.
///
/// `frequency_shifter<S, Ch>` moves every partial at f to f + shift on every channel (Schroeder 1964), down
/// for a negative shift: out = re cos(theta) - im sin(theta), (re, im) the analytic pair of the input and theta
/// advancing 2 pi shift / rate a frame. The pair is two chains of four allpass sections in z^-2, y = a (x +
/// y[n-2]) - x[n-2], path 1's output then a frame later: `iir_tables.h`'s `hilbert_pair_design`, Gazsi's
/// half-band of order 17 with its paths rotated by a quarter of the rate (Regalia, Mitra and Vaidyanathan
/// 1988), in quadrature from 20/44100 of the rate to 1/2 less it, where a tone's image is at least its
/// stopband down. The oscillator is a rotation by the design's step, four multiplies a frame, held to unit
/// magnitude by a Newton step every 64 frames; it runs in S, as the sections do, and every channel shares it.
/// A shift of 0 is a bypass: the input is copied and the chains run beneath it, so a switch to or from 0 is
/// a discontinuity. A design set between calls keeps the oscillator's phase, so a change between two shifts
/// is continuous. The structure and the oscillator are MuTap's frequency_shifter.h at c6ce7a7 (NOTICE.md);
/// its coefficients, Niemitalo's, are not carried. It assumes that the host's flush-to-zero setting is the
/// one the build states.
///
/// | Contract   |                                                                                                   |
/// |------------|---------------------------------------------------------------------------------------------------|
/// | Ports      | `port<S, Ch>` in and out, every channel shifted alike                                             |
/// | Ratio      | 1:1, in place, input group 1                                                                      |
/// | Configured | a `frequency_shifter_design<S>`, from `from_spec()` only; `set_design()` between calls            |
/// | Spec       | `frequency_shifter_spec<S>`: the rate and the shift, in hertz                                     |
/// | Rejects    | `invalid_argument`: a rate not finite or not above 0; `out_of_range`: a shift not finite, or of   |
/// |            | half the rate or more in magnitude                                                                |
/// | Shift      | every partial at f to f + shift, its image at f - shift; a shift of 0 copies the input            |
/// | Image      | at least 44.24 dB below the partial from 20/44100 of the rate to 1/2 less it                      |
/// | State      | per channel the two paths' joints at each parity and path 1's latch; the oscillator; `reset`      |
/// | Workspace  | none                                                                                              |
/// | Latency    | not exact: the paths' mean delay at a quarter of the rate, 1.84 frames, within 424.1 frames over  |
/// |            | the band; at a shift of 0, exactly 0                                                              |
/// | Tail       | twice the paths' flush window and 2 frames, to an exactly zero state under flush-to-zero;         |
/// |            | practical, twice the paths' and 2, any drive 120 dB down                                          |
/// | Residue    | none under flush-to-zero; else 350 of the format's smallest steps                                 |
/// | Formats    | float and double                                                                                  |
/// | Limits     | outside the band the image returns; a switch to or from a shift of 0 steps                        |
///
/// Its requirements, @reqref{CAT-FREQUENCY-SHIFTER-001} to @reqref{CAT-FREQUENCY-SHIFTER-009}, are in
/// `requirements/frequency_shifter.sdoc`, its limits @reqref{CAT-FREQUENCY-SHIFTER-008} and
/// @reqref{CAT-FREQUENCY-SHIFTER-009}; its pair's is @reqref{CAT-IIR-TABLES-004}.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_FREQUENCY_SHIFTER_H
#define CATENAE_FREQUENCY_SHIFTER_H

#include "catenae/compiler.h"
#include "catenae/iir_phase.h"
#include "catenae/iir_tables.h"
#include "catenae/stage.h"

CATENAE_BEGIN_NAMESPACE


/// What a frequency shifter is designed from: the rate and the shift, in hertz. An aggregate, MuTap's
/// defaults, `frequency_shifter_spec<float>{}.with_shift_hz(-2.0f)`.
template <typename S>
struct frequency_shifter_spec {
    S sample_rate = S(48000); ///< hertz: finite and above 0
    S shift_hz    = S(5);     ///< hertz: finite, below half the rate in magnitude; 0 a bypass

    /// A copy with this `sample_rate`.
    constexpr frequency_shifter_spec with_sample_rate(S v) const noexcept {
        return with(*this, &frequency_shifter_spec::sample_rate, v);
    }

    /// A copy with this `shift_hz`.
    constexpr frequency_shifter_spec with_shift_hz(S v) const noexcept {
        return with(*this, &frequency_shifter_spec::shift_hz, v);
    }
};


namespace detail {

    /// The rotation a spec asks for, cos and sin of 2 pi shift / rate in S, or the card's status: compiled
    /// in `src/frequency_shifter.cpp`, the maths library's.
    status frequency_shifter_step(float rate, float shift, float& c, float& s) noexcept;
    status frequency_shifter_step(double rate, double shift, double& c, double& s) noexcept;

} // namespace detail


/// What a frequency shifter is configured with: its spec and the oscillator's step, cos and sin of the
/// angle a frame. Made by `from_spec()` alone.
template <typename S>
class frequency_shifter_design {
    static_assert(std::is_same<S, float>::value || std::is_same<S, double>::value,
                  "catenae: frequency_shifter takes float or double");

  public:
    using spec_type = frequency_shifter_spec<S>; ///< what from_spec() takes

    /// The design `spec` asks for, or the card's status. Outside the audio path.
    static expected<frequency_shifter_design, status> from_spec(const spec_type& spec) noexcept {
        S            c    = S(1);
        S            s    = S(0);
        const status code = detail::frequency_shifter_step(spec.sample_rate, spec.shift_hz, c, s);
        if (code != status{}) {
            return unexpected(code);
        }
        return frequency_shifter_design(spec, c, s);
    }

    /// The spec it was made from.
    constexpr const spec_type& spec() const noexcept {
        return m_spec;
    }

    /// cos of the angle a frame.
    constexpr S step_cos() const noexcept {
        return m_cos;
    }

    /// sin of the angle a frame.
    constexpr S step_sin() const noexcept {
        return m_sin;
    }

    /// Whether the shift is 0: the stage copies its input. The designer refuses a shift not a number.
    constexpr bool bypasses() const noexcept {
        return !(m_spec.shift_hz < S(0)) && !(m_spec.shift_hz > S(0));
    }

  private:
    constexpr frequency_shifter_design(const spec_type& spec, S c, S s) noexcept
    : m_spec(spec)
    , m_cos(c)
    , m_sin(s) {}

    spec_type m_spec;
    S         m_cos;
    S         m_sin;
};


/// Every channel of a `port<S, Ch>` shifted by the design's hertz.
template <typename S, std::size_t Ch>
class frequency_shifter : public one_to_one {
    static_assert(std::is_same<S, float>::value || std::is_same<S, double>::value,
                  "catenae: frequency_shifter takes float or double");
    static_assert(Ch >= 1, "catenae: a frequency shifter has a channel");

    using pair = hilbert_pair_design;
    static_assert(pair::count == 8, "catenae: the shifter's paths are four sections each");

    static constexpr std::size_t k_sections = 4;              ///< a path's
    static constexpr std::size_t k_joints   = k_sections + 1; ///< a path's at one parity
    static constexpr std::size_t k_channel  = 4 * k_joints;   ///< a channel's: two paths at two parities

    /// Path p's coefficients in S, the generator's rounded once.
    static constexpr std::array<S, k_sections> path_coefficients(std::size_t p) noexcept {
        return {{static_cast<S>(pair::coefficients[p]), static_cast<S>(pair::coefficients[p + 2]),
                 static_cast<S>(pair::coefficients[p + 4]), static_cast<S>(pair::coefficients[p + 6])}};
    }

    static constexpr std::array<S, k_sections> k_path0 = path_coefficients(0);
    static constexpr std::array<S, k_sections> k_path1 = path_coefficients(1);
    static constexpr std::size_t               k_index = std::is_same<S, float>::value ? 0 : 1;

  public:
    using input_port  = port<S, Ch>;                 ///< what it reads
    using output_port = port<S, Ch>;                 ///< what it writes
    using design_type = frequency_shifter_design<S>; ///< what it is configured with
    using value_type  = S;                           ///< a sample

    static constexpr bool        is_in_place            = true;
    static constexpr bool        has_exact_latency      = false; ///< each frequency its own delay
    static constexpr std::size_t renormalization_frames = 64;    ///< frames between the oscillator's Newton steps

    /// Per channel, at each parity of frame, each path's joints, section i's input at i and its output at
    /// i + 1, as two frames ago; path 1's last output; the oscillator; and the next frame's parity.
    struct state {
        std::array<S, Ch * k_channel> joints;     ///< [channel][parity][path][joint]
        std::array<S, Ch>             quadrature; ///< path 1's output a frame ago
        S                             cos;        ///< the oscillator's real part
        S                             sin;        ///< its imaginary part
        std::uint32_t                 since;      ///< frames since its last Newton step
        std::uint32_t                 parity;     ///< the next frame's: 0 or 1
    };

    using workspace = no_workspace; ///< nothing

    /// A shifter of a design.
    explicit constexpr frequency_shifter(const design_type& design) noexcept
    : m_design(design) {}

    /// The shifter `spec` asks for, or the designer's status. Outside the audio path.
    static expected<frequency_shifter, status> from_spec(const frequency_shifter_spec<S>& spec) noexcept {
        return made<frequency_shifter>(design_type::from_spec(spec));
    }

    /// The design, as configured.
    constexpr const design_type& design() const noexcept {
        return m_design;
    }

    /// A new shift from the next run(), the oscillator's phase kept. Between calls only.
    constexpr void set_design(const design_type& design) noexcept {
        m_design = design;
    }

    /// The paths at rest and the oscillator at phase 0.
    void reset(state& st) const noexcept {
        st.joints     = {};
        st.quadrature = {};
        st.cos        = S(1);
        st.sin        = S(0);
        st.since      = 0;
        st.parity     = 0;
    }

    /// Every frame shifted, or copied at a shift of 0.
    std::size_t run(state& st, workspace&, span<const S> in, span<S> out) const noexcept {
        if constexpr (detail::k_audit_level) {
            detail::check_audit(out.size() >= in.size(), check::index_out_of_range);
            detail::check_audit(st.since < renormalization_frames && st.parity < 2, check::invariant);
            detail::check_audit(detail::flush_to_zero_as_stated<S>(), check::flush_to_zero);
        }
        const std::size_t frames = in.size() / Ch;
        if (m_design.bypasses()) {
            for (std::size_t f = 0; f < frames; ++f) {
                for (std::size_t ch = 0; ch < Ch; ++ch) {
                    const S x  = in[f * Ch + ch];
                    S       re = S(0);
                    S       im = S(0);
                    analytic(st, ch, x, re, im);
                    out[f * Ch + ch] = x;
                }
                st.parity ^= 1u;
            }
            return frames;
        }
        const S step_c = m_design.step_cos();
        const S step_s = m_design.step_sin();
        for (std::size_t f = 0; f < frames; ++f) {
            for (std::size_t ch = 0; ch < Ch; ++ch) {
                S re = S(0);
                S im = S(0);
                analytic(st, ch, in[f * Ch + ch], re, im);
                out[f * Ch + ch] = re * st.cos - im * st.sin;
            }
            st.parity ^= 1u;
            const S c = st.cos * step_c - st.sin * step_s;
            const S s = st.sin * step_c + st.cos * step_s;
            st.cos    = c;
            st.sin    = s;
            if (++st.since == renormalization_frames) {
                const S g = S(1.5) - S(0.5) * (st.cos * st.cos + st.sin * st.sin);
                st.cos *= g;
                st.sin *= g;
                st.since = 0;
            }
        }
        return frames;
    }

    /// The paths' mean delay at a quarter of the rate and its largest stray over the band, in frames;
    /// exactly 0 at a shift of 0.
    stage_latency latency() const noexcept {
        if (m_design.bypasses()) {
            return {0.0f, 0.0f};
        }
        return {static_cast<float>(pair::group_delay_quarter), static_cast<float>(pair::deviation)};
    }

    /// Zero frames after which the state is exactly zero under flush-to-zero: each parity's paths through
    /// their window, and path 1's latch.
    static constexpr std::size_t tail_frames() noexcept {
        return 2 * pair::flush_path[k_index] + 2;
    }

    /// Zero frames after which any drive within full scale leaves 120 dB below it.
    static constexpr std::size_t practical_tail_frames() noexcept {
        return 2 * pair::practical_path + 2;
    }

    /// After the tail: none under flush-to-zero; otherwise the paths' rounding, the table's bound.
    static constexpr float flush_residue() noexcept {
        constexpr bool flushed = CATENAE_FLUSH_TO_ZERO != 0 && detail::k_subnormal_control<S>;
        return flushed ? 0.0f
                       : detail::iir_residue(pair::residue_steps,
                                             static_cast<double>(std::numeric_limits<S>::denorm_min()));
    }

  private:
    /// Path p's sections at one parity, y = a (x + y[n-2]) - x[n-2].
    static S path(const std::array<S, k_sections>& a, S* s, S x) noexcept {
        for (std::size_t i = 0; i < k_sections; ++i) {
            const S y = a[i] * (x + s[i + 1]) - s[i];
            s[i]      = x;
            x         = y;
        }
        s[k_sections] = x;
        return x;
    }

    /// One frame of channel ch through both paths: path 0's output and path 1's of a frame ago, which
    /// its latch gives up for this frame's.
    static void analytic(state& st, std::size_t ch, S x, S& re, S& im) noexcept {
        S* const s        = st.joints.data() + ch * k_channel + st.parity * 2 * k_joints;
        re                = path(k_path0, s, x);
        im                = st.quadrature[ch];
        st.quadrature[ch] = path(k_path1, s + k_joints, x);
    }

    design_type m_design;
};


template <typename S, std::size_t Ch>
struct is_stage<frequency_shifter<S, Ch>> : std::true_type {};


CATENAE_END_NAMESPACE

#endif // CATENAE_FREQUENCY_SHIFTER_H
