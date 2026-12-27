// Copyright 2026 Timothy Place

/// @file crossover.h
/// @brief The crossover: one port of Ch channels split into Bands bands that sum back all-pass, in
/// `float` and `double`, in a form that steps to a new design and a form that ramps to one.
///
/// Throwaway (docs/sketches/multiband). `crossover<S, Ch, Bands, Order, Redesign>` reads a
/// `port<S, Ch>` and writes a `port<S, Bands * Ch>`, band b's channel c the output's channel
/// `b * Ch + c`, as `catenae::multitap` lays its taps. Its Bands - 1 crossover frequencies ascend.
///
/// The tree. A range of crossovers is split at its middle one, the smaller half below, by a two-way
/// split of `Order` (nodes.h: an odd order a Butterworth pair, an even one Linkwitz-Riley, the high
/// side inverted at 2, 6, 10 and 14). The low side then passes the all-pass of each crossover above
/// the middle one in the range, and the high side the all-pass of each below it, which are the
/// crossovers the other side goes on to split at; then each side is split the same way (D'Appolito,
/// "Active Realization of Multiway All-Pass Crossover Systems", JAES 35, 1987). So every band has
/// passed every crossover once, as a side of its split or as its all-pass, and their plain sum,
/// `band_sum`, is the product of the crossovers' all-passes. At an even order the bands are in phase
/// at every frequency; at an odd one the two sides of a split are a quarter turn apart, and with more
/// than two bands how far apart two neighbours are depends on how near the crossovers stand. A
/// split's first section feeds both its sides, so one frame of it serves both. The tree is written
/// once over nodes.h's tables: every order 1 to 16 and any count of bands from 2 are the same code.
///
/// The words. A crossover's sections are all at its one corner, so a design holds, for each
/// crossover, `g`, a first-order section's `G` where the split's Butterworth has a real pole, and
/// each of its pairs' `a1` and `a2`: `crossover_words(Order)` numbers, 3 at LR4 and 5 at LR8. A
/// pair's `k` is a constant of the order and is in no design.
///
/// Two forms, one template (redesign.h). `redesign::steps`: the state is the sections' memory and
/// nothing else, it rests at zero, a call compares nothing, and a design set between calls runs from the next frame
/// over the memory the old one left, as `catenae::biquad`'s does. That memory grows with the `g` of the corner that
/// left it, so a step from a corner near the top is loud. Hosts ramp there: 64 frames from a corner at or under
/// 0.4535 of the rate, which is 20 kHz at 44.1 kHz, and 480 from above it; with more than two bands, 480 from any
/// corner above 0.2083 of the rate, which is 10 kHz at 48 kHz
/// (crossover/README.md, Limit 8). Its `design_type` is `crossover_design<S, Bands, Order>`, which knows nothing of
/// a ramp. `redesign::ramps`, the default: its `design_type` is `ramped_crossover_design`, that design and
/// `ramp_frames`, as `catenae::ramped_biquad_design` holds a `biquad_design`. The length is always written, 0 for a
/// jump: `from_spec(spec, ramp_frames)`, `from_table(g, numbers, ramp_frames)` or
/// `{filter, ramp_frames}`, and what leaves it out does not compile. It ramps one word a crossover,
/// `g`, by `catenae::svf`'s law: a ramp starts in the first call of a frame or more whose
/// design's `g` words are not the ones the state is going to, from the words the last frame ran, so
/// a design set and replaced before a frame ran is never ramped from, but for the design the stage was
/// reset at, whose words a reset takes; each frame's `g` is the goal
/// less the step times the frames left, not below the lower of the two ends, never accumulated; the
/// other words are derived from it each frame by the library's own function; a ramp's last frame is
/// a frame at rest, run through the design's own words; and a length of 0 is a jump, as is a new
/// design where a word the state holds is not finite. At rest, after a jump, at a ramp's last frame
/// and after it the moving form is the static form bit for bit, outputs and memory, over the same
/// calls, where the compiler may not fuse a multiply and an add (contraction off). Where it may, no
/// bits are promised: each form's frames at rest are a function of its own, out of line, which a
/// compiler may copy (`SKETCH_CROSSOVER_SHARED_REST`; crossover/README.md has what was seen), and
/// either form's bits can follow how its calls are cut. A new `ramp_frames` alone starts nothing, and a new design
/// is taken over its own length whole, whatever a ramp that was running had left. In silence the first
/// section's energy never rises, whatever the words and however they move, and the sections after it
/// are fed by it and come to rest after it.
///
/// | Contract    |                                                                                              |
/// |-------------|----------------------------------------------------------------------------------------------|
/// | Ports       | `port<S, Ch>` in, `port<S, Bands * Ch>` out, band b's channel c at `b * Ch + c`; not in place |
/// | Formats     | `float` and `double`                                                                         |
/// | Orders      | 1 to 16, 6 dB an octave a step                                                               |
/// | Bands       | 2 to 16, and a configuration of at most 512 bytes (crossover/README.md has the table)        |
/// | A spec      | `crossover_spec<S, Bands>`: the Bands - 1 frequencies, ascending, in cycles per sample       |
/// | Corners     | `catenae::svf_min_frequency<S>` to 0.49 cycles per sample in either format, the S nearest it |
/// |             | (`crossover_max_frequency<S>`)                                                               |
/// | Rejects     | `invalid_argument`: not finite, not ascending; `out_of_range`: outside those corners, two     |
/// |             | neighbours whose `g` is one word, a ramp above 2^24 frames; a table by the same rules         |
/// | Its stack   | `from_spec()` holds 44 bytes in `float` and 88 in `double` for each section of the longest    |
/// |             | band's path, `crossover_path_sections(Bands, Order)` of them                                  |
/// | A ramp      | 0 to 2^24 frames; a longer one written into a design by hand, `{filter, ramp_frames}` or     |
/// |             | `with_ramp_frames()`, is refused by nothing and runs as 2^24                                 |
/// | Latency     | the sum's group delay at DC, and its largest departure over the card's points; not exact     |
/// | Tails       | the design's alone, in either form: the longest band's, by a bound written from `svf`'s     |
/// | Limits      | a running ramp is in no tail; an odd order's bands are not in phase, and order 1's delay is  |
/// |             | not reported; the static form's output steps at a new design, by more the higher the old top  |
/// |             | corner, the moving one's moves; an odd order's sum can leave its bands' gains' range; a      |
/// |             | value that is not finite stays until a reset; words between two designs are no design        |

#ifndef SKETCH_CROSSOVER_H
#define SKETCH_CROSSOVER_H

#include <cstring>

#include "catenae/compiler.h"
#include "catenae/detail/svf_kernel.h"
#include "catenae/one_to_one.h"
#include "catenae/stage.h"
#include "catenae/svf_design.h"
#include "sketch/bands.h"
#include "sketch/nodes.h"
#include "sketch/redesign.h"

/// How the resting loop is compiled. The first is what the sketch is; the other two are built to be
/// counted against it (crossover/README.md). One program is compiled one way.
///
///   1   a function of each form, out of line (`CATENAE_NOINLINE`); a compiler may copy it, as GCC
///       does for a call site's constants (a `.constprop` clone)
///   2   one function out of line that both forms call, and that the compiler may not copy: on GCC
///       no clone either
///   0   inlined into each form's `run`
///
/// The two forms at rest are the same bits with contraction off, any of the three ways.
#ifndef SKETCH_CROSSOVER_SHARED_REST
#define SKETCH_CROSSOVER_SHARED_REST 1
#endif

/// Whether, at an order whose split cascades a Butterworth of odd order twice (2, 6, 10 and 14), a
/// side's two first-order sections are one second-order section of Q 1/2, as the model has them (1),
/// or two first-order sections, as nodes.h's `split_sections()` lists them (0). A choice for the
/// design, measured both ways (crossover/README.md). One program is compiled one way.
#ifndef SKETCH_CROSSOVER_PAIRED_POLES
#define SKETCH_CROSSOVER_PAIRED_POLES 1
#endif

#if SKETCH_CROSSOVER_SHARED_REST == 2 && defined(__GNUC__) && !defined(__clang__)
#define SKETCH_CROSSOVER_REST __attribute__((noinline, noclone))
#elif SKETCH_CROSSOVER_SHARED_REST
#define SKETCH_CROSSOVER_REST CATENAE_NOINLINE
#else
#define SKETCH_CROSSOVER_REST CATENAE_ALWAYS_INLINE
#endif

namespace sketch {


    /// The most bands a crossover here has. The tree is general and has no limit of its own; a design
    /// past 512 bytes stops most counts sooner.
    inline constexpr std::size_t crossover_max_bands = 16;

    /// The most frames a ramp takes, 2^24: a count a `float` holds exactly, `catenae::svf`'s own.
    inline constexpr std::uint32_t crossover_max_ramp_frames = catenae::detail::k_svf_max_ramp_frames;


    /// The highest corner a crossover takes, in cycles per sample: 0.49 in either format, the S nearest
    /// it, as fixed point and a band read by its edges have it. A corner one S above is refused. What a
    /// section's memory is left at grows with its corner's `g`, 31.82 here and 3,183 at the state-variable
    /// filter's own `float` bound, and a step or a short ramp from there would be as much the louder.
    template <typename S>
    inline constexpr S crossover_max_frequency = static_cast<S>(0.49);


    /// Whether a side's two real poles are paired into one section of Q 1/2 where there are two.
    inline constexpr bool crossover_pairs_real_poles = SKETCH_CROSSOVER_PAIRED_POLES != 0;


    namespace detail {

        /// A section of a split's side or of its all-pass: first order, or second order with which
        /// `k` it has, a pair of the split's Butterworth or, one past them, the section of Q 1/2.
        struct plan_section {
            bool        one_pole;
            std::size_t pair;
        };

        /// Whether a split of `order` pairs its real poles: an even order whose half is odd, where
        /// `paired` asks.
        constexpr bool plan_pairs(std::size_t order, bool paired) noexcept {
            return paired && split_inverts_high(order);
        }

        /// Whether a split of `order` has a first-order section anywhere, in a side or in its all-pass.
        constexpr std::size_t plan_real(std::size_t order) noexcept {
            return butterworth_has_real_pole(split_prototype(order)) ? 1 : 0;
        }

        /// How many pairs the split's Butterworth has.
        constexpr std::size_t plan_pair_count(std::size_t order) noexcept {
            return butterworth_pairs(split_prototype(order));
        }

        /// How many sections one side of a split of `order` runs.
        constexpr std::size_t side_count(std::size_t order, bool paired) noexcept {
            return plan_pairs(order, paired) ? 1 + 2 * plan_pair_count(order) : split_section_count(order);
        }

        /// A side's section j, in the order they run. nodes.h's `split_sections()`: each pass the
        /// Butterworth's first-order section first, then its pairs in ascending Q. Where the real
        /// poles are paired, the section of Q 1/2 first and then the pairs, twice.
        constexpr plan_section side_section(std::size_t order, bool paired, std::size_t j) noexcept {
            const std::size_t pairs = plan_pair_count(order);
            if (plan_pairs(order, paired)) {
                return j == 0 ? plan_section{false, pairs} : plan_section{false, (j - 1) % pairs};
            }
            const std::size_t real = plan_real(order);
            const std::size_t at   = j % (real + pairs);
            return (real != 0 && at == 0) ? plan_section{true, 0} : plan_section{false, at - real};
        }

        /// How many sections the all-pass of a split of `order` has.
        constexpr std::size_t allpass_count(std::size_t order) noexcept {
            return allpass_section_count(order);
        }

        /// The all-pass's section a. nodes.h's `allpass_sections()`: at an even order the Butterworth
        /// of half the order, its first-order section first; at an odd one the pairs
        /// `allpass_keeps_pair` leaves.
        constexpr plan_section allpass_section(std::size_t order, std::size_t a) noexcept {
            const std::size_t pairs = plan_pair_count(order);
            if (order % 2 == 0) {
                const std::size_t real = plan_real(order);
                return (real != 0 && a == 0) ? plan_section{true, 0} : plan_section{false, a - real};
            }
            std::size_t seen = 0;
            for (std::size_t i = 0; i < pairs; ++i) {
                if (allpass_keeps_pair(order, i)) {
                    if (seen == a) {
                        return plan_section{false, i};
                    }
                    ++seen;
                }
            }
            return plan_section{false, pairs};
        }

        /// How many values of memory a channel a section keeps.
        constexpr std::size_t plan_memory(const plan_section& section) noexcept {
            return section.one_pole ? 1 : 2;
        }

        /// Where a side's section j keeps its memory, counted from the side's first value; at
        /// `side_count`, the side's whole memory.
        constexpr std::size_t side_offset(std::size_t order, bool paired, std::size_t j) noexcept {
            std::size_t at = 0;
            for (std::size_t i = 0; i < j; ++i) {
                at += plan_memory(side_section(order, paired, i));
            }
            return at;
        }

        /// Where the all-pass's section a keeps its memory; at `allpass_count`, its whole memory.
        constexpr std::size_t allpass_offset(std::size_t order, std::size_t a) noexcept {
            std::size_t at = 0;
            for (std::size_t i = 0; i < a; ++i) {
                at += plan_memory(allpass_section(order, i));
            }
            return at;
        }

        /// How many words a design holds for each crossover: `g`, `G` where the split has a
        /// first-order section, `a1` and `a2` for each of the Butterworth's pairs and, where the real
        /// poles are paired, for the section of Q 1/2.
        constexpr std::size_t plan_words(std::size_t order, bool paired) noexcept {
            return 1 + plan_real(order) + 2 * plan_pair_count(order) + (plan_pairs(order, paired) ? 2 : 0);
        }

        /// Where the `a1` of the section with `k` number i is among a crossover's words; its `a2` is
        /// the next.
        constexpr std::size_t plan_word(std::size_t order, std::size_t i) noexcept {
            return 1 + plan_real(order) + 2 * i;
        }

        /// The `k` of the section with `k` number i: a pair of the Butterworth's, as the library's
        /// designer rounds it, or 2, the section of Q 1/2.
        template <typename T>
        constexpr T plan_k(std::size_t order, std::size_t i) noexcept {
            return i < plan_pair_count(order) ? butterworth_k<T>(split_prototype(order), i) : T{2};
        }

        /// The largest `g` a design holds: the tangent halfway from `crossover_max_frequency<S>` to the
        /// next S above it, where a step of S moves the tangent by 50 of its last bits. So whichever way a
        /// table's `g` was made, by a maths library's tangent or by the fit, the highest corner's is taken
        /// and the next S's is not.
        template <typename S>
        inline constexpr S k_crossover_g_high =
            std::is_same<S, float>::value ? static_cast<S>(31.82059376782597) : static_cast<S>(31.820515953774018);

        /// The middle crossover of the range `[lo, hi)`, the smaller half below it.
        constexpr std::size_t tree_middle(std::size_t lo, std::size_t hi) noexcept {
            return lo + (hi - lo - 1) / 2;
        }

        /// The most sections a band passes in the tree over the crossovers `[lo, hi)`: a side of the
        /// split, the all-passes that side is given, and the longest path below it.
        constexpr std::size_t longest_path(std::size_t order, bool paired, std::size_t lo, std::size_t hi) noexcept {
            if (lo == hi) {
                return 0;
            }
            const std::size_t mid   = tree_middle(lo, hi);
            const std::size_t below = allpass_count(order) * (hi - mid - 1) + longest_path(order, paired, lo, mid);
            const std::size_t above = allpass_count(order) * (mid - lo) + longest_path(order, paired, mid + 1, hi);
            return side_count(order, paired) + (below < above ? above : below);
        }

        /// What the tails and the residue take from one section of a band's path
        /// (crossover/crossover_design.cpp). The designer's caller holds the longest path's of them, so
        /// its stack is its own shape's.
        template <typename R>
        struct section_numbers {
            R decay; ///< nepers a frame, of the slower pole
            R rho;   ///< exp(-decay)
            R away;  ///< 1 - rho, with no subtraction
            R kappa; ///< the condition of the transition's eigenvectors
            R skew;  ///< the transition's element above the diagonal in Schur's form
            R b;     ///< what a frame of input adds to the states, its norm
            R c;     ///< what the states give the output, its norm
            R d;     ///< what the input gives the output
            R most;  ///< the largest magnitude of its response, a bound
            R slope; ///< the largest magnitude of its response's derivative in frequency, a bound
            R held;  ///< what its flushed values can hold its node at, with no input
        };

    } // namespace detail


    /// How many words a design holds for each crossover at `order`: 3 at LR4 and 5 at LR8.
    constexpr std::size_t crossover_words(std::size_t order) noexcept {
        return detail::plan_words(order, crossover_pairs_real_poles);
    }


    /// How many sections the longest band's path has: 68 at the most a `float` design holds, order 16 at
    /// 14 bands.
    constexpr std::size_t crossover_path_sections(std::size_t bands, std::size_t order) noexcept {
        return detail::longest_path(order, crossover_pairs_real_poles, 0, bands - 1);
    }


    namespace detail {

        /// What a split of `Order` is made of, as constants.
        template <std::size_t Order>
        struct split_plan {
            static constexpr bool        paired           = crossover_pairs_real_poles;
            static constexpr std::size_t real             = plan_real(Order);
            static constexpr std::size_t pairs            = plan_pair_count(Order);
            static constexpr std::size_t ks               = pairs + (plan_pairs(Order, paired) ? 1 : 0);
            static constexpr std::size_t side_sections    = side_count(Order, paired);
            static constexpr std::size_t words            = plan_words(Order, paired);
            static constexpr std::size_t side_memory      = side_offset(Order, paired, side_sections);
            static constexpr std::size_t first_memory     = plan_memory(side_section(Order, paired, 0));
            static constexpr bool        inverts          = split_inverts_high(Order);
            static constexpr std::size_t allpass_sections = allpass_count(Order);
            static constexpr std::size_t allpass_memory   = allpass_offset(Order, allpass_sections);
        };

        /// How many sections a channel the tree over the crossovers `[lo, hi)` runs: at each split one
        /// shared first section, the rest of each side, and an all-pass for each other crossover of
        /// the range.
        template <std::size_t Order>
        constexpr std::size_t tree_sections(std::size_t lo, std::size_t hi) noexcept {
            if (lo == hi) {
                return 0;
            }
            const std::size_t mid = tree_middle(lo, hi);
            return 1 + 2 * (split_plan<Order>::side_sections - 1) + split_plan<Order>::allpass_sections * (hi - lo - 1)
                   + tree_sections<Order>(lo, mid) + tree_sections<Order>(mid + 1, hi);
        }

        /// How many values of memory a channel that tree keeps, in the order `node()` lays them: the
        /// split's first section, the low side's others, the high side's others, the low side's
        /// all-passes, the high side's, the tree below, the tree above.
        template <std::size_t Order>
        constexpr std::size_t tree_memory(std::size_t lo, std::size_t hi) noexcept {
            if (lo == hi) {
                return 0;
            }
            using plan            = split_plan<Order>;
            const std::size_t mid = tree_middle(lo, hi);
            return plan::first_memory + 2 * (plan::side_memory - plan::first_memory)
                   + plan::allpass_memory * (hi - lo - 1) + tree_memory<Order>(lo, mid)
                   + tree_memory<Order>(mid + 1, hi);
        }

        /// Whether two arrays of words are the same bits. An integer copy of each and a compare, so a
        /// -0 is not a 0, and no call of the C library's compare.
        template <typename T, std::size_t N>
        inline bool same_words(const std::array<T, N>& a, const std::array<T, N>& b) noexcept {
            using bits_type =
                typename std::conditional<sizeof(T) == sizeof(std::uint32_t), std::uint32_t, std::uint64_t>::type;
            static_assert(sizeof(T) == sizeof(bits_type), "sketch: a word is 32 or 64 bits");
            bits_type differing = 0;
            for (std::size_t i = 0; i < N; ++i) {
                bits_type x{};
                bits_type y{};
                std::memcpy(&x, &a[i], sizeof(T));
                std::memcpy(&y, &b[i], sizeof(T));
                differing |= static_cast<bits_type>(x ^ y);
            }
            return differing == 0;
        }

        /// Which resting loop a form's frames at rest are: its own, or, where the two are built as one
        /// function to be counted (`SKETCH_CROSSOVER_SHARED_REST` 2), the static form's.
        template <redesign Form>
        inline constexpr redesign resting_loop_of = SKETCH_CROSSOVER_SHARED_REST == 2 ? redesign::steps : Form;

        /// The tree of `Bands` bands at `Order` in T: its words, its memory, one frame of one channel
        /// and the resting loop. Every index is a template argument, so a frame is straight-line code
        /// whose offsets are constants.
        template <typename T, std::size_t Bands, std::size_t Order>
        struct crossover_kernel {
            using plan                          = split_plan<Order>;
            static constexpr std::size_t splits = Bands - 1;
            static constexpr std::size_t memory = tree_memory<Order>(0, splits);

            using split_words = std::array<T, plan::words>;      ///< one crossover's words
            using words_type  = std::array<split_words, splits>; ///< every crossover's, ascending
            using memory_type = std::array<T, memory>;           ///< one channel's memory
            using gs_type     = std::array<T, splits>;           ///< every crossover's `g`

            /// The low and the high of one section's frame.
            struct sides {
                T low;
                T high;
            };

            /// The `k` of the section with `k` number i, a constant.
            static constexpr T k_of(std::size_t i) noexcept {
                return plan_k<T>(Order, i);
            }

            /// A crossover's words from its `g`: one division for a first-order section and, by the
            /// library's own `svf_derived`, one division and one product for each `k`.
            static constexpr split_words derive(T g) noexcept {
                split_words w{};
                w[0] = g;
                if (plan::real != 0) {
                    w[1] = one_pole_derived(g);
                }
                for (std::size_t i = 0; i < plan::ks; ++i) {
                    const pair<T> derived      = two_pole_derived(g, k_of(i));
                    w[plan_word(Order, i)]     = derived[0];
                    w[plan_word(Order, i) + 1] = derived[1];
                }
                return w;
            }

            /// One frame of the second-order section with `k` number I on `x`, its memory at `at`.
            template <std::size_t I>
            static CATENAE_ALWAYS_INLINE two_pole_nodes<T> pair_tick(const split_words& w, T* at, T x) noexcept {
                pair<T>                 ic = {at[0], at[1]};
                const two_pole_nodes<T> n =
                    two_pole_tick(w[0], k_of(I), pair<T>{w[plan_word(Order, I)], w[plan_word(Order, I) + 1]}, ic, x);
                at[0] = ic[0];
                at[1] = ic[1];
                return n;
            }

            /// One frame of a side's section J on `x`, the side's memory at `at`.
            template <std::size_t J>
            static CATENAE_ALWAYS_INLINE sides section(const split_words& w, T* at, T x) noexcept {
                constexpr plan_section what = side_section(Order, plan::paired, J);
                T* const               here = at + side_offset(Order, plan::paired, J);
                if constexpr (what.one_pole) {
                    const one_pole_nodes<T> n = one_pole_tick(w[1], here[0], x);
                    return {n.low, n.high};
                }
                else {
                    const two_pole_nodes<T> n = pair_tick<what.pair>(w, here, x);
                    return {n.low, n.high};
                }
            }

            /// A side's sections from J on, the low side taking each one's low node and the high side
            /// its high node; `at` is where the side's memory would start, were its first section its
            /// own.
            template <bool High, std::size_t J>
            static CATENAE_ALWAYS_INLINE T side(const split_words& w, T* at, T x) noexcept {
                if constexpr (J >= plan::side_sections) {
                    static_cast<void>(w);
                    static_cast<void>(at);
                    return x;
                }
                else {
                    const sides n = section<J>(w, at, x);
                    return side<High, J + 1>(w, at, High ? n.high : n.low);
                }
            }

            /// A crossover's all-pass from its section A on, its memory at `at`.
            template <std::size_t A>
            static CATENAE_ALWAYS_INLINE T allpass(const split_words& w, T* at, T x) noexcept {
                if constexpr (A >= plan::allpass_sections) {
                    static_cast<void>(w);
                    static_cast<void>(at);
                    return x;
                }
                else {
                    constexpr plan_section what = allpass_section(Order, A);
                    T* const               here = at + allpass_offset(Order, A);
                    if constexpr (what.one_pole) {
                        const one_pole_nodes<T> n = one_pole_tick(w[1], here[0], x);
                        return allpass<A + 1>(w, at, one_pole_allpass(n));
                    }
                    else {
                        const two_pole_nodes<T> n = pair_tick<what.pair>(w, here, x);
                        return allpass<A + 1>(w, at, two_pole_allpass(k_of(what.pair), x, n));
                    }
                }
            }

            /// The all-passes of the crossovers `[From, To)`, in ascending order, their memory at `at`.
            template <std::size_t From, std::size_t To>
            static CATENAE_ALWAYS_INLINE T allpasses(const words_type& w, T* at, T x) noexcept {
                if constexpr (From >= To) {
                    static_cast<void>(w);
                    static_cast<void>(at);
                    return x;
                }
                else {
                    return allpasses<From + 1, To>(w, at + plan::allpass_memory, allpass<0>(w[From], at, x));
                }
            }

            /// The tree over the crossovers `[Lo, Hi)` on `x`, its memory at `at`: the bands Lo to Hi,
            /// band b written to `out[b * stride]`.
            template <std::size_t Lo, std::size_t Hi>
            static CATENAE_ALWAYS_INLINE void node(const words_type& w, T* at, T x, T* out,
                                                   std::size_t stride) noexcept {
                if constexpr (Lo >= Hi) {
                    static_cast<void>(w);
                    static_cast<void>(at);
                    out[Lo * stride] = x;
                }
                else {
                    constexpr std::size_t mid    = tree_middle(Lo, Hi);
                    constexpr std::size_t others = plan::side_memory - plan::first_memory;
                    // The first section's memory, then the low side's other sections, then the high
                    // side's: each side is addressed as if the first section's memory stood before it.
                    const sides first = section<0>(w[mid], at, x);
                    T           low   = side<false, 1>(w[mid], at, first.low);
                    T           high  = side<true, 1>(w[mid], at + others, first.high);
                    if constexpr (plan::inverts) {
                        high = -high;
                    }
                    T* const above = at + plan::first_memory + 2 * others;
                    T* const below = above + plan::allpass_memory * (Hi - mid - 1);
                    T* const left  = below + plan::allpass_memory * (mid - Lo);
                    low            = allpasses<mid + 1, Hi>(w, above, low);
                    high           = allpasses<Lo, mid>(w, below, high);
                    node<Lo, mid>(w, left, low, out, stride);
                    node<mid + 1, Hi>(w, left + tree_memory<Order>(Lo, mid), high, out, stride);
                }
            }

            /// One frame of one channel: the input `x` to the Bands bands at `out[b * stride]`.
            static CATENAE_ALWAYS_INLINE void frame(const words_type& w, memory_type& ic, T x, T* out,
                                                    std::size_t stride) noexcept {
                node<0, splits>(w, ic.data(), x, out, stride);
            }

            /// `frames` frames of Ch channels at rest, through `words`: a channel at a time, the words
            /// and that channel's memory in locals, as `catenae::svf`'s steady loop holds them. `Form` is
            /// `resting_loop_of<>` of the form that calls it, so that each has its own.
            template <std::size_t Ch, redesign Form>
            static SKETCH_CROSSOVER_REST void rest(const words_type& words, std::array<memory_type, Ch>& ic,
                                                   const T* in, T* out, std::size_t frames) noexcept {
                const words_type w = words;
                for (std::size_t c = 0; c < Ch; ++c) {
                    memory_type m    = ic[c];
                    const T*    from = in + c;
                    T*          to   = out + c;
                    for (std::size_t f = 0; f < frames; ++f) {
                        frame(w, m, *from, to, Ch);
                        from += Ch;
                        to += Bands * Ch;
                    }
                    ic[c] = m;
                }
            }
        };

        /// The crossover frequencies a default spec holds: those of Bands bands spaced log-evenly from
        /// 100 Hz to 10 kHz, at 48 kHz. Two bands cross at 1 kHz.
        template <typename S, std::size_t Bands>
        constexpr std::array<S, Bands - 1> default_crossovers() noexcept {
            std::array<S, Bands - 1> out{};
            if constexpr (Bands >= 2) {
                const std::array<S, Bands - 1> hertz =
                    crossover_frequencies(*spaced_bands<Bands, S>(static_cast<S>(100.0), static_cast<S>(10000.0)));
                for (std::size_t i = 0; i + 1 < Bands; ++i) {
                    out[i] = hertz[i] / static_cast<S>(48000.0);
                }
            }
            return out;
        }

        /// The numbers a crossover of `splits` crossovers at `order` reports, from each one's `g`, the
        /// other words derived as the stage's are. Compiled, with contraction off
        /// (crossover/crossover_design.cpp). The latency is the group delay of the bands' sum at DC and
        /// its largest departure at DC, at Nyquist and at each crossover's corner times 2^(j/4), j from
        /// -8 to 8. The tails and the residue are the longest band's, each band a cascade of the
        /// sections it passes, by bounds written from the state-variable filter's own. A residue that
        /// cannot be bounded is an infinity, which `from_spec()` refuses. `path` is scratch, one for each
        /// section of the longest band's path, `crossover_path_sections()` of them.
        catenae::svf_numbers crossover_numbers(const float* g, std::size_t splits, std::size_t order, bool paired,
                                               section_numbers<float>* path) noexcept;
        catenae::svf_numbers crossover_numbers(const double* g, std::size_t splits, std::size_t order, bool paired,
                                               section_numbers<double>* path) noexcept;

        /// What both forms declare, and what neither compiles without.
        template <typename S, std::size_t Ch, std::size_t Bands, std::size_t Order>
        struct crossover_base : catenae::one_to_one {
            static_assert(std::is_same<S, float>::value || std::is_same<S, double>::value,
                          "sketch: a crossover is float's or double's");
            static_assert(Ch >= 1, "sketch: a crossover has a channel or more");
            static_assert(Bands >= 2, "sketch: a crossover has two bands or more");
            static_assert(Bands <= crossover_max_bands, "sketch: a crossover has at most 16 bands");
            static_assert(Order >= 1 && Order <= max_order, "sketch: a crossover's order is 1 to 16");

            using input_port  = catenae::port<S, Ch>;         ///< what it reads
            using output_port = catenae::port<S, Bands * Ch>; ///< what it writes: band b's channel c at b * Ch + c

            static constexpr std::size_t bands             = Bands; ///< how many
            static constexpr std::size_t order             = Order; ///< each split's
            static constexpr bool        is_in_place       = false; ///< it writes Bands frames for each it reads
            static constexpr bool        has_exact_latency = false; ///< a recursion delays each frequency its own way

            /// How many sections a channel a frame runs.
            static constexpr std::size_t sections = tree_sections<Order>(0, Bands - 1);
        };

    } // namespace detail


    /// What a crossover's designer is asked for: the Bands - 1 frequencies it splits at, ascending, in
    /// cycles per sample. A default spec is Bands bands spaced log-evenly from 100 Hz to 10 kHz at
    /// 48 kHz, two bands crossing at 1 kHz.
    template <typename S, std::size_t Bands>
    struct crossover_spec {
        using real = S; ///< the type its frequencies are in

        std::array<S, Bands - 1> frequency = detail::default_crossovers<S, Bands>(); ///< ascending, cycles per sample

        /// A copy with these frequencies.
        constexpr crossover_spec with_frequency(const std::array<S, Bands - 1>& value) const noexcept {
            return catenae::with(*this, &crossover_spec::frequency, value);
        }

        /// A copy with this frequency at crossover `split`.
        constexpr crossover_spec with_frequency(std::size_t split, S value) const noexcept {
            crossover_spec copy   = *this;
            copy.frequency[split] = value;
            return copy;
        }

        /// The spec of a list of bands in cycles per sample (bands.h): its crossovers the geometric
        /// means of neighbouring centres.
        static constexpr crossover_spec from_bands(const normalized_bands<S, Bands>& list) noexcept {
            return crossover_spec{crossover_frequencies(list)};
        }
    };


    /// A crossover's design: each crossover's words and the numbers a stage reports. A class, not an
    /// aggregate: only `from_spec()` and `from_table()` produce one. It knows nothing of a ramp.
    template <typename S, std::size_t Bands, std::size_t Order = 4>
    class crossover_design {
        using kernel = detail::crossover_kernel<S, Bands, Order>;

      public:
        using real                          = S;                           ///< what its designer works in
        using spec_type                     = crossover_spec<S, Bands>;    ///< what it is made from
        using words_type                    = typename kernel::words_type; ///< every crossover's words
        using gs_type                       = typename kernel::gs_type;    ///< every crossover's `g`
        static constexpr std::size_t splits = Bands - 1;                   ///< how many crossovers

        /// The design of a spec. `invalid_argument` where a frequency is not finite or they do not
        /// ascend; `out_of_range` where one is outside `catenae::svf_min_frequency<S>` to
        /// `crossover_max_frequency<S>`, or two neighbours are so close that their `g` is one
        /// word. Outside the audio path: it calls the maths library.
        static catenae::expected<crossover_design, catenae::status> from_spec(const spec_type& spec) noexcept {
            for (std::size_t s = 0; s < splits; ++s) {
                if (!catenae::detail::svf_finite(spec.frequency[s])) {
                    return catenae::unexpected(catenae::status::invalid_argument);
                }
            }
            for (std::size_t s = 1; s < splits; ++s) {
                if (!(spec.frequency[s - 1] < spec.frequency[s])) {
                    return catenae::unexpected(catenae::status::invalid_argument);
                }
            }
            gs_type g{};
            for (std::size_t s = 0; s < splits; ++s) {
                if (spec.frequency[s] < catenae::svf_min_frequency<S>
                    || spec.frequency[s] > crossover_max_frequency<S>) {
                    return catenae::unexpected(catenae::status::out_of_range);
                }
                g[s] = g_of(spec.frequency[s]);
            }
            words_type words{};
            if (!accepted(g, words)) {
                return catenae::unexpected(catenae::status::out_of_range);
            }
            std::array<detail::section_numbers<S>, crossover_path_sections(Bands, Order)> path{};
            const catenae::svf_numbers                                                    numbers =
                detail::crossover_numbers(g.data(), splits, Order, crossover_pairs_real_poles, path.data());
            if (!catenae::detail::svf_finite(numbers.nominal_latency)
                || !catenae::detail::svf_finite(numbers.latency_deviation)
                || !catenae::detail::svf_finite(numbers.flush_residue)) {
                return catenae::unexpected(catenae::status::out_of_range);
            }
            return crossover_design(words, numbers);
        }

        /// The design of a table: each crossover's `g`, ascending, and the numbers its stage reports.
        /// A constant expression that calls nothing, so a design in ROM; it derives the other words
        /// and checks what `from_spec()` checks of them, and a failing table does not initialise a
        /// constant and at run time reaches the handler (`check::table_rejected`).
        static constexpr crossover_design from_table(const gs_type& g, const catenae::svf_numbers& numbers) noexcept {
            words_type words{};
            const bool ok = accepted(g, words) && catenae::detail::svf_finite(numbers.nominal_latency)
                            && catenae::detail::svf_finite(numbers.latency_deviation)
                            && catenae::detail::svf_finite(numbers.flush_residue);
            catenae::check_always(ok, catenae::check::table_rejected);
            return crossover_design(words, numbers);
        }

        /// Every crossover's words.
        constexpr const words_type& words() const noexcept {
            return m_words;
        }

        /// Every crossover's `g`, ascending.
        constexpr gs_type g() const noexcept {
            gs_type out{};
            for (std::size_t s = 0; s < splits; ++s) {
                out[s] = m_words[s][0];
            }
            return out;
        }

        /// The numbers its stage reports.
        constexpr const catenae::svf_numbers& numbers() const noexcept {
            return m_numbers;
        }

        /// `{nominal, deviation}`: the group delay of the bands' sum at DC, and its largest departure.
        constexpr catenae::stage_latency latency() const noexcept {
            return {m_numbers.nominal_latency, m_numbers.latency_deviation};
        }

        /// The exact tail, the longest band's.
        constexpr std::size_t tail_frames() const noexcept {
            return m_numbers.tail_frames;
        }

        /// The practical tail, 120 dB, the longest band's.
        constexpr std::size_t practical_tail_frames() const noexcept {
            return m_numbers.practical_tail_frames;
        }

        /// What a band's output can be held at under flush-to-zero.
        constexpr float flush_residue() const noexcept {
            return m_numbers.flush_residue;
        }

      private:
        /// Whether these `g` words make a design, their words into `words`: each finite, at or above the
        /// format's lowest and at or below the highest corner's (`k_crossover_g_high<S>`), ascending strictly, and
        /// every pair damped as the library's rows are.
        static constexpr bool accepted(const gs_type& g, words_type& words) noexcept {
            for (std::size_t s = 0; s < splits; ++s) {
                if (!catenae::detail::svf_finite(g[s]) || g[s] < catenae::detail::k_svf_g_low<S>
                    || g[s] > detail::k_crossover_g_high<S> || (s > 0 && !(g[s - 1] < g[s]))) {
                    return false;
                }
                words[s] = kernel::derive(g[s]);
                for (std::size_t i = 0; i < kernel::plan::ks; ++i) {
                    if (!two_pole_accepted(g[s], kernel::k_of(i))) {
                        return false;
                    }
                }
                if (kernel::plan::real != 0 && !catenae::detail::svf_finite(words[s][1])) {
                    return false;
                }
            }
            return true;
        }

        constexpr crossover_design(const words_type& words, const catenae::svf_numbers& numbers) noexcept
        : m_words(words)
        , m_numbers(numbers) {}

        words_type           m_words;
        catenae::svf_numbers m_numbers;
    };


    /// The moving form's design: the static form's design and the frames a stage takes to reach it,
    /// as `catenae::ramped_biquad_design` holds a `biquad_design`. Its length is always written, and 0
    /// is a jump: it is made by `from_spec(spec, ramp_frames)`, by `from_table(g, numbers,
    /// ramp_frames)` or as `{filter, ramp_frames}`. It has constructors, where an aggregate would take
    /// `{filter}` and make the length 0.
    template <typename S, std::size_t Bands, std::size_t Order = 4>
    struct ramped_crossover_design {
        using filter_type = crossover_design<S, Bands, Order>; ///< the words ramped to
        using spec_type   = crossover_spec<S, Bands>;          ///< what the filter is made from
        using gs_type     = typename filter_type::gs_type;     ///< every crossover's `g`

        filter_type   filter;      ///< where a ramp goes
        std::uint32_t ramp_frames; ///< how long it takes; 0 jumps, and more than 2^24 runs as 2^24

        /// This filter, reached over `frames`.
        constexpr ramped_crossover_design(const filter_type& to, std::uint32_t frames) noexcept
        : filter(to)
        , ramp_frames(frames) {}

        /// A filter alone is no design of this form, nor of its stage: this constructor exists to say so.
        template <typename Never = void>
        constexpr ramped_crossover_design(const filter_type& to) noexcept
        : ramped_crossover_design(to, 0) {
            static_assert(
                sizeof(Never*) == 0,
                "sketch: a crossover that ramps takes its ramp's length: write {filter, ramp_frames}; 0 jumps");
        }

        /// The design of a spec at this length. The filter's refusals, and `out_of_range` for a
        /// length above `crossover_max_ramp_frames`.
        static catenae::expected<ramped_crossover_design, catenae::status> from_spec(const spec_type& spec,
                                                                                     std::uint32_t    frames) noexcept {
            if (frames > crossover_max_ramp_frames) {
                return catenae::unexpected(catenae::status::out_of_range);
            }
            const catenae::expected<filter_type, catenae::status> made = filter_type::from_spec(spec);
            if (!made) {
                return catenae::unexpected(made.error());
            }
            return ramped_crossover_design{*made, frames};
        }

        /// The length is written: this overload exists to say so.
        template <typename Never = void>
        static catenae::expected<ramped_crossover_design, catenae::status> from_spec(const spec_type&) noexcept {
            static_assert(
                sizeof(Never*) == 0,
                "sketch: a crossover that ramps takes its ramp's length: write from_spec(spec, ramp_frames); 0 jumps");
            return catenae::unexpected(catenae::status::unsupported);
        }

        /// The design of a table at this length: the filter's `from_table()`, and a length above
        /// `crossover_max_ramp_frames` refused as its words are (`check::table_rejected`).
        static constexpr ramped_crossover_design from_table(const gs_type& g, const catenae::svf_numbers& numbers,
                                                            std::uint32_t frames) noexcept {
            catenae::check_always(frames <= crossover_max_ramp_frames, catenae::check::table_rejected);
            return ramped_crossover_design{filter_type::from_table(g, numbers), frames};
        }

        /// The length is written: this overload exists to say so.
        template <typename Never = void>
        static constexpr ramped_crossover_design from_table(const gs_type&              g,
                                                            const catenae::svf_numbers& numbers) noexcept {
            static_assert(sizeof(Never*) == 0, "sketch: a crossover that ramps takes its ramp's length: write "
                                               "from_table(g, numbers, ramp_frames); 0 jumps");
            return from_table(g, numbers, 0);
        }

        /// A copy with this filter, reached over the length this one was given.
        constexpr ramped_crossover_design with_filter(const filter_type& value) const noexcept {
            return ramped_crossover_design{value, ramp_frames};
        }

        /// A copy with this length.
        constexpr ramped_crossover_design with_ramp_frames(std::uint32_t value) const noexcept {
            return ramped_crossover_design{filter, value};
        }
    };


    /// The crossover. `Redesign` chooses its form, and the two forms are its two specialisations.
    template <typename S, std::size_t Ch, std::size_t Bands, std::size_t Order = 4, redesign Redesign = redesign::ramps>
    class crossover;


    /// The static form: its state is the sections' memory, it rests at zero, and a design set between
    /// calls runs from the next frame over the memory the old one left.
    template <typename S, std::size_t Ch, std::size_t Bands, std::size_t Order>
    class crossover<S, Ch, Bands, Order, redesign::steps> : public detail::crossover_base<S, Ch, Bands, Order> {
        using kernel = detail::crossover_kernel<S, Bands, Order>;

      public:
        using design_type = crossover_design<S, Bands, Order>; ///< what it runs
        using spec_type   = crossover_spec<S, Bands>;          ///< what its designer is asked for

        static constexpr bool rests_at_zero = true; ///< empty memory

        /// Each channel's memory, and nothing else.
        struct state {
            std::array<typename kernel::memory_type, Ch> ic; ///< each channel's sections, in the tree's order
        };

        using workspace = catenae::no_workspace; ///< nothing

        static_assert(sizeof(design_type) <= catenae::max_configuration_bytes,
                      "sketch: a crossover's design is at most 512 bytes: fewer bands, a lower order, or float");

        /// A crossover of a design.
        explicit constexpr crossover(const design_type& design) noexcept
        : m_design(design) {}

        /// The static form takes no ramp: this constructor exists to say so.
        template <typename Other, typename = decltype(std::declval<const Other&>().ramp_frames)>
        explicit constexpr crossover(const Other& other) noexcept
        : m_design(other.filter) {
            static_assert(sizeof(Other) == 0,
                          "sketch: the static form takes no ramp: a crossover that ramps is redesign::ramps");
        }

        /// The crossover of a spec, or the designer's status.
        static catenae::expected<crossover, catenae::status> from_spec(const spec_type& spec) noexcept {
            return catenae::made<crossover>(design_type::from_spec(spec));
        }

        /// The static form takes no ramp: this overload exists to say so.
        template <typename Frames>
        static catenae::expected<crossover, catenae::status> from_spec(const spec_type&, Frames) noexcept {
            static_assert(sizeof(Frames) == 0,
                          "sketch: the static form takes no ramp: a crossover that ramps is redesign::ramps");
            return catenae::unexpected(catenae::status::unsupported);
        }

        /// The design it runs.
        constexpr const design_type& design() const noexcept {
            return m_design;
        }

        /// A new design, run from the next frame. Between calls only.
        constexpr void set_design(const design_type& design) noexcept {
            m_design = design;
        }

        /// The static form takes no ramp: this overload exists to say so.
        template <typename Other, typename = decltype(std::declval<const Other&>().ramp_frames)>
        constexpr void set_design(const Other& other) noexcept {
            static_assert(sizeof(Other) == 0,
                          "sketch: the static form takes no ramp: a crossover that ramps is redesign::ramps");
            m_design = other.filter;
        }

        /// Every frame's bands.
        std::size_t run(state& st, workspace&, catenae::span<const S> in, catenae::span<S> out) const noexcept {
            const std::size_t frames = in.size() / Ch;
            if constexpr (catenae::detail::k_audit_level) {
                catenae::check_audit(out.size() >= frames * Bands * Ch, catenae::check::index_out_of_range);
                catenae::check_audit(catenae::detail::flush_to_zero_as_stated<S>(), catenae::check::flush_to_zero);
            }
            kernel::template rest<Ch, detail::resting_loop_of<redesign::steps>>(m_design.words(), st.ic, in.data(),
                                                                                out.data(), frames);
            return frames;
        }

        /// The design's `{nominal, deviation}`.
        catenae::stage_latency latency() const noexcept {
            return m_design.latency();
        }

        /// The design's exact tail.
        std::size_t tail_frames() const noexcept {
            return m_design.tail_frames();
        }

        /// The design's practical tail.
        std::size_t practical_tail_frames() const noexcept {
            return m_design.practical_tail_frames();
        }

        /// The design's residue.
        float flush_residue() const noexcept {
            return m_design.flush_residue();
        }

      private:
        design_type m_design;
    };


    /// The moving form: at rest the static form, bit for bit with contraction off, and a design whose
    /// `g` words are new is ramped to over its `ramp_frames`.
    template <typename S, std::size_t Ch, std::size_t Bands, std::size_t Order>
    class crossover<S, Ch, Bands, Order, redesign::ramps> : public detail::crossover_base<S, Ch, Bands, Order> {
        using kernel = detail::crossover_kernel<S, Bands, Order>;

      public:
        using design_type = ramped_crossover_design<S, Bands, Order>; ///< the filter and the ramp's length
        using filter_type = crossover_design<S, Bands, Order>;        ///< the static form's design
        using spec_type   = crossover_spec<S, Bands>;                 ///< what its designer is asked for

        /// Where the words are going, how far they have to go, and each channel's memory.
        struct state {
            typename kernel::gs_type                     goal;      ///< each crossover's `g` being ramped to
            typename kernel::gs_type                     step;      ///< what a frame adds to it
            typename kernel::gs_type                     floor;     ///< the lower end of the ramp
            std::uint32_t                                remaining; ///< frames of ramp left
            std::array<typename kernel::memory_type, Ch> ic;        ///< each channel's sections
        };

        using workspace = catenae::no_workspace; ///< nothing

        static_assert(sizeof(design_type) <= catenae::max_configuration_bytes,
                      "sketch: a crossover's design is at most 512 bytes: fewer bands, a lower order, or float");

        /// A crossover of a design. A filter alone is none, and is refused by the design's own words.
        explicit constexpr crossover(const design_type& design) noexcept
        : m_design(design) {}

        /// A crossover running `filter`, which ramps over `ramp_frames` when it is changed.
        constexpr crossover(const filter_type& filter, std::uint32_t ramp_frames) noexcept
        : m_design(filter, ramp_frames) {}

        /// The crossover of a spec that ramps over `ramp_frames`, or the designer's status.
        static catenae::expected<crossover, catenae::status> from_spec(const spec_type& spec,
                                                                       std::uint32_t    ramp_frames) noexcept {
            return catenae::made<crossover>(design_type::from_spec(spec, ramp_frames));
        }

        /// The length is written: this overload exists to say so.
        template <typename Never = void>
        static catenae::expected<crossover, catenae::status> from_spec(const spec_type&) noexcept {
            static_assert(
                sizeof(Never*) == 0,
                "sketch: a crossover that ramps takes its ramp's length: write from_spec(spec, ramp_frames); 0 jumps");
            return catenae::unexpected(catenae::status::unsupported);
        }

        /// The design it runs or is ramping to.
        constexpr const design_type& design() const noexcept {
            return m_design;
        }

        /// A new design, ramped to from the next call of a frame or more. Between calls only. A filter
        /// alone is refused by the design's own words.
        constexpr void set_design(const design_type& design) noexcept {
            m_design = design;
        }

        /// At the design, with no ramp running and empty memory.
        void reset(state& st) const noexcept {
            st.goal      = m_design.filter.g();
            st.step      = {};
            st.floor     = st.goal;
            st.remaining = 0;
            st.ic        = {};
        }

        /// Every frame's bands, ramping where the design's `g` words are new.
        std::size_t run(state& st, workspace&, catenae::span<const S> in, catenae::span<S> out) const noexcept {
            const std::size_t frames = in.size() / Ch;
            if constexpr (catenae::detail::k_audit_level) {
                catenae::check_audit(out.size() >= frames * Bands * Ch, catenae::check::index_out_of_range);
                catenae::check_audit(catenae::detail::flush_to_zero_as_stated<S>(), catenae::check::flush_to_zero);
            }
            if (frames == 0) {
                return 0;
            }
            // A ramp starts here and nowhere else, so the words it starts from are ones a frame ran:
            // a design set and replaced before any frame ran is never ramped from, but for the one the
            // stage was reset at.
            if (!detail::same_words(st.goal, m_design.filter.g())) {
                start(st);
            }
            const S* const from  = in.data();
            S* const       to    = out.data();
            std::size_t    frame = 0;
            for (; frame < frames && st.remaining > 1; ++frame) {
                --st.remaining;
                typename kernel::words_type w{};
                for (std::size_t s = 0; s < Bands - 1; ++s) {
                    w[s] = kernel::derive(word_at(st, s));
                }
                for (std::size_t c = 0; c < Ch; ++c) {
                    kernel::frame(w, st.ic[c], from[frame * Ch + c], to + frame * Bands * Ch + c, Ch);
                }
            }
            if (frame < frames) {
                // A ramp's last frame runs the design's own words, so it is a frame at rest, by this
                // form's function for one.
                st.remaining = 0;
                kernel::template rest<Ch, detail::resting_loop_of<redesign::ramps>>(
                    m_design.filter.words(), st.ic, from + frame * Ch, to + frame * Bands * Ch, frames - frame);
            }
            return frames;
        }

        /// The design's `{nominal, deviation}`. A ramp that is running is not in it.
        catenae::stage_latency latency() const noexcept {
            return m_design.filter.latency();
        }

        /// The design's exact tail. A ramp that is running is not in it.
        std::size_t tail_frames() const noexcept {
            return m_design.filter.tail_frames();
        }

        /// The design's practical tail. A ramp that is running is not in it.
        std::size_t practical_tail_frames() const noexcept {
            return m_design.filter.practical_tail_frames();
        }

        /// The design's residue.
        float flush_residue() const noexcept {
            return m_design.filter.flush_residue();
        }

      private:
        /// Crossover s's `g` with `st.remaining` frames left: the goal less the step times the frames
        /// left, not below the ramp's lower end; the goal itself with none left.
        static S word_at(const state& st, std::size_t s) noexcept {
            if (st.remaining == 0) {
                return st.goal[s];
            }
            const S word = st.goal[s] - st.step[s] * static_cast<S>(st.remaining);
            return word < st.floor[s] ? st.floor[s] : word;
        }

        /// A ramp from the words the last frame ran to the design's, or a jump: at a length of 0, and
        /// where a word the state holds is not finite, from which a ramp would not be either.
        void start(state& st) const noexcept {
            const typename kernel::gs_type goal = m_design.filter.g();
            typename kernel::gs_type       from{};
            bool                           finite = true;
            for (std::size_t s = 0; s < Bands - 1; ++s) {
                from[s] = word_at(st, s);
                finite  = finite && catenae::detail::svf_finite(from[s]);
            }
            const std::uint32_t asked =
                m_design.ramp_frames > crossover_max_ramp_frames ? crossover_max_ramp_frames : m_design.ramp_frames;
            const std::uint32_t ramp = finite ? asked : 0;
            for (std::size_t s = 0; s < Bands - 1; ++s) {
                const S now = from[s];
                st.goal[s]  = goal[s];
                if (ramp == 0) {
                    st.step[s]  = S{0};
                    st.floor[s] = goal[s];
                }
                else {
                    st.step[s]  = (goal[s] - now) / static_cast<S>(ramp);
                    st.floor[s] = now < goal[s] ? now : goal[s];
                }
            }
            st.remaining = ramp;
        }

        design_type m_design;
    };


} // namespace sketch

namespace catenae {

    template <typename S, std::size_t Ch, std::size_t Bands, std::size_t Order, sketch::redesign Redesign>
    struct is_stage<sketch::crossover<S, Ch, Bands, Order, Redesign>> : std::true_type {};

} // namespace catenae

#endif // SKETCH_CROSSOVER_H
