/// @file bridge.h
/// @brief `bridge`: the synchronous 44.1 <-> 48 kHz stage, L/M 160/147 or 147/160, its filter a
/// profile's generated design (`bridge_tables.h`), SampleRateTap's bridge as a stage.
///
/// | Contract   |                                                                              |
/// |------------|------------------------------------------------------------------------------|
/// | Ports      | `port<S, Ch>` in and out                                                     |
/// | Ratio      | `ratio_t<160, 147>` (44.1 to 48 kHz) or `ratio_t<147, 160>` (48 to 44.1 kHz), |
/// |            | nothing else; the ratio is the type, never a rate (D12): the same type runs  |
/// |            | 88.2 to 96 kHz and 176.4 to 192 kHz                                          |
/// | Profile    | `super_economy`, `economy` (the default), `balanced`, `transparent`: the     |
/// |            | design `bridge_design<L, M, T, A>` of the profile's T and A                  |
/// |            | (`catenae/detail/bridge_pins.h`), a type, so the configuration is empty (D54) |
/// | Machine    | the L-phase machine: output n dots phase (n M) mod L against the T newest    |
/// |            | inputs, y[n] = sum_k x[floor(n M / L) - k] h[(n M mod L) + k L], x[< 0] = 0   |
/// | Rows       | the design's stored half, ceil(L / 2) rows of T taps, tap-reversed, built at |
/// |            | compile time; phase p >= ceil(L / 2) is row L - 1 - p read backward; Q15 and |
/// |            | Q31 by DspTap's row-sum-preserving quantization of each stored row, so every |
/// |            | phase sums to the format's unity exactly; float the rows rounded once         |
/// | Sum        | double and fixed point: the traits' mac chain over the window, oldest sample |
/// |            | first, one rounding (SampleRateTap's, bit for bit); float: four partial sums, |
/// |            | s_m over the taps t = m mod 4, then (s0 + s1) + (s2 + s3) (D36)               |
/// | State      | a history line a channel of T + `Slack` frames (64, SampleRateTap's, unless  |
/// |            | named; 0 too: a line slides back every Slack + 1 appends), where they end,   |
/// |            | the schedule position and the pending gap                                    |
/// | Reset      | each line a row of silence, the pre-advance pending (PLAN.md 12)             |
/// | Arrival    | input group M, no shortfall, a lead of (M - 1) / M, output quantum 1; n      |
/// |            | frames from rest write ceil(n L / M)                                         |
/// | Latency    | exactly (L T - 1) / (2 M) output frames, a constant of the type (D39)        |
/// | Tail       | T frames (SampleRateTap's flush feeds T zeros); no residue                   |
/// | Formats    | float, double, q15, q31, Q4.27 (Q31's arithmetic on the same words)           |
/// | Method     | SampleRateTap's bridge at 4496888 (NOTICE.md): its design, its symmetry-     |
/// |            | halved phase table, its schedule and walk, as a stage with a plain state      |
/// | Rationale  | D12, D35, D36, D37, D39, D54, PLAN.md 3.3, 12                                 |
///
/// @req{CAT-BRIDGE-001} The machine is the formula its card writes: in double bit for bit against
/// the reference summed in the card's order over the full table, in each direction, every channel
/// alike; float within its stated floor of double; and the same bits for any chunking.
/// @req{CAT-BRIDGE-002} The rows are the design's stored half, each upper phase its partner's row
/// reversed; in Q15 and Q31 every phase sums to the format's unity exactly, and full-scale DC comes
/// out at full scale.
/// @req{CAT-BRIDGE-003} The arrival numbers, the counts from every state and from rest, the exact
/// latency (L T - 1) / (2 M) and the tail are the card's, and an impulse's response is centred on
/// the latency.
/// @req{CAT-BRIDGE-004} Only the two ratios and the four profiles compile; each refusal names its
/// reason.
/// @req{CAT-BRIDGE-005} In each direction at every profile the stage is SampleRateTap's converter
/// at 4496888: double, Q15 and Q31 bit for bit through the run and its flush, Q4.27 Q31's words,
/// float within its measured floor of double; and any slack gives the same bits as its 64.
/// @req{CAT-BRIDGE-006} In each direction at every profile the stage is scipy's upfirdn over the
/// design written from the published math, in float and double within their measured floors.
/// @req{CAT-BRIDGE-007} At economy, in each direction, the stage agrees on every phase of its
/// superblock with the asynchronous converter's resampler at the pinned rate M / L over the same
/// prototype (SampleRateTap's cross-validation): within 3e-5 going down and 8e-5 going up.
// Copyright 2026 Timothy Place and the catenae contributors
#ifndef CATENAE_BRIDGE_H
#define CATENAE_BRIDGE_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <type_traits>
#include <utility>

#include "catenae/bridge_tables.h"
#include "catenae/chain.h" // so that a | b composes what this header declares
#include "catenae/check.h"
#include "catenae/detail/abi.h"
#include "catenae/detail/bridge_pins.h"
#include "catenae/port.h"
#include "catenae/profile.h"
#include "catenae/ratio.h"
#include "catenae/resample.h"
#include "catenae/sample_format.h"
#include "catenae/sample_traits.h"
#include "catenae/span.h"
#include "catenae/stage_traits.h"

namespace catenae {
    inline namespace CATENAE_ABI {
        namespace detail {

            template <typename Profile>
            inline constexpr bool k_not_a_bridge_profile = false;

            /// A profile's bridge numbers (catenae/detail/bridge_pins.h).
            template <typename Profile>
            struct bridge_pins_of {
                static_assert(k_not_a_bridge_profile<Profile>,
                              "catenae: a profile is super_economy, economy, balanced or transparent");
            };
            template <>
            struct bridge_pins_of<super_economy> {
                static constexpr const bridge_profile_pins& value = k_super_economy_bridge; ///< its pins
            };
            template <>
            struct bridge_pins_of<economy> {
                static constexpr const bridge_profile_pins& value = k_economy_bridge; ///< its pins
            };
            template <>
            struct bridge_pins_of<balanced> {
                static constexpr const bridge_profile_pins& value = k_balanced_bridge; ///< its pins
            };
            template <>
            struct bridge_pins_of<transparent> {
                static constexpr const bridge_profile_pins& value = k_transparent_bridge; ///< its pins
            };

            /// A bridge's ratio, checked: 160/147 or 147/160 and nothing else.
            template <typename Ratio>
            struct bridge_ratio {
                static_assert(std::is_same<Ratio, typename Ratio::type>::value,
                              "catenae: a bridge's ratio is a ratio_t in lowest terms");
                static_assert((Ratio::up == 160 && Ratio::down == 147) || (Ratio::up == 147 && Ratio::down == 160),
                              "catenae: a bridge's ratio is ratio_t<160, 147> (44.1 to 48 kHz) or ratio_t<147, 160> "
                              "(48 to 44.1 kHz)");
                static constexpr std::size_t k_up    = Ratio::up;   ///< L
                static constexpr std::size_t k_down  = Ratio::down; ///< M
                static constexpr bool        k_is_up = k_up > k_down;
            };

            /// The design a profile names in a direction.
            template <typename Ratio, typename Profile>
            struct bridge_design_of {
                using ratio_traits                               = bridge_ratio<Ratio>;
                static constexpr const bridge_profile_pins& pins = bridge_pins_of<Profile>::value;
                /// T, the profile's taps per phase in this direction.
                static constexpr std::size_t k_taps = ratio_traits::k_is_up ? pins.taps_up : pins.taps_down;
                /// The design.
                using type = bridge_design<ratio_traits::k_up, ratio_traits::k_down, k_taps, pins.attenuation_db>;
            };

            /// A bridge's stored rows in the storage word V: each the design's row, quantized alone.
            template <typename V, typename Design>
            struct bridge_table {
                using value_type = V;
                using coeff      = typename sample_traits<value_type>::coeff;
                static constexpr std::size_t                       k_row_len = Design::taps_per_phase;
                std::array<coeff, Design::stored_rows * k_row_len> rows; ///< oldest tap first
            };

            /// One stored row in the storage word V by DspTap's row-sum-preserving quantization (the
            /// floating formats round each tap once): a constant of its own, so that no one constant
            /// evaluation quantizes a whole table (Clang's limit is about a million steps).
            template <typename V, typename Design, std::size_t Row>
            struct bridge_row {
                using coeff                                             = typename sample_traits<V>::coeff;
                static constexpr std::size_t                  k_row_len = Design::taps_per_phase;
                static constexpr std::array<coeff, k_row_len> make() noexcept {
                    std::array<double, k_row_len> row{};
                    std::array<coeff, k_row_len>  q{};
                    for (std::size_t k = 0; k < k_row_len; ++k) {
                        row[k] = Design::rows[Row * k_row_len + k];
                    }
                    quantize_row<V, k_row_len>(row, k_row_len, q);
                    return q;
                }
                static constexpr std::array<coeff, k_row_len> k_value = make(); ///< the row
            };

            /// Copies one quantized row into its place in the table.
            template <typename V, typename Design, std::size_t Row>
            constexpr void place_bridge_row(bridge_table<V, Design>& t) noexcept {
                constexpr std::size_t len = Design::taps_per_phase;
                for (std::size_t k = 0; k < len; ++k) {
                    t.rows[Row * len + k] = bridge_row<V, Design, Row>::k_value[k];
                }
            }

            /// SampleRateTap's phase table at compile time, its rows gathered.
            template <typename V, typename Design, std::size_t... Row>
            constexpr bridge_table<V, Design> make_bridge_table(std::index_sequence<Row...>) noexcept {
                bridge_table<V, Design> t{};
                (place_bridge_row<V, Design, Row>(t), ...);
                return t;
            }

            /// A bridge's rows, a constant of its type: in ROM once per storage word and design (Q4.27
            /// and Q31 share theirs).
            template <typename V, typename Design>
            struct bridge_rows {
                static constexpr bridge_table<V, Design> k_value =
                    make_bridge_table<V, Design>(std::make_index_sequence<Design::stored_rows>{});
            };

            /// acc and the mac chain of a row read backward against a window (DspTap's
            /// dot_row_reversed without its rounding): double and the fixed formats.
            template <typename T>
            inline typename sample_traits<T>::accum row_mac_reversed(typename sample_traits<T>::accum        acc,
                                                                     const typename sample_traits<T>::coeff* row,
                                                                     const T* w, std::size_t n) noexcept {
                for (std::size_t t = 0; t < n; ++t) {
                    acc = sample_traits<T>::mac(acc, w[t], row[n - 1 - t]);
                }
                return acc;
            }

            /// A row read backward against a window into four partial sums, s_m over the taps
            /// t = m mod 4: float.
            inline void row_partial_reversed(float (&s)[4], const float* row, const float* w, std::size_t n) noexcept {
                std::size_t t = 0;
                for (; t + 4 <= n; t += 4) {
                    s[0] += row[n - 1 - t] * w[t];
                    s[1] += row[n - 2 - t] * w[t + 1];
                    s[2] += row[n - 3 - t] * w[t + 2];
                    s[3] += row[n - 4 - t] * w[t + 3];
                }
                for (std::size_t m = 0; t < n; ++t, ++m) {
                    s[m] += row[n - 1 - t] * w[t];
                }
            }

        } // namespace detail

        /// @brief The synchronous 44.1 <-> 48 kHz stage at `Ratio` over a `port<S, Ch>`, its filter
        /// `Profile`'s design in that direction, each history line `Slack` frames longer than a row
        /// (SampleRateTap's 64 unless named).
        template <typename S, std::size_t Ch, typename Ratio, typename Profile = economy, std::size_t Slack = 64>
        class basic_bridge {
            static_assert(Ch >= 1, "catenae: a bridge has at least one channel");
            static_assert(std::is_same<S, float>::value || std::is_same<S, double>::value || std::is_same<S, q15>::value
                              || std::is_same<S, q31>::value || std::is_same<S, q4_27>::value,
                          "catenae: a bridge is float, double, q15, q31 or q4_27");
            static_assert(is_profile_v<Profile>,
                          "catenae: a profile is super_economy, economy, balanced or transparent");
            using ratio_traits = detail::bridge_ratio<Ratio>;
            using design_of    = detail::bridge_design_of<Ratio, Profile>;
            using value_type   = storage_t<S>;
            using traits       = sample_traits<value_type>;
            using coeff        = typename traits::coeff;
            using rows         = detail::bridge_rows<storage_t<S>, typename design_of::type>; ///< Q4.27 shares Q31's
            static constexpr std::size_t k_up      = ratio_traits::k_up;
            static constexpr std::size_t k_down    = ratio_traits::k_down;
            static constexpr std::size_t k_row_len = design_of::type::taps_per_phase;
            static constexpr std::size_t k_stored  = design_of::type::stored_rows;
            static constexpr std::size_t k_slack   = Slack; ///< frames a line holds past a row
            static constexpr std::size_t k_cap     = k_row_len + k_slack;
            static_assert(k_cap <= std::numeric_limits<std::uint32_t>::max(),
                          "catenae: a bridge's history line holds at most 2^32 - 1 frames");

          public:
            using input_port  = port<S, Ch>;              ///< what it reads
            using output_port = port<S, Ch>;              ///< what it writes
            using design      = typename design_of::type; ///< the filter: a type, its rows a constant
            using profile     = Profile;                  ///< the profile it was named for

            static constexpr ratio       rate_ratio  = Ratio::value; ///< L/M
            static constexpr std::size_t input_group = k_down;       ///< M frames write exactly L
            /// Never behind: a group writes when its first frame arrives (PLAN.md 12).
            static constexpr ratio max_shortfall{0, 1};
            /// Up to (M - 1)/M ahead: one frame in from rest writes one out.
            static constexpr ratio max_lead{static_cast<std::uint32_t>(k_down - 1), static_cast<std::uint32_t>(k_down)};
            static constexpr std::size_t output_quantum    = 1; ///< single frames
            static constexpr bool        is_in_place       = false;
            static constexpr bool        has_exact_latency = true;
            /// (L T - 1)/2 samples at the composite rate: (L T - 1)/(2 M) output frames.
            static constexpr ratio exact_latency =
                reduce(ratio{static_cast<std::uint32_t>(k_up * k_row_len - 1), static_cast<std::uint32_t>(2 * k_down)});

            /// Everything one instance remembers. Channel c's line is hist[c cap ...], planar
            /// inside and interleaved at the ports.
            struct state {
                std::array<value_type, Ch * k_cap> hist;    ///< the history lines
                std::uint32_t                      end;     ///< newest sample + 1
                std::uint32_t                      pos;     ///< superblock position in [0, L)
                std::uint32_t                      pending; ///< inputs before the next output
            };
            using workspace = no_workspace; ///< nothing

            /// Each line a row of silence and the pre-advance pending: the next frame writes.
            void reset(state& st) const noexcept {
                st.hist.fill(traits::silence());
                st.end     = static_cast<std::uint32_t>(k_row_len);
                st.pos     = 0;
                st.pending = 1;
            }

            /// Consumes every input frame and writes outputs_for(frames) frames.
            std::size_t run(state& st, workspace&, span<const value_type> in, span<value_type> out) const noexcept {
                const std::size_t frames = in.size() / Ch;
                const std::size_t total  = outputs_for(st, frames);
                if constexpr (detail::k_audit_level) {
                    detail::check_audit(out.size() >= total * Ch, check::index_out_of_range);
                    detail::check_audit(st.pos < k_up && st.end >= k_row_len && st.end <= k_cap, check::invariant);
                }
                const value_type* x   = in.data();
                value_type*       y   = out.data();
                std::size_t       fed = 0;
                for (std::size_t produced = 0; produced < total; ++produced) {
                    while (st.pending != 0) { // never outruns the input: total is exact
                        append(st, x + fed * Ch);
                        ++fed;
                        --st.pending;
                    }
                    emit(st, y + produced * Ch);
                }
                while (fed < frames) { // what is left is fewer than the next gap
                    append(st, x + fed * Ch);
                    ++fed;
                    --st.pending;
                }
                return total;
            }

            /// Exactly what the next n frames write, from the schedule position.
            static constexpr std::size_t outputs_for(const state& st, std::size_t n) noexcept {
                if (n < st.pending) {
                    return 0;
                }
                const std::size_t base = st.pos * k_down / k_up;
                const std::size_t a    = n - st.pending;
                return (k_up * (base + a + 1) - 1) / k_down - st.pos + 1;
            }
            /// The smallest n with outputs_for(n) >= k.
            static constexpr std::size_t frames_needed(const state& st, std::size_t k) noexcept {
                if (k == 0) {
                    return 0;
                }
                const std::size_t p = st.pos;
                return st.pending + (p + k - 1) * k_down / k_up - p * k_down / k_up;
            }
            /// ceil(n L / M): from any state, n frames write no more.
            static constexpr std::size_t max_outputs_for(std::size_t n) noexcept {
                return (n * k_up + k_down - 1) / k_down;
            }
            /// From rest the first frame of a group writes: ceil(n L / M).
            static constexpr std::size_t outputs_from_rest(std::size_t n) noexcept { return max_outputs_for(n); }
            /// The exact latency, no deviation.
            stage_latency latency() const noexcept {
                return {static_cast<float>(exact_latency.up) / static_cast<float>(exact_latency.down), 0.0f};
            }
            /// T, SampleRateTap's flush.
            std::size_t tail_frames() const noexcept { return k_row_len; }
            /// The same: an FIR's output is silence after it.
            std::size_t practical_tail_frames() const noexcept { return tail_frames(); }
            /// None.
            float flush_residue() const noexcept { return 0.0f; }

            /// Phase p's tap t in storage order (t = 0 the oldest sample's), an upper phase read
            /// from its partner's row backward.
            static constexpr coeff coefficient(std::size_t p, std::size_t t) noexcept {
                return p < k_stored ? rows::k_value.rows[p * k_row_len + t]
                                    : rows::k_value.rows[(k_up - 1 - p) * k_row_len + (k_row_len - 1 - t)];
            }
            /// T, taps a phase.
            static constexpr std::size_t row_length() noexcept { return k_row_len; }
            /// ceil(L / 2), the rows held.
            static constexpr std::size_t stored_rows() noexcept { return k_stored; }
            /// The multiplies an output costs, over a superblock of L outputs: T each.
            static constexpr std::size_t macs_per_superblock() noexcept { return k_up * k_row_len; }

          private:
            static value_type*       line(state& st, std::size_t c) noexcept { return st.hist.data() + c * k_cap; }
            static const value_type* line(const state& st, std::size_t c) noexcept {
                return st.hist.data() + c * k_cap;
            }

            /// Slides the newest T - 1 samples to the front of every channel's line.
            static void compact(state& st) noexcept {
                constexpr std::size_t keep = k_row_len - 1;
                for (std::size_t c = 0; c < Ch; ++c) {
                    value_type* l = line(st, c);
                    std::memmove(l, l + (st.end - keep), keep * sizeof(value_type));
                }
                st.end = static_cast<std::uint32_t>(keep);
            }

            /// Appends one interleaved frame to the history.
            static void append(state& st, const value_type* frame) noexcept {
                if (st.end == k_cap) {
                    compact(st);
                }
                for (std::size_t c = 0; c < Ch; ++c) {
                    line(st, c)[st.end] = frame[c];
                }
                ++st.end;
            }

            /// One output frame at the current position; advances the schedule.
            static void emit(state& st, value_type* out) noexcept {
                const detail::resample_step step   = detail::resample_schedule<k_up, k_down>::k_steps[st.pos];
                const bool                  mirror = step.phase >= k_stored;
                const coeff*                row =
                    rows::k_value.rows.data() + (mirror ? k_up - 1 - step.phase : step.phase) * k_row_len;
                for (std::size_t c = 0; c < Ch; ++c) {
                    const value_type* w = line(st, c) + st.end - k_row_len;
                    if constexpr (std::is_same<value_type, float>::value) {
                        float s[4] = {0.0f, 0.0f, 0.0f, 0.0f};
                        if (mirror) {
                            detail::row_partial_reversed(s, row, w, k_row_len);
                        }
                        else {
                            detail::row_partial(s, row, w, k_row_len);
                        }
                        out[c] = (s[0] + s[1]) + (s[2] + s[3]);
                    }
                    else {
                        const typename traits::accum acc =
                            mirror ? detail::row_mac_reversed<value_type>(typename traits::accum{}, row, w, k_row_len)
                                   : detail::row_mac<value_type>(typename traits::accum{}, row, w, k_row_len);
                        out[c] = traits::finalize(acc);
                    }
                }
                st.pending = step.advance;
                st.pos     = st.pos + 1 == k_up ? 0 : st.pos + 1;
            }
        };

        template <std::size_t Ch, typename Ratio, typename Profile = economy>
        using bridge = basic_bridge<float, Ch, Ratio, Profile>; ///< in float (D24)
        template <std::size_t Ch, typename Ratio, typename Profile = economy>
        using bridge_f64 = basic_bridge<double, Ch, Ratio, Profile>; ///< in double
        template <std::size_t Ch, typename Ratio, typename Profile = economy>
        using bridge_q15 = basic_bridge<q15, Ch, Ratio, Profile>; ///< in Q15
        template <std::size_t Ch, typename Ratio, typename Profile = economy>
        using bridge_q31 = basic_bridge<q31, Ch, Ratio, Profile>; ///< in Q31
        template <std::size_t Ch, typename Ratio, typename Profile = economy>
        using bridge_q4_27 = basic_bridge<q4_27, Ch, Ratio, Profile>; ///< in Q4.27

        /// @brief 44.1 to 48 kHz (and 88.2 to 96, 176.4 to 192): L/M = 160/147.
        template <typename S, std::size_t Ch, typename Profile = economy, std::size_t Slack = 64>
        using basic_bridge_to_48k = basic_bridge<S, Ch, ratio_t<160, 147>, Profile, Slack>;
        template <std::size_t Ch, typename Profile = economy>
        using bridge_to_48k = basic_bridge_to_48k<float, Ch, Profile>; ///< up, in float
        template <std::size_t Ch, typename Profile = economy>
        using bridge_to_48k_f64 = basic_bridge_to_48k<double, Ch, Profile>; ///< up, in double
        template <std::size_t Ch, typename Profile = economy>
        using bridge_to_48k_q15 = basic_bridge_to_48k<q15, Ch, Profile>; ///< up, in Q15
        template <std::size_t Ch, typename Profile = economy>
        using bridge_to_48k_q31 = basic_bridge_to_48k<q31, Ch, Profile>; ///< up, in Q31
        template <std::size_t Ch, typename Profile = economy>
        using bridge_to_48k_q4_27 = basic_bridge_to_48k<q4_27, Ch, Profile>; ///< up, in Q4.27

        /// @brief 48 to 44.1 kHz (and 96 to 88.2, 192 to 176.4): L/M = 147/160.
        template <typename S, std::size_t Ch, typename Profile = economy, std::size_t Slack = 64>
        using basic_bridge_to_44k1 = basic_bridge<S, Ch, ratio_t<147, 160>, Profile, Slack>;
        template <std::size_t Ch, typename Profile = economy>
        using bridge_to_44k1 = basic_bridge_to_44k1<float, Ch, Profile>; ///< down, in float
        template <std::size_t Ch, typename Profile = economy>
        using bridge_to_44k1_f64 = basic_bridge_to_44k1<double, Ch, Profile>; ///< down, in double
        template <std::size_t Ch, typename Profile = economy>
        using bridge_to_44k1_q15 = basic_bridge_to_44k1<q15, Ch, Profile>; ///< down, in Q15
        template <std::size_t Ch, typename Profile = economy>
        using bridge_to_44k1_q31 = basic_bridge_to_44k1<q31, Ch, Profile>; ///< down, in Q31
        template <std::size_t Ch, typename Profile = economy>
        using bridge_to_44k1_q4_27 = basic_bridge_to_44k1<q4_27, Ch, Profile>; ///< down, in Q4.27

        template <typename S, std::size_t Ch, typename Ratio, typename Profile, std::size_t Slack>
        struct is_stage<basic_bridge<S, Ch, Ratio, Profile, Slack>> : std::true_type {};

    } // namespace CATENAE_ABI
} // namespace catenae

#endif // CATENAE_BRIDGE_H
