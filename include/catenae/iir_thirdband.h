/// @file iir_thirdband.h
/// @brief `iir_up3` and `iir_down3`: a recursive three-path third-band by 3 at a profile's numbers.
///
/// | Contract   |                                                                              |
/// |------------|------------------------------------------------------------------------------|
/// | Ports      | `port<S, Ch>` in and out; up 3/1, down 1/3                                   |
/// | Structure  | H(z) = 1/3 [A0(z^3) + z^-1 A1(z^3) + z^-2 A2(z^3)] (Renfors and Saramaki     |
/// |            | 1987). `nonlinear`: each A_k first-order allpass sections. `near_linear`: A0 |
/// |            | = z^-3K, A1 and A2 second-order sections behind 0 or more frames of delay    |
/// | Machines   | down: y[k] = (A0(x[3k]) + A1(x[3k - 1]) + A2(x[3k - 2])) / 3, x[< 0] = 0,    |
/// |            | output k as input 3k arrives, the two before it in latches. up: y[3n + k] =  |
/// |            | A_k(x[n]) (the gain of 3 included)                                           |
/// | Designs    | `iir_tables.h`, keyed by the profile and a design divisor of 1, 2, 4 or 8;   |
/// |            | another does not compile. Coefficients per format at compile time            |
/// | Stopband   | A, in double with 1 dB to spare, on 1/3 +- p / (3 d) of the higher rate: a   |
/// |            | passband tone's two aliases, or its two images                               |
/// | Limits     | the magnitude is 2/3 at 1/6 of the higher rate and 1/3 at its Nyquist, at    |
/// |            | every design: what lies between the passband and the stopband, and above the |
/// |            | stopband, is not held to A; it folds onto, or images from, the lower rate's  |
/// |            | band above p / d of that rate                                                |
/// | Arithmetic | `detail/iir_allpass.h` at three guard bits. Floating in S, the mean the sum  |
/// |            | times S's 1/3. Q15 on Q3.28 states, Q31 and Q4.27 on Q3.59: no joint reaches |
/// |            | 8 full scales, the mean is exact, round half up, an output saturates         |
/// | State      | per channel the joints, a decimator's two latches and phase, a near-linear   |
/// |            | stage's three delays as rings and their positions; rests at zero             |
/// | Arrival    | input group M, no shortfall, a lead of (M - 1) / M, output quantum L when M  |
/// |            | = 1 else 1; n frames from rest write ceil(n L / M)                           |
/// | Latency    | not exact: nonlinear, the group delay at DC and its largest stray over the   |
/// |            | passband; near-linear, K down or 3K up and the design's deviation            |
/// | Tail       | the window to an exactly zero state under flush-to-zero (floating: the       |
/// |            | format's largest value to its smallest normal through the largest pole       |
/// |            | radius, a frame a section; fixed: the word's decay), with the latches and    |
/// |            | path 0's ring; practical: 120 dB through that radius                         |
/// | Residue    | none, but the floating near-linear stage at transparent and divisor 1, a     |
/// |            | zero-input cycle under flush-to-zero within 8 times S's smallest normal;     |
/// |            | without flush-to-zero, 16 of S's smallest subnormals                         |
/// | Method     | `iir_halfband.h`'s machines for three paths; designs by `tools/tablegen`,    |
/// |            | the near-linear ones rows that `tools/reference` writes                      |
/// | Rationale  | D56, D24, D29, D35, D37, D47, D54, PLAN.md 3.3                               |
///
/// @req{CAT-IIR-THIRDBAND-001} Each machine is the formula its card writes, every channel alike,
/// and the same bits for any chunking, in every format; in Q15 and Q31 its error against the
/// formula in double is the output's rounding, and the coefficients' as the format holds them.
///
/// @req{CAT-IIR-THIRDBAND-002} The arrival numbers, the counts from any state and from rest, the
/// latency, the tails and the residue are the card's; after its tail a driven state is all zero,
/// within the residue.
///
/// @req{CAT-IIR-THIRDBAND-003} Only a ratio of 3/1 or 1/3, a profile and a design divisor of 1, 2,
/// 4 or 8 compile; each refusal names its reason.
///
/// @req{CAT-IIR-THIRDBAND-004} At every profile and divisor both variants and both directions
/// reproduce their pins through a run and the tail: double, Q15 and Q31 bit for bit, Q4.27 Q31's
/// words, float within its measured floor of double; their latency and tail are the pinned numbers.
///
/// @req{CAT-IIR-THIRDBAND-005} Each stage is scipy's direct form of its transfer function, float and
/// double within measured floors; its latency and deviation hold scipy's group delay at DC and at
/// the passband edge.
///
/// @req{CAT-IIR-THIRDBAND-006} Each stage holds the card's stopband, so a passband tone's aliases
/// or images are A down, and has the card's two limits.
///
/// @req{CAT-IIR-THIRDBAND-007} A NaN or infinity in a floating stage's recursion stays until reset.
///
/// @req{CAT-IIR-THIRDBAND-008} In Q15 and Q31 a full-scale drive keeps every joint below 8 full
/// scales; an output past full scale is the rail, full-scale DC settles within 1 LSB, and after
/// its tail no section cycles.
///
/// @req{CAT-IIR-THIRDBAND-009} In Q15 and Q31 the mean of three is exact: the joints' sum over 3 and
/// the state's scale, rounded half up and saturated, for any three words.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_IIR_THIRDBAND_H
#define CATENAE_IIR_THIRDBAND_H

#include "catenae/compiler.h"
#include "catenae/detail/iir_allpass.h"
#include "catenae/iir_phase.h"
#include "catenae/iir_tables.h"
#include "catenae/profile.h"
#include "catenae/stage.h"

CATENAE_BEGIN_NAMESPACE


namespace detail {

    /// The generated third-band a profile takes at a design divisor in a variant.
    template <typename Profile, std::uint32_t Divisor, iir_phase Phase>
    struct iir_thirdband_design_of {
        static_assert(is_profile_v<Profile>, "catenae: a profile is super_economy, economy, balanced or transparent");
        static constexpr unsigned k_a   = Profile::attenuation_db;
        static constexpr unsigned k_num = Profile::passband.up;
        static constexpr unsigned k_den = Profile::passband.down;
        using type =
            std::conditional_t<Phase == iir_phase::nonlinear, nonlinear_thirdband_design<k_a, k_num, k_den, Divisor>,
                               near_linear_thirdband_design<k_a, k_num, k_den, Divisor>>;
    };

    /// A variant's coefficients in storage V, built at compile time from the design, with what
    /// the stage's state takes: a channel's joints, and the lengths of path 0's delay and of the
    /// delays ahead of paths 1 and 2.
    template <typename V, typename Design, iir_phase Phase>
    struct iir_thirdband_rows;

    /// The nonlinear third-band: path after path as the design holds them; each path's sections
    /// start at k_offset and its joints one further a path.
    template <typename V, typename Design>
    struct iir_thirdband_rows<V, Design, iir_phase::nonlinear> {
        using arith                                          = allpass_arithmetic<V, 3>;
        static constexpr std::size_t                k_count  = Design::count;
        static constexpr std::array<std::size_t, 3> k_size   = Design::split;
        static constexpr std::array<std::size_t, 3> k_offset = {{0, k_size[0], k_size[0] + k_size[1]}};
        static constexpr std::size_t                k_joints = k_count + 3; ///< each path's n + 1
        static constexpr std::array<std::size_t, 3> k_ring   = {{0, 0, 0}};

        using rows = std::array<typename arith::coeff1, k_count>;

        static constexpr rows make() noexcept {
            rows r{};
            for (std::size_t i = 0; i < k_count; ++i) {
                r[i] = arith::make_coeff1(Design::coefficients[i]);
            }
            return r;
        }

        static constexpr rows k_value = make();
    };

    /// The near-linear third-band: path 1's allpass then path 2's, each its second-order sections
    /// and then its first-order one; a path's joints are s1 then s2, k_half each.
    template <typename V, typename Design>
    struct iir_thirdband_rows<V, Design, iir_phase::near_linear> {
        using arith                                          = allpass_arithmetic<V, 3>;
        static constexpr std::size_t                k_count  = Design::count;
        static constexpr std::array<std::size_t, 2> k_n2     = {{Design::order[0] / 2, Design::order[1] / 2}};
        static constexpr std::array<std::size_t, 2> k_n1     = {{Design::order[0] % 2, Design::order[1] % 2}};
        static constexpr std::array<std::size_t, 2> k_half   = {{k_n2[0] + k_n1[0] + 1, k_n2[1] + k_n1[1] + 1}};
        static constexpr std::size_t                k_joints = 2 * (k_half[0] + k_half[1]);
        static constexpr std::array<std::size_t, 3> k_ring   = {{Design::delay, Design::pad[0], Design::pad[1]}};
        static_assert(k_ring[0] >= 1, "catenae: a near-linear design delays its path 0");

        struct rows {
            std::array<typename arith::coeff2, 2 * (k_n2[0] + k_n2[1])> second;
            std::array<typename arith::coeff1, k_n1[0] + k_n1[1]>       first;
        };

        static constexpr rows make() noexcept {
            rows        r{};
            std::size_t at     = 0;
            std::size_t second = 0;
            std::size_t first  = 0;
            for (std::size_t p = 0; p < 2; ++p) {
                for (std::size_t i = 0; i < 2 * k_n2[p]; ++i) {
                    r.second[second++] = arith::make_coeff2(Design::sections[at++]);
                }
                for (std::size_t i = 0; i < k_n1[p]; ++i) {
                    r.first[first++] = arith::make_coeff1(Design::sections[at++]);
                }
            }
            return r;
        }

        static constexpr rows k_value = make();
    };

} // namespace detail


/// A recursive three-path third-band at `Ratio` (`ratio_t<3, 1>` or `ratio_t<1, 3>`) over
/// `port<S, Ch>`, at `Profile`'s numbers and a design divisor, in `Phase`.
template <typename S, std::size_t Ch, typename Ratio, typename Profile, std::uint32_t Divisor, iir_phase Phase>
class iir_thirdband {
    static_assert(Ch >= 1, "catenae: a recursive third-band has at least one channel");
    static_assert(std::is_same<S, float>::value || std::is_same<S, double>::value || std::is_same<S, q15>::value
                      || std::is_same<S, q31>::value || std::is_same<S, q4_27>::value,
                  "catenae: a recursive third-band is float, double, q15, q31 or q4_27");
    static_assert((Ratio::up == 3 && Ratio::down == 1) || (Ratio::up == 1 && Ratio::down == 3),
                  "catenae: a recursive third-band converts by 3 (ratio_t<3, 1> or ratio_t<1, 3>); by 2 is "
                  "iir_halfband");
    static_assert(Divisor == 1 || Divisor == 2 || Divisor == 4 || Divisor == 8,
                  "catenae: a recursive third-band's design divisor is 1, 2, 4 or 8, the generated designs'");
    using value_type  = storage_t<S>;
    using design_type = typename detail::iir_thirdband_design_of<Profile, Divisor, Phase>::type;
    using arith       = detail::allpass_arithmetic<value_type, 3>;
    using joint       = typename arith::state;
    using rows        = detail::iir_thirdband_rows<value_type, design_type, Phase>;
    using positions   = std::array<std::uint32_t, 3>;
    static constexpr bool                       k_near         = Phase == iir_phase::near_linear;
    static constexpr std::size_t                k_up           = Ratio::up;
    static constexpr std::size_t                k_down         = Ratio::down;
    static constexpr bool                       k_is_decimator = k_down == 3;
    static constexpr std::size_t                k_joints       = rows::k_joints;
    static constexpr std::array<std::size_t, 3> k_ring         = rows::k_ring;
    static constexpr std::array<std::size_t, 3> k_ring_at      = {{0, k_ring[0], k_ring[0] + k_ring[1]}};
    static constexpr std::size_t                k_rings        = k_ring[0] + k_ring[1] + k_ring[2];
    static constexpr std::size_t                k_format       = detail::k_iir_format_index<value_type>;
    static constexpr bool                       k_fixed        = format_traits<S>::is_fixed_point;

  public:
    using input_port  = port<S, Ch>; ///< what it reads
    using output_port = port<S, Ch>; ///< what it writes
    using design      = design_type; ///< the third-band: a type, its coefficients constants

    static constexpr ratio       rate_ratio  = Ratio::value; ///< 3/1 or 1/3
    static constexpr std::size_t input_group = k_down;       ///< M frames write exactly L

    /// Never behind: a group of three writes when its first frame arrives.
    static constexpr ratio max_shortfall{0, 1};

    /// Up to 2/3 ahead decimating: one frame in from rest writes one out.
    static constexpr ratio max_lead{static_cast<std::uint32_t>(k_down - 1), static_cast<std::uint32_t>(k_down)};

    /// An interpolator writes 3 a frame; a decimator single frames.
    static constexpr std::size_t output_quantum    = k_down == 1 ? k_up : 1;
    static constexpr bool        is_in_place       = false;
    static constexpr bool        has_exact_latency = false; ///< a recursion delays each frequency its own way
    static constexpr bool        rests_at_zero     = true;  ///< joints, latches and rings silent, at the start

    /// Everything one instance remembers, channel after channel in each array; an array a stage
    /// does not use holds one unused value, since a zero-length one is not plain storage on every
    /// standard library.
    struct state {
        std::array<joint, Ch * k_joints>                        joints; ///< the paths' joints
        std::array<value_type, k_is_decimator ? 2 * Ch : 1>     latch;  ///< x[3k - 2] then x[3k - 1], decimating
        std::array<value_type, k_rings == 0 ? 1 : Ch * k_rings> ring;   ///< near-linear: path 0's delay, then the pads
        positions                                               at;     ///< each ring's oldest entry
        std::uint32_t                                           dphase; ///< inputs since the last output
    };

    using workspace = no_workspace; ///< nothing

    /// Consumes every input frame and writes outputs_for(frames) frames.
    std::size_t run(state& st, workspace&, span<const value_type> in, span<value_type> out) const noexcept {
        const std::size_t frames = in.size() / Ch;
        if constexpr (detail::k_audit_level) {
            detail::check_audit(out.size() >= outputs_for(st, frames) * Ch, check::index_out_of_range);
            detail::check_audit(st.dphase < k_down, check::invariant);
            for (std::size_t r = 0; r < 3; ++r) {
                detail::check_audit(st.at[r] == 0 || st.at[r] < k_ring[r], check::invariant);
            }
            if constexpr (!k_fixed) {
                detail::check_audit(detail::flush_to_zero_as_stated<value_type>(), check::flush_to_zero);
            }
        }
        if constexpr (k_is_decimator) {
            return run_down(st, in.data(), frames, out.data());
        }
        else {
            return run_up(st, in.data(), frames, out.data());
        }
    }

    /// Exactly what the next n frames write, from the decimator's phase.
    static constexpr std::size_t outputs_for(const state& st, std::size_t n) noexcept {
        if constexpr (k_is_decimator) {
            const std::size_t first = 1 + (k_down - st.dphase) % k_down;
            return n < first ? 0 : 1 + (n - first) / k_down;
        }
        else {
            return k_up * n;
        }
    }

    /// The smallest n with outputs_for(n) >= k.
    static constexpr std::size_t frames_needed(const state& st, std::size_t k) noexcept {
        if (k == 0) {
            return 0;
        }
        if constexpr (k_is_decimator) {
            return 1 + (k_down - st.dphase) % k_down + (k - 1) * k_down;
        }
        else {
            return (k + k_up - 1) / k_up;
        }
    }

    /// ceil(n L / M): from any state, n frames write no more.
    static constexpr std::size_t max_outputs_for(std::size_t n) noexcept {
        return (n * k_up + k_down - 1) / k_down;
    }

    /// From rest the first frame of a group writes: ceil(n L / M).
    static constexpr std::size_t outputs_from_rest(std::size_t n) noexcept {
        return max_outputs_for(n);
    }

    /// The nominal latency and its deviation, in output frames: nonlinear, the group delay at DC
    /// and its largest stray over the passband; near-linear, the delay path and the design's
    /// deviation.
    stage_latency latency() const noexcept {
        if constexpr (k_near) {
            const double nominal = static_cast<double>(k_is_decimator ? k_ring[0] : 3 * k_ring[0]);
            return {static_cast<float>(nominal),
                    static_cast<float>(design::delay_deviation / (k_is_decimator ? 3.0 : 1.0))};
        }
        else {
            return {static_cast<float>(design::group_delay_dc / (k_is_decimator ? 3.0 : 1.0)),
                    static_cast<float>(k_is_decimator ? design::deviation_down : design::deviation_up)};
        }
    }

    /// Zero frames after which the state is exactly zero under flush-to-zero: the design's path
    /// frames with path 0's delay, each three inputs and the latches' decimating.
    static constexpr std::size_t tail_frames() noexcept {
        return input_frames(design::flush_path[k_format]);
    }

    /// Zero frames in which the largest pole radius decays by 120 dB: the card's practical tail.
    static constexpr std::size_t practical_tail_frames() noexcept {
        return input_frames(design::practical_path);
    }

    /// After the tail: none in fixed point; in floating point the card's bound.
    static constexpr float flush_residue() noexcept {
        if constexpr (k_fixed) {
            return 0.0f;
        }
        else {
            constexpr bool   cycles    = k_near && Profile::attenuation_db == 120 && Divisor == 1;
            constexpr bool   flushed   = CATENAE_FLUSH_TO_ZERO != 0 && detail::k_subnormal_control<value_type>;
            constexpr double normal    = static_cast<double>(std::numeric_limits<value_type>::min());
            constexpr double subnormal = static_cast<double>(std::numeric_limits<value_type>::denorm_min());
            return flushed ? detail::iir_residue(cycles ? 8.0 : 0.0, normal) : detail::iir_residue(16.0, subnormal);
        }
    }

    /// Multiplies per decimated output (per input interpolating), every path's sections.
    static constexpr std::size_t multiplies() noexcept {
        return rows::k_count;
    }

  private:
    /// The decimator's frames: an output at each third input, the two between latched.
    static std::size_t run_down(state& st, const value_type* x, std::size_t frames, value_type* y) noexcept {
        std::size_t   produced = 0;
        positions     at       = st.at;
        std::uint32_t dphase   = st.dphase;
        for (std::size_t i = 0; i < frames; ++i) {
            const value_type* f = x + i * Ch;
            if (dphase == 0) {
                for (std::size_t c = 0; c < Ch; ++c) {
                    y[produced * Ch + c] = decimate(st, c, at, f[c]);
                }
                advance(at);
                ++produced;
                dphase = 1;
            }
            else {
                for (std::size_t c = 0; c < Ch; ++c) {
                    st.latch[2 * c + (dphase - 1)] = f[c];
                }
                dphase = dphase == 1 ? 2 : 0;
            }
        }
        st.at     = at;
        st.dphase = dphase;
        return produced;
    }

    /// The interpolator's frames: three outputs each.
    static std::size_t run_up(state& st, const value_type* x, std::size_t frames, value_type* y) noexcept {
        positions at = st.at;
        for (std::size_t i = 0; i < frames; ++i) {
            const value_type* f  = x + i * Ch;
            value_type*       y0 = y + 3 * i * Ch;
            for (std::size_t c = 0; c < Ch; ++c) {
                interpolate(st, c, at, f[c], y0 + c);
            }
            advance(at);
        }
        st.at = at;
        return 3 * frames;
    }

    static constexpr std::size_t input_frames(std::size_t path) noexcept {
        const std::size_t p = path + k_ring[0];
        return k_is_decimator ? k_down * (p + 1) : p;
    }

    /// Every ring a path frame on; a stage with none keeps its positions at zero.
    static constexpr void advance(positions& at) noexcept {
        if constexpr (k_rings != 0) {
            for (std::size_t r = 0; r < 3; ++r) {
                at[r] = at[r] + 1 < k_ring[r] ? at[r] + 1 : 0;
            }
        }
        else {
            static_cast<void>(at);
        }
    }

    /// x into ring R of channel c; what entered it the ring's length of path frames before. A
    /// ring of no length passes x.
    template <std::size_t R>
    static value_type delayed(state& st, std::size_t c, const positions& at, value_type x) noexcept {
        if constexpr (k_ring[R] == 0) {
            static_cast<void>(st);
            static_cast<void>(c);
            static_cast<void>(at);
            return x;
        }
        else {
            value_type&      slot = st.ring[c * k_rings + k_ring_at[R] + at[R]];
            const value_type old  = slot;
            slot                  = x;
            return old;
        }
    }

    /// The nonlinear path K of channel c, one path frame on: its first-order sections over its
    /// joints. The path is a template argument so its count of sections is a constant where it runs.
    template <std::size_t K>
    static joint path(state& st, std::size_t c, joint x) noexcept {
        joint* s = st.joints.data() + c * k_joints;
        return detail::allpass1_path<value_type>(rows::k_value.data() + rows::k_offset[K], rows::k_size[K],
                                                 s + rows::k_offset[K] + K, x);
    }

    /// The near-linear path P + 1 of channel c, one path frame on: its allpass in second-order
    /// sections and then its first-order one, its joints s1 then s2.
    template <std::size_t P>
    static joint allpass(state& st, std::size_t c, joint x) noexcept {
        constexpr std::size_t second = P == 0 ? 0 : 2 * rows::k_n2[0];
        constexpr std::size_t first  = P == 0 ? 0 : rows::k_n1[0];
        const auto&           tab    = rows::k_value;
        joint*                s      = st.joints.data() + c * k_joints + (P == 0 ? 0 : 2 * rows::k_half[0]);
        return detail::allpass2_path<value_type>(tab.second.data() + second, rows::k_n2[P], tab.first.data() + first,
                                                 rows::k_n1[P], s, s + rows::k_half[P], x);
    }

    /// One decimated output of channel c, the input x[3k] arriving; the latches hold the two
    /// before it.
    static value_type decimate(state& st, std::size_t c, const positions& at, value_type x) noexcept {
        if constexpr (k_near) {
            const joint p0 = arith::input(delayed<0>(st, c, at, x));
            const joint p1 = allpass<0>(st, c, arith::input(delayed<1>(st, c, at, st.latch[2 * c + 1])));
            const joint p2 = allpass<1>(st, c, arith::input(delayed<2>(st, c, at, st.latch[2 * c])));
            return arith::output_mean3(p0, p1, p2);
        }
        else {
            static_cast<void>(at);
            const joint p0 = path<0>(st, c, arith::input(x));
            const joint p1 = path<1>(st, c, arith::input(st.latch[2 * c + 1]));
            const joint p2 = path<2>(st, c, arith::input(st.latch[2 * c]));
            return arith::output_mean3(p0, p1, p2);
        }
    }

    /// Channel c's three outputs for the input x, a frame apart at y.
    static void interpolate(state& st, std::size_t c, const positions& at, value_type x, value_type* y) noexcept {
        if constexpr (k_near) {
            y[0]      = delayed<0>(st, c, at, x);
            y[Ch]     = arith::output(allpass<0>(st, c, arith::input(delayed<1>(st, c, at, x))));
            y[2 * Ch] = arith::output(allpass<1>(st, c, arith::input(delayed<2>(st, c, at, x))));
        }
        else {
            static_cast<void>(at);
            const joint in = arith::input(x);
            y[0]           = arith::output(path<0>(st, c, in));
            y[Ch]          = arith::output(path<1>(st, c, in));
            y[2 * Ch]      = arith::output(path<2>(st, c, in));
        }
    }
};


template <typename S, std::size_t Ch, typename Ratio, typename Profile, std::uint32_t Divisor, iir_phase Phase>
struct is_stage<iir_thirdband<S, Ch, Ratio, Profile, Divisor, Phase>> : std::true_type {};

/// Up by 3 through a recursive third-band at a profile and a design divisor.
template <typename S, std::size_t Ch, typename Profile = economy, std::uint32_t Divisor = 1,
          iir_phase Phase = iir_phase::nonlinear>
using iir_up3 = iir_thirdband<S, Ch, ratio_t<3, 1>, Profile, Divisor, Phase>;

/// Down by 3 through a recursive third-band at a profile and a design divisor.
template <typename S, std::size_t Ch, typename Profile = economy, std::uint32_t Divisor = 1,
          iir_phase Phase = iir_phase::nonlinear>
using iir_down3 = iir_thirdband<S, Ch, ratio_t<1, 3>, Profile, Divisor, Phase>;


CATENAE_END_NAMESPACE

#endif // CATENAE_IIR_THIRDBAND_H
