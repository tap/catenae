/// @file filter_bank_kernel.h
/// @brief The filter bank's kernel: one frame of one band, every frame of a bank at rest, and the
/// words of a section while a ramp moves them. `band_meter` runs the first over the same memory.
//
// Copyright 2026 Timothy Place
//
// A band's frame is the input through its sections in order, each `svf`'s own advance
// (band_nodes.h's `two_pole_tick`) read at its band node and scaled by its mix, so a band is `svf` of
// the same words in value. The order of the sections and the layout of the memory, a band, then a
// channel, then a section, are the bank's bits and its state, and both are promised
// (requirements/filter_bank.sdoc).

#ifndef CATENAE_DETAIL_FILTER_BANK_KERNEL_H
#define CATENAE_DETAIL_FILTER_BANK_KERNEL_H

#include <array>
#include <cstddef>
#include <cstdint>

#include "catenae/compiler.h"
#include "catenae/detail/band_nodes.h"
#include "catenae/detail/svf_kernel.h"
#include "catenae/filter_bank_design.h"
#include "catenae/namespace.h"
#include "catenae/redesign.h"

// Under GCC the frames at rest are not vectorized as straight-line code. GCC 13 at -O3 takes one form's
// copy of the loop below so and not the other's: for the host, where the static form then costs less than
// the moving one at rest, and for the Cortex-M55, where it costs more. No output moves.
#if defined(__GNUC__) && !defined(__clang__)
#define CATENAE_FILTER_BANK_REST __attribute__((optimize("no-tree-slp-vectorize")))
#else
#define CATENAE_FILTER_BANK_REST
#endif

CATENAE_BEGIN_NAMESPACE


namespace detail {

    /// The memory of one band of one channel: two values a section.
    template <typename T, std::size_t Sections>
    using band_memory = std::array<svf_pair<T>, Sections>;

    /// A bank's, a band and then a channel.
    template <typename T, std::size_t Ch, std::size_t Bands, std::size_t Sections>
    using filter_bank_memory = std::array<std::array<band_memory<T, Sections>, Ch>, Bands>;

    /// One frame of one band of one channel. Always inlined: at -Os a compiler leaves it out of line
    /// where the moving form's two loops call it, a call a band a frame.
    template <typename T, std::size_t Sections>
    CATENAE_ALWAYS_INLINE T band_frame(const std::array<band_section<T>, Sections>& words, band_memory<T, Sections>& ic,
                                       T x) noexcept {
        for (std::size_t s = 0; s < Sections; ++s) {
            const band_section<T>& w = words[s];
            x                        = w.m1 * two_pole_tick(w.g, w.k, svf_pair<T>{w.a1, w.a2}, ic[s], x).band;
        }
        return x;
    }

    /// `frames` frames at rest on the sections at `rows`, a band and in it a channel at a time: the
    /// band's words and that channel's memory are locals over those frames, which a store through `out`
    /// cannot reach. A function of each form, out of line, which a compiler may copy, as the
    /// crossover's is.
    template <redesign Form, typename T, std::size_t Ch, std::size_t Bands, std::size_t Sections>
    CATENAE_NOINLINE CATENAE_FILTER_BANK_REST void filter_bank_rest(const band_section<T>*                      rows,
                                                                    filter_bank_memory<T, Ch, Bands, Sections>& ic,
                                                                    const T* in, T* out, std::size_t frames) noexcept {
        for (std::size_t b = 0; b < Bands; ++b) {
            std::array<band_section<T>, Sections> words{};
            for (std::size_t s = 0; s < Sections; ++s) {
                words[s] = rows[b * Sections + s];
            }
            for (std::size_t c = 0; c < Ch; ++c) {
                band_memory<T, Sections> m = ic[b][c];
                for (std::size_t f = 0; f < frames; ++f) {
                    out[f * (Bands * Ch) + b * Ch + c] = band_frame(words, m, in[f * Ch + c]);
                }
                ic[b][c] = m;
            }
        }
    }

    // --- A section's words while they move -----------------------------------------------------

    /// The words of a section that a design gives and a ramp moves: `g`, `k` and `m1`.
    template <typename T>
    using band_words = std::array<T, 3>;

    template <typename T>
    constexpr band_words<T> band_words_of(const band_section<T>& s) noexcept {
        return {s.g, s.k, s.m1};
    }

    /// Where a section's words are going and how far they have to go.
    template <typename T>
    struct band_ramp {
        band_words<T> goal;  ///< the words of the design last seen
        band_words<T> step;  ///< a frame's change of each
        svf_pair<T>   floor; ///< the lower of the ramp's two ends, of `g` and of `k`
    };

    /// The words with `left` frames of ramp left: the goal less the step times those frames, `g` and `k`
    /// not below the lower of their ends.
    template <typename T>
    CATENAE_ALWAYS_INLINE band_words<T> band_words_at(const band_ramp<T>& r, std::uint32_t left) noexcept {
        if (left == 0) {
            return r.goal;
        }
        const T       frames = static_cast<T>(left);
        band_words<T> now{r.goal[0] - r.step[0] * frames, r.goal[1] - r.step[1] * frames,
                          r.goal[2] - r.step[2] * frames};
        // Each comparison is false of a NaN, which the floor holds then as it does a word below it.
        now[0] = now[0] >= r.floor[0] ? now[0] : r.floor[0];
        now[1] = now[1] >= r.floor[1] ? now[1] : r.floor[1];
        return now;
    }

    /// The section of those words, its other two derived.
    template <typename T>
    CATENAE_ALWAYS_INLINE band_section<T> band_section_of(const band_words<T>& now) noexcept {
        const svf_pair<T> derived = svf_derived(now[0], now[1]);
        return {now[0], now[1], now[2], derived[0], derived[1]};
    }

} // namespace detail


CATENAE_END_NAMESPACE

#undef CATENAE_FILTER_BANK_REST

#endif // CATENAE_DETAIL_FILTER_BANK_KERNEL_H
