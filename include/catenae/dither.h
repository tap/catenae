/// @file dither.h
/// @brief `dither`: triangular (TPDF) noise of one LSB, so a quantization's error is independent of the signal.
///
/// `dither<S, Ch, Bits>` adds triangular (TPDF) noise of one LSB at a target word length of `Bits`
/// to every sample, before the stage that quantizes to it, so that the quantization's error is
/// independent of the signal (Lipshitz, Wannamaker and Vanderkooy, "Quantization and Dither: A
/// Theoretical Survey", JAES 40(5), 1992). Each value is the difference of two independent uniform
/// draws of [0, 1) LSB, an LSB being 2^-(Bits - 1) of full scale, 2^(F - Bits + 1) raw units in a
/// fixed format with F fraction bits. It adds only: the rounding is the next stage's, `convert`'s
/// or `pack`'s, so there is one rounding point. Its draws are xorshift32's, with the triple 13, 17,
/// 5 (Marsaglia, "Xorshift RNGs", J. Stat. Softw. 8(14), 2003), one generator a channel, each
/// started at a word of its own from the seed, which is dither's own unless one is given.
///
/// | Contract   |                                                                                                   |
/// |------------|---------------------------------------------------------------------------------------------------|
/// | Ports      | `port<S, Ch>` in and out                                                                          |
/// | Ratio      | 1:1, in place, input group 1 (frame-synchronous)                                                  |
/// | Configured | `Bits`, the word length the next quantization rounds to, is the type; a seed the configuration    |
/// | Noise      | triangular over (-1, 1) LSB at `Bits`: mean 0, variance 1/6 LSB^2                                 |
/// | State      | the generators; at rest, seeded (`reset`, not zero: xorshift cannot rest at 0)                    |
/// | Workspace  | none                                                                                              |
/// | Latency    | exactly 0                                                                                         |
/// | Tail       | 0 frames                                                                                          |
/// | Formats    | float, double (`Bits` 2 to 24), exact to 2^-24 LSB; q31, Q4.27 (`Bits` 2 to F), exact, saturating |
/// | Limits     | a channel's period, a source that is not cryptographic, two dithers given one seed                |
///
/// Its requirements, @reqref{CAT-DITHER-001} to @reqref{CAT-DITHER-007}, are in
/// `requirements/dither.sdoc`, its three limits @reqref{CAT-DITHER-005} to @reqref{CAT-DITHER-007}.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_DITHER_H
#define CATENAE_DITHER_H

#include "catenae/detail/shift.h"
#include "catenae/stage.h"

CATENAE_BEGIN_NAMESPACE


namespace detail {

    /// The formats dither's battery pins: a stage accepts no other.
    template <typename S>
    inline constexpr bool k_dithers = std::is_same<S, float>::value || std::is_same<S, double>::value
                                      || std::is_same<S, q31>::value || std::is_same<S, q4_27>::value;

} // namespace detail


/// TPDF noise of one LSB at `Bits` bits added to every sample of a `port<S, Ch>`.
template <typename S, std::size_t Ch, int Bits>
class dither : public one_to_one_immediate {
    using traits     = format_traits<S>;
    using value_type = storage_t<S>;
    static_assert(Bits >= 2 && (traits::is_fixed_point ? Bits <= traits::fraction_bits : Bits <= 24),
                  "catenae: dither's target is 2 to 24 bits in float and double, 2 to F in a fixed format");

  public:
    using input_port  = port<S, Ch>; ///< what it reads
    using output_port = port<S, Ch>; ///< what it writes

    static constexpr bool is_in_place = true;

    /// Each channel's generator.
    struct state {
        std::array<std::uint32_t, Ch> generator; ///< xorshift32's word, never 0 once reset
    };

    using workspace = no_workspace; ///< nothing

    /// A dither whose noise starts from `seed`.
    explicit constexpr dither(std::uint32_t seed = k_default_seed) noexcept
    : m_seed(seed) {}

    /// The configured seed.
    constexpr std::uint32_t seed() const noexcept {
        return m_seed;
    }

    /// Each channel's generator at its start.
    void reset(state& st) const noexcept {
        for (std::size_t c = 0; c < Ch; ++c) {
            const std::uint32_t start = m_seed + k_spread * static_cast<std::uint32_t>(c);
            st.generator[c]           = start == 0 ? k_spread : start;
        }
    }

    /// Every sample plus its channel's next noise value.
    std::size_t run(state& st, workspace&, span<const value_type> in, span<value_type> out) const noexcept {
        const std::size_t frames = in.size() / Ch;
        for (std::size_t frame = 0; frame < frames; ++frame) {
            for (std::size_t c = 0; c < Ch; ++c) {
                out[frame * Ch + c] = add_noise(in[frame * Ch + c], st.generator[c]);
            }
        }
        return frames;
    }

  private:
    /// The seed a dither has unless it is given one: its own, so that a default dither and
    /// a default `noise` or `pink_noise` do not draw one sequence.
    static constexpr std::uint32_t k_default_seed = 0x2545F491u;

    /// The spacing of the channels' starting words: 2^32 over the golden ratio.
    static constexpr std::uint32_t k_spread = 0x9E3779B9u;

    /// xorshift32's next word (Marsaglia 2003, the triple 13, 17, 5).
    static std::uint32_t next(std::uint32_t& x) noexcept {
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        return x;
    }

    /// `x` plus one TPDF value: the difference of two uniform draws.
    static value_type add_noise(value_type x, std::uint32_t& generator) noexcept {
        if constexpr (traits::is_fixed_point) {
            // Two uniforms of an LSB in raw units, 2^width of them, their difference.
            constexpr int      width = traits::fraction_bits - Bits + 1;
            const std::int64_t a     = next(generator) >> (32 - width);
            const std::int64_t b     = next(generator) >> (32 - width);
            const std::int64_t sum   = std::int64_t{x} + (a - b);
            return clamp_sat<value_type>(sum);
        }
        else {
            // Two uniforms of 2^24 steps of an LSB; an LSB is 2^-(Bits - 1), so a step is
            // 2^-(23 + Bits). Every value is exact: |a - b| < 2^24.
            constexpr value_type step =
                value_type{1} / static_cast<value_type>(detail::shift_left(std::int64_t{1}, 23 + Bits));
            const auto a = static_cast<std::int32_t>(next(generator) >> 8);
            const auto b = static_cast<std::int32_t>(next(generator) >> 8);
            return x + static_cast<value_type>(a - b) * step;
        }
    }

    std::uint32_t m_seed;
};


template <typename S, std::size_t Ch, int Bits>
struct is_stage<dither<S, Ch, Bits>> : std::bool_constant<detail::k_dithers<S>> {};


CATENAE_END_NAMESPACE

#endif // CATENAE_DITHER_H
