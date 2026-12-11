/// @file dattorro_plate.h
/// @brief The battery's plate: Dattorro's plate reverberator as a stage, a mono input and one of
/// its returns.
//
// Copyright 2026 Timothy Place
//
// J. Dattorro, "Effect Design, Part 1: Reverberator and Other Filters", J. Audio Eng. Soc. 45(9),
// 1997, pp. 660-684: figure 1, tables 1 and 2. Written from the paper and from no code, as a test
// fixture: a reverberator the canceller's rows put in a loop's forward chain, not a stage of the
// library. Its parts are the figure's:
//
//   the input      the paper's (xL + xR) / 2, a mono input itself; a predelay; the bandwidth
//                  filter y = bandwidth x + (1 - bandwidth) y[n - 1]
//   the diffusers  four lattices of 142, 107, 379 and 277 frames, input diffusion 1 on the first
//                  two and 2 on the others
//   the tank       two halves, each a decay diffusion 1 lattice (672 left, 908 right), a delay
//                  (4453, 4217), the damping filter y = (1 - damping) x + damping y[n - 1], a gain
//                  of decay, a decay diffusion 2 lattice (1800, 2656), a delay (3720, 3163) and a
//                  gain of decay into the other half's input, beside the diffused input
//   the outputs    table 2's seven taps a side, each times 0.6
//
// Each lattice is the figure's all-pass, w[n] = x[n] - g w[n - N] and y[n] = w[n - N] + g w[n];
// decay diffusion 1 is the same with g of the other sign, the figure's "note sign". A tap of t
// frames reads what entered its line t frames before the frame, so the first reflections arrive at
// table 2's earliest taps, 266 frames on the left and 353 on the right at the paper's rate. The
// lengths and taps are the paper's at 29761 Hz, scaled to the design's rate and rounded to the
// nearest frame, at least 1; the rings are held for `MaxRate`, and a predelay of up to
// `MaxPredelay` frames.
//
// Two things of the paper are left out. Its modulation of the two decay diffusion 1 lattices
// (EXCURSION, section 1.3.7): with it the plate is not time-invariant, and the rows that read the
// plate measure it by its impulse response, its T30 and the open loop's stable gain from its
// spectrum, which only a time-invariant plate has; the plate these rows replace, MuTap's FAUST
// plate, had no excursion either. And table 1's tie of decay diffusion 2 to decay, decay + 0.15
// within [0.25, 0.50]: the rows vary decay alone, as MuTap's did, and decay diffusion 2 is a
// parameter of its own at the paper's 0.50.

#ifndef CATENAE_TESTS_SUPPORT_CANCELLERS_DATTORRO_PLATE_H
#define CATENAE_TESTS_SUPPORT_CANCELLERS_DATTORRO_PLATE_H

#include <cmath>

#include "catenae/expected.h"
#include "catenae/stage.h"

namespace catenae_test {

    namespace cancellers {

        /// The paper's rate, at which its lengths and taps are given.
        inline constexpr std::uint32_t plate_paper_rate = 29761;

        /// The paper's lengths, frames at 29761 Hz: the four diffusers, the left half's lattice,
        /// delay, lattice and delay, and the right half's.
        inline constexpr std::array<std::uint32_t, 12> plate_paper_lengths = {142,  107, 379,  277,  672,  4453,
                                                                              1800, 3720, 908, 4217, 2656, 3163};


        /// Frames a line of `paper` frames holds at `max_rate`, at least 1.
        constexpr std::size_t plate_capacity(std::size_t paper, std::uint32_t max_rate) noexcept {
            const std::size_t c = (paper * max_rate + plate_paper_rate - 1) / plate_paper_rate;
            return c > 0 ? c : 1;
        }


        /// Where line `i` starts in a plate's buffer at `max_rate`, the predelay's after the rest.
        constexpr std::size_t plate_offset(std::size_t i, std::uint32_t max_rate) noexcept {
            std::size_t at = 0;
            for (std::size_t k = 0; k < i && k < 12; ++k) {
                at += plate_capacity(plate_paper_lengths[k], max_rate);
            }
            return at;
        }


        /// Which of the plate's outputs the stage writes.
        enum class plate_return : std::uint8_t {
            left,  ///< table 2's yL
            right, ///< its yR
            mid,   ///< half their sum
        };


        /// The plate's parameters, table 1's names, at a rate.
        template <typename S>
        struct plate_design {
            std::uint32_t sample_rate;       ///< Hz
            std::uint32_t predelay;          ///< frames
            S             bandwidth;         ///< the input filter's, in (0, 1]
            S             input_diffusion_1; ///< the first two diffusers', in [0, 1)
            S             input_diffusion_2; ///< the other two's, in [0, 1)
            S             decay;             ///< the tank's two gains a half, in [0, 1)
            S             decay_diffusion_1; ///< the tank's first lattices', in [0, 1)
            S             decay_diffusion_2; ///< its second lattices', in [0, 1)
            S             damping;           ///< the tank's filters', in [0, 1)
            plate_return  output;            ///< what the stage writes

            /// Table 1's values at `rate`, no predelay, the left return.
            static constexpr plate_design paper(std::uint32_t rate) noexcept {
                return {rate, 0u, S(0.9995), S(0.75), S(0.625), S(0.5), S(0.7), S(0.5), S(0.0005), plate_return::left};
            }

            /// A copy with this `sample_rate`.
            constexpr plate_design with_sample_rate(std::uint32_t value) const noexcept {
                plate_design d = *this;
                d.sample_rate  = value;
                return d;
            }

            /// A copy with this `predelay`.
            constexpr plate_design with_predelay(std::uint32_t value) const noexcept {
                plate_design d = *this;
                d.predelay     = value;
                return d;
            }

            /// A copy with this `bandwidth`.
            constexpr plate_design with_bandwidth(S value) const noexcept {
                plate_design d = *this;
                d.bandwidth    = value;
                return d;
            }

            /// A copy with this `input_diffusion_1`.
            constexpr plate_design with_input_diffusion_1(S value) const noexcept {
                plate_design d      = *this;
                d.input_diffusion_1 = value;
                return d;
            }

            /// A copy with this `input_diffusion_2`.
            constexpr plate_design with_input_diffusion_2(S value) const noexcept {
                plate_design d      = *this;
                d.input_diffusion_2 = value;
                return d;
            }

            /// A copy with this `decay`.
            constexpr plate_design with_decay(S value) const noexcept {
                plate_design d = *this;
                d.decay        = value;
                return d;
            }

            /// A copy with this `decay_diffusion_1`.
            constexpr plate_design with_decay_diffusion_1(S value) const noexcept {
                plate_design d      = *this;
                d.decay_diffusion_1 = value;
                return d;
            }

            /// A copy with this `decay_diffusion_2`.
            constexpr plate_design with_decay_diffusion_2(S value) const noexcept {
                plate_design d      = *this;
                d.decay_diffusion_2 = value;
                return d;
            }

            /// A copy with this `damping`.
            constexpr plate_design with_damping(S value) const noexcept {
                plate_design d = *this;
                d.damping      = value;
                return d;
            }

            /// A copy with this `output`.
            constexpr plate_design with_output(plate_return value) const noexcept {
                plate_design d = *this;
                d.output       = value;
                return d;
            }
        };


        /// The plate (the file's comment) on a `port<S, 1>`, frame by frame, in place, at rest at
        /// zero, its rings held for rates up to `MaxRate` and a predelay of up to `MaxPredelay`
        /// frames.
        template <typename S, std::uint32_t MaxRate = 48000, std::uint32_t MaxPredelay = 0>
        class dattorro_plate : public catenae::one_to_one {
          public:
            static_assert(std::is_floating_point<S>::value, "the plate runs in float or double");
            static_assert(MaxRate > 0 && MaxRate <= 192000, "the plate's rings are held for up to 192 kHz");

            using input_port                        = catenae::port<S, 1>; ///< the input
            using output_port                       = catenae::port<S, 1>; ///< the return
            using design_type                       = plate_design<S>;     ///< what it is configured with
            static constexpr bool is_in_place       = true;
            static constexpr bool has_exact_latency = false; ///< a reverberator has none
            static constexpr bool rests_at_zero     = true;

            /// The lines: the four diffusers, the left half's lattice, delay, lattice and delay,
            /// the right half's, and the predelay last.
            static constexpr std::size_t lines = 13;

            /// The buffer's frames: every line at `MaxRate` and the predelay.
            static constexpr std::size_t buffer_frames = plate_offset(12, MaxRate) + MaxPredelay;

            /// What an instance remembers.
            struct state {
                std::array<S, buffer_frames>     buffer;    ///< the lines end to end
                std::array<std::uint32_t, lines> at;        ///< each line's oldest frame
                S                                bandwidth; ///< the input filter's last output
                std::array<S, 2>                 damping;   ///< each half's filter's last output
            };

            using workspace = catenae::no_workspace;

            /// The plate of `design`; a rate past `MaxRate` holds its lines at `MaxRate`'s, and a
            /// predelay past `MaxPredelay` at that (`make()` refuses both).
            explicit constexpr dattorro_plate(const design_type& design) noexcept
            : m_design(design) {
                configure();
            }

            /// The plate of `design`, or out of range where a parameter is outside its range or
            /// the rate or the predelay outside what the plate holds.
            static catenae::expected<dattorro_plate, catenae::status> make(const design_type& design) noexcept {
                const auto unit = [](S v) {
                    return v >= S(0) && v < S(1);
                };
                if (design.sample_rate == 0 || design.sample_rate > MaxRate || design.predelay > MaxPredelay
                    || !(design.bandwidth > S(0) && design.bandwidth <= S(1)) || !unit(design.input_diffusion_1)
                    || !unit(design.input_diffusion_2) || !unit(design.decay) || !unit(design.decay_diffusion_1)
                    || !unit(design.decay_diffusion_2) || !unit(design.damping)) {
                    return catenae::unexpected(catenae::status::out_of_range);
                }
                return dattorro_plate(design);
            }

            /// Its design.
            constexpr const design_type& design() const noexcept {
                return m_design;
            }

            /// A new design, between calls: a ring that shortens starts again at its first frame.
            constexpr void set_design(const design_type& design) noexcept {
                m_design = design;
                configure();
            }

            /// Line `i`'s frames at the design's rate.
            constexpr std::uint32_t length(std::size_t i) const noexcept {
                return m_length[i];
            }

            /// Output tap `k`'s frames at the design's rate: table 2's left seven, then its right.
            constexpr std::uint32_t tap(std::size_t k) const noexcept {
                return m_tap[k];
            }

            /// The input's return, frame by frame.
            std::size_t run(state& st, workspace&, catenae::span<const S> in, catenae::span<S> out) const noexcept {
                for (std::size_t i = 0; i < lines; ++i) {
                    if (st.at[i] >= m_length[i]) {
                        st.at[i] = 0;
                    }
                }
                const S id1 = m_design.input_diffusion_1;
                const S id2 = m_design.input_diffusion_2;
                const S dd1 = m_design.decay_diffusion_1;
                const S dd2 = m_design.decay_diffusion_2;
                const S dec = m_design.decay;
                const S bw  = m_design.bandwidth;
                const S bw1 = S(1) - m_design.bandwidth;
                const S dm  = m_design.damping;
                const S dm1 = S(1) - m_design.damping;
                for (std::size_t f = 0; f < in.size(); ++f) {
                    S x = in[f];
                    if (m_length[12] > 0) {
                        x = delay(st, 12, x);
                    }
                    st.bandwidth = bw * x + bw1 * st.bandwidth;
                    S d          = lattice(st, 0, st.bandwidth, id1);
                    d            = lattice(st, 1, d, id1);
                    d            = lattice(st, 2, d, id2);
                    d            = lattice(st, 3, d, id2);
                    // Table 2's taps, before the tank's writes of this frame.
                    S y[2] = {S(0), S(0)};
                    for (std::size_t side = 0; side < 2; ++side) {
                        for (std::size_t k = 0; k < 7; ++k) {
                            const std::size_t t = side * 7 + k;
                            const S           v = tapped(st, tap_line[t], m_tap[t]);
                            y[side]             = tap_sign[t] > 0 ? y[side] + v : y[side] - v;
                        }
                    }
                    const S from_right = oldest(st, 11);
                    const S from_left  = oldest(st, 7);
                    // The left half.
                    S l           = lattice(st, 4, d + dec * from_right, -dd1);
                    l             = delay(st, 5, l);
                    st.damping[0] = dm1 * l + dm * st.damping[0];
                    l             = lattice(st, 6, dec * st.damping[0], dd2);
                    static_cast<void>(delay(st, 7, l));
                    // The right half.
                    S r           = lattice(st, 8, d + dec * from_left, -dd1);
                    r             = delay(st, 9, r);
                    st.damping[1] = dm1 * r + dm * st.damping[1];
                    r             = lattice(st, 10, dec * st.damping[1], dd2);
                    static_cast<void>(delay(st, 11, r));
                    const S yl = S(0.6) * y[0];
                    const S yr = S(0.6) * y[1];
                    if (m_design.output == plate_return::left) {
                        out[f] = yl;
                    }
                    else if (m_design.output == plate_return::right) {
                        out[f] = yr;
                    }
                    else {
                        out[f] = S(0.5) * (yl + yr);
                    }
                }
                return in.size();
            }

            /// None: a reverberator's output has no delay to align by.
            static constexpr catenae::stage_latency latency() noexcept {
                return {0.0f, 0.0f};
            }

            /// The frames until a full-scale input has fallen below float's smallest normal value.
            std::size_t tail_frames() const noexcept {
                return frames_to(20.0 * std::log10(1.0 / static_cast<double>(std::numeric_limits<float>::min())));
            }

            /// The frames until it has fallen 120 dB.
            std::size_t practical_tail_frames() const noexcept {
                return frames_to(120.0);
            }

            /// A recursion in floating point keeps what rounding leaves: float's smallest normal
            /// value states that it does.
            static constexpr float flush_residue() noexcept {
                return std::numeric_limits<float>::min();
            }

          private:
            /// Table 2: each tap's line and sign, the left seven and then the right.
            static constexpr std::array<std::uint8_t, 14> tap_line = {9, 9, 10, 11, 5, 6, 7, 5, 5, 6, 7, 9, 10, 11};
            static constexpr std::array<std::int8_t, 14>  tap_sign = {1, 1, -1, 1, -1, -1, -1, 1, 1, -1, 1, -1, -1, -1};
            static constexpr std::array<std::uint32_t, 14> paper_taps = {266,  2974, 1913, 1996, 1990, 187, 1066,
                                                                         353, 3627, 1228, 2673, 2111, 335, 121};

            /// `paper` frames at the paper's rate, at the design's, rounded, between 1 and `most`.
            constexpr std::uint32_t scaled(std::uint32_t paper, std::size_t most) const noexcept {
                const std::uint64_t n = (2u * std::uint64_t{paper} * m_design.sample_rate + plate_paper_rate)
                                        / (2u * std::uint64_t{plate_paper_rate});
                const std::uint64_t at_least = n > 0 ? n : 1;
                return static_cast<std::uint32_t>(at_least < most ? at_least : most);
            }

            constexpr void configure() noexcept {
                for (std::size_t i = 0; i < 12; ++i) {
                    m_length[i] = scaled(plate_paper_lengths[i], plate_capacity(plate_paper_lengths[i], MaxRate));
                }
                m_length[12] = m_design.predelay < MaxPredelay ? m_design.predelay : MaxPredelay;
                for (std::size_t k = 0; k < 14; ++k) {
                    m_tap[k] = scaled(paper_taps[k], m_length[tap_line[k]]);
                }
            }

            /// Line i's oldest frame.
            static S oldest(const state& st, std::size_t i) noexcept {
                return st.buffer[plate_offset(i, MaxRate) + st.at[i]];
            }

            /// What entered line i t frames before this frame, 1 <= t <= its length.
            S tapped(const state& st, std::size_t i, std::uint32_t t) const noexcept {
                const std::uint32_t n  = m_length[i];
                const std::uint32_t at = st.at[i] >= t ? st.at[i] - t : st.at[i] + n - t;
                return st.buffer[plate_offset(i, MaxRate) + at];
            }

            /// x into line i, its oldest frame out.
            S delay(state& st, std::size_t i, S x) const noexcept {
                S&      slot = st.buffer[plate_offset(i, MaxRate) + st.at[i]];
                const S y    = slot;
                slot         = x;
                st.at[i]     = st.at[i] + 1 == m_length[i] ? 0 : st.at[i] + 1;
                return y;
            }

            /// x through the lattice of line i and gain g.
            S lattice(state& st, std::size_t i, S x, S g) const noexcept {
                S&      slot = st.buffer[plate_offset(i, MaxRate) + st.at[i]];
                const S late = slot;
                const S w    = x - g * late;
                slot         = w;
                st.at[i]     = st.at[i] + 1 == m_length[i] ? 0 : st.at[i] + 1;
                return late + g * w;
            }

            /// Frames until the plate has fallen `db` from a full-scale input: the predelay, the
            /// input filter's and each diffuser's own decay, and the tank's loop, the longest a
            /// pass takes (the delays, each lattice's N (1 + |g|) / (1 - |g|) and each damping
            /// filter's delay at DC) over the dB a pass loses (four gains of decay).
            std::size_t frames_to(double db) const noexcept {
                const auto ring = [db](double n, double g) {
                    const double a = std::fabs(g);
                    return a > 0.0 ? n + n * db / (20.0 * std::log10(1.0 / a)) : n;
                };
                const auto pole = [db](double p) {
                    return p > 0.0 && p < 1.0 ? db / (20.0 * std::log10(1.0 / p)) : 0.0;
                };
                const double id1 = static_cast<double>(m_design.input_diffusion_1);
                const double id2 = static_cast<double>(m_design.input_diffusion_2);
                const double dd1 = static_cast<double>(m_design.decay_diffusion_1);
                const double dd2 = static_cast<double>(m_design.decay_diffusion_2);
                const double dm  = static_cast<double>(m_design.damping);
                const double dec = static_cast<double>(m_design.decay);
                double       pre = static_cast<double>(m_length[12]) + pole(1.0 - static_cast<double>(m_design.bandwidth));
                pre += ring(m_length[0], id1) + ring(m_length[1], id1) + ring(m_length[2], id2) + ring(m_length[3], id2);
                const auto spread = [](double n, double g) {
                    const double a = std::fabs(g);
                    return n * (1.0 + a) / (1.0 - a);
                };
                const double pass = spread(m_length[4], dd1) + m_length[5] + spread(m_length[6], dd2) + m_length[7]
                                    + spread(m_length[8], dd1) + m_length[9] + spread(m_length[10], dd2) + m_length[11]
                                    + 2.0 * dm / (1.0 - dm);
                double tank = pass;
                if (dec > 0.0) {
                    tank += pass * db / (80.0 * std::log10(1.0 / dec));
                }
                const double own = std::max(ring(m_length[4], dd1) + ring(m_length[6], dd2),
                                            ring(m_length[8], dd1) + ring(m_length[10], dd2));
                return static_cast<std::size_t>(std::ceil(pre + std::max(tank, own)));
            }

            design_type                        m_design;
            std::array<std::uint32_t, lines>   m_length{};
            std::array<std::uint32_t, 14>      m_tap{};
        };

    } // namespace cancellers

} // namespace catenae_test


namespace catenae {

    template <typename S, std::uint32_t MaxRate, std::uint32_t MaxPredelay>
    struct is_stage<catenae_test::cancellers::dattorro_plate<S, MaxRate, MaxPredelay>> : std::true_type {};

} // namespace catenae

#endif // CATENAE_TESTS_SUPPORT_CANCELLERS_DATTORRO_PLATE_H
