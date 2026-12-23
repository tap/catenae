// The held step: a proposal, not library code (docs/design/taps.md section 5, H17).
//
// Copyright 2026 Timothy Place
//
// Section 5 says the fixed-point step is "saturating". The library's detail::glide_step_fixed is not:
// it moves the read point by `position +/- size` in the int64, and feedback_delay hands it the error
// `position - goal` unsaturated. At the multitap's longest time, 2^31 - 1 frames less the read's
// before, both leave the word under designs drawn at random (`compose search`): a signed overflow on
// the audio path for designs the designer accepts. Inside feedback_delay's own range, a longest time
// of 8,388,607 frames, no drawn run and no run of `compose worst` leaves the word, but a chain of
// designs of rising sigma does, on a line of 20,000 frames and in the library's own stage (the
// model's `search`, undefined.txt, and `compose feedback` under the sanitizer: README.md).
//
// This is detail::glide_step_fixed, copied, with two holds and nothing else changed:
//
//   1. the position moves by detail::glide_moved(position, size, down), as the float glide_step's
//      does, so it is held to the word, [-2^31, 2^31) frames;
//   2. the error is glide_error_held(position, goal): a goal is a time, never negative, so
//      position - goal leaves the word only downward, and there it is the word's least.
//
// What else of the step could leave the word at the multitap's range, and why it is not held:
//
//   - `size`: an unsigned word, at most 2^63 (a speed of the word's least at sigma 0). The library
//     casts it to int64, which at 2^63 is the word's least, and subtracting that overflows; under
//     glide_moved it stays unsigned and no cast is made.
//   - `w = a e 2^sigma`, glide_times_a(mantissa, e, shift - sigma): its 96-bit product is split at
//     32 bits and each part is inside the word for any e, and a 2^sigma is under 0.415 for every
//     glide length (0.0624 at 1 frame, the largest 6.6384/16 as the length grows), so |w| is under
//     0.415 x 2^63 with e held.
//   - `(2 v) + w` and the speed `v - a ((2 v) + w)`: not held, by an argument and by measurement.
//     Write x for |v| / 2^61. A design leaves x at most 1: detail::glide_speed_at holds a speed
//     whose scale widens to 2^61, and a narrowed one is halved or more. One step gives
//     x' <= |1 - 2 a| x + 4 a (a 2^sigma) |e| / 2^63, the two terms adding where the error has the
//     speed's sign. From x = 1 and an error of the whole word that is at most 1 for every length of
//     6 frames or more (0.7864 at 6 frames, 0.9061 at 32, toward 1 as the length grows), so x stays
//     at most 1 and |2 v + w| at most (1/2 + 0.4149) x 2^63 = 0.9149 x 2^63. For 1 to 5 frames one
//     such step can pass 1: 1.2467, 1.3921, 1.1778, 1.2753 and 1.0099. A second cannot follow it:
//     a speed that large moves the point 2^31 frames a frame, to the word's end or from it, where
//     the error has the other sign or is the word's least on both of the two frames; and a design
//     of another scale brings x to 1 or under. So x is at most 1.3921, and 2 v + w at most
//     2 x 1.3921 + 4 x 0.2024 = 3.59 of the word's 4 x 2^61. This is an argument, not a proof.
//     Measured at the multitap's range with this step: over `compose search`'s 3,000 runs the
//     largest |v| is 1.0000 x 2^61 and the largest |2 v + w| 0.9035 x 2^63; `compose worst`, an
//     adversary that may take a new design on every frame, reaches 1.0000 and 0.9149, the first
//     bound itself, and no further. Both watch 2 v, 2 v + w and v - a (2 v + w) on every step, and
//     the undefined-behaviour sanitizer's build runs the search too.
//
// `model.py designer` prints, by sigma, the speed from which 2 v + w first leaves the word under an
// error at the word's end (1.17 x 2^61 at long glides, 1.32 at 16 frames, 1.59 to 1.88 at 1 to 7) and
// the largest speed one step gives from 2^61: under the threshold at every length, so the two holds
// make the step after any design total; that a later step cannot carry a speed on to a threshold is the
// argument above for 1 to 5 frames, and nothing here checks it by machine.
//
// It costs the error's compare and glide_moved's for the position: cost.sh counts them on this
// host, in the ratchet's build. `compose` runs both steps, and every piece says which it ran.
//
// MTF_HOLD_SPEED builds the held step with a third hold, which turns the argument above into a proof:
// the new speed is held to 2^61 in magnitude, as a design taken up holds one (detail::glide_speed_at).
// Then every step starts from |v| <= 2^61 and an error inside the word, so |2 v + w| is at most
// 2^62 + 0.4149 x 2^63 = 0.9149 x 2^63 and the difference v - a (2 v + w) at most 2.66 x 2^61, for
// every glide length. No run of the sketch has a speed past 2^61 (`compose search` and `compose
// worst` count them exactly), so the build with this hold, compose_bounded, prints the digests and
// the states the others print (agree.py), and cost.sh counts what it costs.

#ifndef MTF_HELD_STEP_H
#define MTF_HELD_STEP_H

#include <cstdint>
#include <limits>

#include "catenae/detail/glide.h"

namespace mtf {


/// A point's error from its goal in Q32.32, held to its word. `goal` must not be negative (a time never
/// is; `least + goal` is formed): the difference then leaves the word only downward, and there it is the
/// word's least. Under -2^31 frames below its goal the held error is not the true one, which needs 65
/// bits and which the float step carries whole: `model.py corner` measures the glide there.
CATENAE_ALWAYS_INLINE constexpr std::int64_t glide_error_held(std::int64_t position, std::int64_t goal) noexcept {
    constexpr std::int64_t least = std::numeric_limits<std::int64_t>::min();
    return position < least + goal ? least : position - goal;
}


/// detail::glide_step_fixed with its position held to the word: the one line that differs is marked.
CATENAE_ALWAYS_INLINE void glide_step_fixed_held(std::int64_t& position, std::int64_t& speed, std::uint32_t& gliding,
                                                 std::int64_t goal, std::int64_t e,
                                                 const catenae::detail::glide_fixed_words& g) noexcept {
    namespace detail = catenae::detail;
    const std::int64_t  v     = speed;
    const int           sigma = g.sigma;
    const std::uint64_t mag   = v < 0 ? std::uint64_t{0} - static_cast<std::uint64_t>(v) : static_cast<std::uint64_t>(v);
    std::uint64_t       size  = 0;
    if (sigma >= 0) {
        const auto bits = static_cast<unsigned>(sigma);
        size            = (mag + ((std::uint64_t{1} << bits) - 1u)) >> bits;
    }
    else {
        const auto          bits = static_cast<unsigned>(-sigma);
        const std::uint64_t most = (std::uint64_t{1} << (63u - bits)) - 1u; // under 2^31 frames a frame
        size                     = (mag < most ? mag : most) << bits;
    }
    position = detail::glide_moved(position, size, v < 0); // the hold: the library adds or subtracts in the int64
    const bool ended = e < detail::k_glide_end_q && e > -detail::k_glide_end_q
                       && mag < (std::uint64_t{1} << static_cast<unsigned>(12 + sigma));
    const std::int64_t w = detail::glide_times_a(g.mantissa, e, g.shift - sigma);
#if defined(MTF_HOLD_SPEED)
    const std::int64_t next = v - detail::glide_times_a(g.mantissa, (2 * v) + w, g.shift);
    constexpr auto     most = static_cast<std::int64_t>(detail::k_glide_most_speed);
    speed                   = next > most ? most : next < -most ? -most : next; // the third hold
#else
    speed = v - detail::glide_times_a(g.mantissa, (2 * v) + w, g.shift);
#endif
    if (ended) {
        position = goal;
        speed    = 0;
        gliding  = 0u;
    }
}


/// The step as the library has it: feedback_delay's fixed read_gliding, its error unsaturated.
struct library_step {
    static constexpr const char* name = "library";
    static constexpr bool        held = false;

    static CATENAE_ALWAYS_INLINE void step(std::int64_t& position, std::int64_t& speed, std::uint32_t& gliding,
                                           std::int64_t goal, const catenae::detail::glide_fixed_words& g) noexcept {
        catenae::detail::glide_step_fixed(position, speed, gliding, goal, position - goal, g);
    }
};


/// The step held: the proposal.
struct held_step {
    static constexpr const char* name = "held";
    static constexpr bool        held = true;

    static CATENAE_ALWAYS_INLINE void step(std::int64_t& position, std::int64_t& speed, std::uint32_t& gliding,
                                           std::int64_t goal, const catenae::detail::glide_fixed_words& g) noexcept {
        glide_step_fixed_held(position, speed, gliding, goal, glide_error_held(position, goal), g);
    }
};


} // namespace mtf

#endif // MTF_HELD_STEP_H
