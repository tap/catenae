/// @file async.h
/// @brief `async`: the asynchronous converter, a junction between two clocks of nominally one
/// rate, which follows their ratio and absorbs it (D16, D19, PLAN.md 6.1 and 12).
///
/// | Contract   |                                                                              |
/// |------------|------------------------------------------------------------------------------|
/// | Ports      | `port<S, Ch>` pushed at the input clock, the same pulled at the output clock |
/// | Clocks     | independent, nominally 1:1; it follows `max_deviation_ppm` (1,000 by default) |
/// | Configured | `Capacity`, the `Target` backlog, the largest `Push`, the `Bank`; the servo's |
/// |            | gains by `make(rate, spec)`, a constant expression; a made bank's view       |
/// | State      | the ring, its words, the servo's and the resampler's memory; at rest all zero |
/// | Fill       | silence until the backlog holds `Target` and a window of the bank's taps;   |
/// |            | then the oldest frames above them are discarded, as a handoff's are (D51), |
/// |            | the window primed, the servo seeded, and 64 frames fade in                 |
/// | Rate       | each output frame advances the read position 1 + the servo's estimate input |
/// |            | frames (catenae/detail/async_resampler.h, catenae/async_servo.h)            |
/// | Serves     | pulls of up to `Target` - `Push` - 8 frames, any pattern (`serves`); a push |
/// |            | may be smaller than `Push`, never larger                                     |
/// | Underrun   | the frames made, then silence; one underrun; it fills again, the estimate kept |
/// | Overrun    | a push keeps what fits, the newest dropped; above max(3 Target, 2 Target + |
/// |            | taps) the backlog drops to `Target` (a resync)                              |
/// | Latency    | nominal `Target` + the bank's group delay in source frames, within `Push` +  |
/// |            | 8 of it once locked                                                          |
/// | Report     | phase, estimate (ppm), smoothed backlog, underruns, overruns, resyncs      |
/// | Formats    | float, double, q15, q31, Q4.27: the ring and the resampler in S, the servo  |
/// |            | in float                                                                    |
/// | Quality    | SNR of a 997 Hz sine at half scale, +200 ppm, a frame a push and a pull, the |
/// |            | last of 40 s; fast, balanced, program, transparent: float 110.7, 142.3,     |
/// |            | 136.8, 141.1 dB; double 110.7, 158.2, 138.1, 172.3; q15 78.3, 76.1, 77.8,   |
/// |            | 76.3; q31 and Q4.27 110.7, 158.1, 138.1, 168.0 (x86-64, GCC 13,             |
/// |            | `ctest -R ConverterQuality -V`); each pinned 1 dB under, and at no less    |
/// |            | than SampleRateTap's converter in that scenario less 1 dB                   |
/// | Limits     | it may stay in acquisition, served, where pulls and pushes repeat only every|
/// |            | few thousand frames (31 beside 32), at 500 ppm or more with block pushes,  |
/// |            | or behind a block larger than its request (`steady<>`, F1); where whole    |
/// |            | blocks beat slowly its estimate follows the beat (at 200 ppm, 48 beside 64 |
/// |            | within 25 ppm, 32 beside 32 within 150); each pinned by a test             |
/// | Method     | SampleRateTap's basic_converter at 4496888, NOTICE.md; the target's rule new |
/// | Rationale  | D16, D19, D24, D42, D51, D52, PLAN.md 6.1 and 12                              |
///
/// @req{CAT-ASYNC-001} With 32-frame pushes and pulls of 24, 25, 26 or 48, of 26 and 25 or of 43
/// and 42 in turn, at +/-200 ppm, it locks (track or quiet) within 5 s, never underruns, and its
/// estimate over whole beats is within 1 ppm; with pulls of 31, or at +/-1,000 ppm, it never
/// underruns and its estimate is within 5 ppm.
/// @req{CAT-ASYNC-002} Behind `fed_by` it locks with no underrun at CF's patterns: a 128-frame
/// block at 64-frame requests, a chain by 4 at 102, by 3/2 at 64, and the block in `steady<>` at
/// 160; bare behind the block at 160 it is served, and at +200 ppm stays in acquisition (F1).
/// @req{CAT-ASYNC-003} `serves(p, q)` is true exactly when p + `Push` + 8 is at most `Target`;
/// a larger pull, a push above `Push`, or input not of whole frames is a boundary failure, and
/// `fed_by` behind a target too small does not compile.
/// @req{CAT-ASYNC-004} Silence until the backlog holds `Target` and the bank's taps, then 64
/// frames fade in; an underrun, an overrun, a resync at the high water each count once;
/// `restart` empties it and forgets; `reset` leaves every word zero but the ring's frames.
/// @req{CAT-ASYNC-005} Two threads move every frame through it untorn and in order, `report`
/// readable from a third, under the thread sanitizer and with a timer interrupt as producer.
/// @req{CAT-ASYNC-006} A 997 Hz sine at half scale, +200 ppm, a frame a push and pull, comes
/// out after 40 s at the card's SNR in each format, and at no less than SampleRateTap's
/// converter of the profile less 1 dB in float, q15 and q31.
/// @req{CAT-ASYNC-007} The step is the estimate times 2^64 toward zero, the cast's value at every
/// float within the clamp, from the float's bits: the float image links no software double.
// Copyright 2026 Timothy Place and the catenae contributors
#ifndef CATENAE_ASYNC_H
#define CATENAE_ASYNC_H

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <type_traits>

#include "catenae/async_bank.h"
#include "catenae/async_servo.h"
#include "catenae/check.h"
#include "catenae/compiler.h"
#include "catenae/detail/abi.h"
#include "catenae/detail/async_resampler.h"
#include "catenae/detail/shift.h"
#include "catenae/expected.h"
#include "catenae/fwd.h"
#include "catenae/junction_traits.h"
#include "catenae/port.h"
#include "catenae/ratio.h"
#include "catenae/sample_format.h"
#include "catenae/sample_traits.h"
#include "catenae/span.h"

namespace catenae {
    inline namespace CATENAE_ABI {

        /// Where the converter is, as its report's first word.
        enum class async_phase : std::uint32_t {
            filling, ///< buffering until the backlog reaches its target (zero: at rest)
            acquire, ///< paying out, the servo wide
            track,   ///< locked, following the beat of pushes against pulls
            quiet,   ///< locked, narrow
        };

        /// What any thread may read of an `async`: each field one 32-bit word, read on its own.
        struct async_report {
            async_phase   phase;       ///< filling, acquire, track or quiet
            float         ppm;         ///< the estimate of f_in / f_out - 1, in ppm
            float         fill_frames; ///< the quiet cascade's smoothed backlog
            std::uint32_t underruns;   ///< pulls it could not fill
            std::uint32_t overruns;    ///< pushes it could not hold
            std::uint32_t resyncs;     ///< backlogs dropped to the target at the high water
        };

        namespace detail {
            /// A bank's table in S: a ROM bank's constant, or a made bank's view.
            template <typename S, typename Bank>
            struct async_table_of {
                static const async_coefficient_t<S>* get(const Bank&) noexcept {
                    return Bank::template table<S>().data();
                }
            };
            template <typename S, typename B, std::size_t Phases, std::size_t Taps>
            struct async_table_of<S, async_bank_design<B, Phases, Taps>> {
                static_assert(std::is_same<B, S>::value, "catenae: an async's made bank is of its own sample format");
                static const async_coefficient_t<S>* get(const async_bank_design<B, Phases, Taps>& bank) noexcept {
                    return bank.table().data();
                }
            };

            /// x 2^64 toward zero, for |x| below 2^-1, from the float's bits: the value the cast
            /// gives, without the conversion routine, which reaches software double on a core
            /// with no double FPU (libgcc's __aeabi_f2ulz).
            inline std::int64_t async_q64(float x) noexcept {
                std::uint32_t bits = 0;
                std::memcpy(&bits, &x, sizeof bits);
                const auto exponent = static_cast<int>((bits >> 23u) & 0xffu);
                if (exponent == 0) {
                    return 0; // zero, or below 2^-126: under 2^-62 a step
                }
                const std::uint64_t mantissa  = (bits & 0x7fffffu) | 0x800000u; // x = m 2^(e - 150)
                const int           shift     = exponent - 150 + 64;            // x 2^64 = m 2^shift
                std::uint64_t       magnitude = 0;
                if (shift >= 0) {
                    magnitude = mantissa << static_cast<unsigned>(shift); // below 2^63 for |x| < 2^-1
                }
                else if (shift > -64) {
                    magnitude = mantissa >> static_cast<unsigned>(-shift);
                }
                const auto value = static_cast<std::int64_t>(magnitude);
                return (bits & 0x80000000u) != 0u ? -value : value;
            }

            /// A frame of the fade-in, `k` of 64: x k / 64, rounded in a fixed format.
            template <typename T>
            T async_fade(T x, std::uint32_t k) noexcept {
                if constexpr (std::is_floating_point<T>::value) {
                    return x * (static_cast<T>(k) / T{64});
                }
                else {
                    return static_cast<T>(shift_right<std::int64_t>(static_cast<std::int64_t>(x) * k + 32, 6));
                }
            }
        } // namespace detail

        /// @brief The asynchronous converter for `Ch` channels of S: a ring of `Capacity` frames,
        /// pushes of up to `Push`, a backlog held at `Target`, a fractional resampler over
        /// `Bank` and a servo between them.
        template <typename S, std::size_t Ch, std::size_t Capacity, std::size_t Target, std::size_t Push,
                  typename Bank = async_balanced>
        class basic_async {
          public:
            using sink_port   = port<S, Ch>; ///< what push takes
            using source_port = port<S, Ch>; ///< what pull fills

          private:
            using value_type = storage_t<S>;
            using kernel     = detail::async_resampler<value_type, Ch, Bank::phases, Bank::taps, 16>;
            using table_of   = detail::async_table_of<S, Bank>;

          public:
            /// Frames a target holds beyond a pull and a push: what the servo's breathing takes.
            static constexpr std::size_t margin_frames = 8;
            /// The backlog above which it drops to `Target`: SampleRateTap's high water.
            static constexpr std::size_t high_water_frames =
                3 * Target > 2 * Target + Bank::taps ? 3 * Target : 2 * Target + Bank::taps;
            static constexpr std::size_t fade_frames = 64; ///< the fade-in after a fill

            static_assert(Ch >= 1, "catenae: an async has at least one channel");
            static_assert(Capacity != 0 && (Capacity & (Capacity - 1)) == 0,
                          "catenae: an async's capacity is a power of two");
            static_assert(Capacity <= 0x80000000u, "catenae: an async holds at most 2^31 frames");
            static_assert(Push != 0 && Target > Push + margin_frames,
                          "catenae: an async's target holds a push, its margin of 8 and at least a frame of pull");
            static_assert(high_water_frames + Push <= Capacity,
                          "catenae: an async's capacity holds its high water and a push");

            static constexpr clocks      clocking = clocks::independent; ///< two clocks
            static constexpr ratio       rate_ratio{1, 1};               ///< nominally a frame for a frame
            static constexpr std::size_t capacity_frames = Capacity;     ///< a power of two
            static constexpr std::size_t target_frames   = Target;       ///< the backlog it holds
            static constexpr std::size_t largest_push    = Push;         ///< the producer's largest push
            static constexpr std::size_t largest_pull    = Target - Push - margin_frames; ///< what it serves

            /// The ring, the words the two sides share, and the consumer's own memory: plain
            /// storage, at rest all zero.
            struct state {
                std::array<value_type, Capacity * Ch> ring;      ///< frame f at f % Capacity
                std::uint32_t                         head;      ///< frames pushed, wrapping; the producer's
                std::uint32_t                         tail;      ///< frames read or dropped; the consumer's
                std::uint32_t                         overruns;  ///< the producer's count
                std::uint32_t                         underruns; ///< the consumer's count
                std::uint32_t                         resyncs;   ///< the consumer's count
                std::uint32_t                         phase;     ///< the published async_phase
                float                                 ppm;       ///< the published estimate
                float                                 fill;      ///< the published smoothed backlog
                // The consumer's own, read by no other thread.
                std::uint32_t          running;   ///< 1 once primed, 0 while filling
                std::uint32_t          fade_left; ///< frames of the fade-in still to apply
                async_servo_state      servo;     ///< the loop's memory
                typename kernel::state resampler; ///< the history, the chunk, the phase
            };
            using report_type = async_report; ///< what report returns

            /// The default configuration: the servo's defaults at 48 kHz, a ROM bank.
            template <typename B = Bank, std::enable_if_t<std::is_empty<B>::value, int> = 0>
            constexpr basic_async() noexcept
                : m_servo(*async_servo::make(async_servo_spec{}, 48000.0, static_cast<std::uint32_t>(Push)))
                , m_bank() {}

            /// A configuration at `rate_hz`, the servo's tuning `spec`: the servo's statuses.
            /// Outside the audio path; a constant expression.
            template <typename B = Bank, std::enable_if_t<std::is_empty<B>::value, int> = 0>
            static constexpr expected<basic_async, status> make(double                  rate_hz,
                                                                const async_servo_spec& spec = {}) noexcept {
                const expected<async_servo, status> servo =
                    async_servo::make(spec, rate_hz, static_cast<std::uint32_t>(Push));
                if (!servo) {
                    return unexpected(servo.error());
                }
                return basic_async(*servo, Bank{});
            }

            /// A configuration over a made bank, which it views.
            template <typename B = Bank, std::enable_if_t<!std::is_empty<B>::value, int> = 0>
            static constexpr expected<basic_async, status> make(double rate_hz, const Bank& bank,
                                                                const async_servo_spec& spec = {}) noexcept {
                const expected<async_servo, status> servo =
                    async_servo::make(spec, rate_hz, static_cast<std::uint32_t>(Push));
                if (!servo) {
                    return unexpected(servo.error());
                }
                return basic_async(*servo, bank);
            }

            /// Whether pulls of up to `largest` frames are served, in any pattern: the target
            /// holds the pull, a push and the margin. The quantum does not enter: the resampler
            /// takes fractional input.
            static constexpr bool serves(std::size_t largest, std::size_t quantum) noexcept {
                return quantum != 0 && largest != 0 && largest + Push + margin_frames <= Target;
            }

            /// The offset and drift it follows, in ppm.
            float tolerance_ppm() const noexcept { return m_servo.tolerance_ppm(); }
            /// The servo's gains.
            constexpr const async_servo& servo() const noexcept { return m_servo; }

            /// The producer's thread, and only it: up to `Push` frames. Returns the frames kept;
            /// the rest, the newest, are dropped and counted as one overrun.
            [[nodiscard]] std::size_t push(state& st, span<const value_type> in) const noexcept {
                detail::check_always(in.size() % Ch == 0, check::input_not_whole_frames);
                const std::size_t asked = in.size() / Ch;
                detail::check_always(asked <= Push, check::push_too_large);
                const std::uint32_t head  = detail::atomic_load_relaxed(st.head);
                const std::uint32_t tail  = detail::atomic_load_acquire(st.tail);
                const std::size_t   room  = Capacity - static_cast<std::size_t>(head - tail);
                const std::size_t   taken = std::min(asked, room);
                copy_in(st, head, in.data(), taken);
                detail::atomic_store_release(st.head, head + static_cast<std::uint32_t>(taken));
                if (taken < asked) {
                    detail::atomic_store_relaxed(st.overruns, detail::atomic_load_relaxed(st.overruns) + 1u);
                }
                return taken;
            }

            /// The consumer's thread, and only it: exactly `out`, up to `largest_pull` frames.
            /// Silence while filling and after an underrun. Returns the frames made from input.
            [[nodiscard]] std::size_t pull(state& st, span<value_type> out) const noexcept {
                detail::check_always(out.size() % Ch == 0, check::input_not_whole_frames);
                const std::size_t frames = out.size() / Ch;
                detail::check_always(frames <= largest_pull, check::pull_too_large);
                std::uint32_t backlog = backlog_of(st);
                if (st.running == 0u) {
                    if (backlog < Target + Bank::taps) {
                        std::fill(out.begin(), out.end(), value_type{});
                        publish(st);
                        return 0;
                    }
                    start(st);
                    backlog = backlog_of(st);
                }
                if (backlog > high_water_frames) {
                    backlog = resync(st, backlog);
                }
                const float        estimate = detail::async_servo_update(m_servo, st.servo, static_cast<float>(Target),
                                                                         static_cast<float>(backlog) + fraction(st),
                                                                         static_cast<std::uint32_t>(frames));
                const std::int64_t step     = detail::async_q64(estimate);
                auto pop = [&st](value_type* dst, std::size_t most) noexcept { return pop_frames(st, dst, most); };
                const std::size_t made =
                    kernel::process(st.resampler, table_of::get(m_bank), out.data(), frames, step, pop);
                fade_in(st, out.data(), made);
                if (made < frames) { // an underrun: pad, and fill again keeping the estimate
                    std::fill(out.begin() + static_cast<std::ptrdiff_t>(made * Ch), out.end(), value_type{});
                    detail::atomic_store_relaxed(st.underruns, detail::atomic_load_relaxed(st.underruns) + 1u);
                    st.running = 0u;
                    detail::async_servo_restart(m_servo, st.servo, true, static_cast<float>(Target));
                }
                publish(st);
                return made;
            }

            /// The consumer's thread, while the producer runs: what is buffered is discarded, the
            /// estimate forgotten, and it fills again.
            void restart(state& st) const noexcept {
                kernel::reset(st.resampler);
                detail::atomic_store_release(st.tail, detail::atomic_load_acquire(st.head));
                detail::async_servo_restart(m_servo, st.servo, false, static_cast<float>(Target));
                st.running   = 0u;
                st.fade_left = 0u;
                publish(st);
            }

            /// Empty, its counts zero, the servo and the resampler at rest: as a static state is
            /// before first use. Only while neither side runs.
            void reset(state& st) const noexcept {
                detail::atomic_store_relaxed(st.head, 0u);
                detail::atomic_store_relaxed(st.tail, 0u);
                detail::atomic_store_relaxed(st.overruns, 0u);
                detail::atomic_store_relaxed(st.underruns, 0u);
                detail::atomic_store_relaxed(st.resyncs, 0u);
                detail::atomic_store_relaxed(st.phase, 0u);
                detail::atomic_store_relaxed(st.ppm, 0.0f);
                detail::atomic_store_relaxed(st.fill, 0.0f);
                st.running   = 0u;
                st.fade_left = 0u;
                st.servo     = async_servo_state{};
                st.resampler = typename kernel::state{};
            }

            /// Any thread: each field read on its own.
            report_type report(const state& st) const noexcept {
                // The atomic loads take a word they may read-modify-write (MSVC's), so the shared
                // state is reached through a non-const view, as handoff's report does.
                state& shared = const_cast<state&>(st);
                return report_type{static_cast<async_phase>(detail::atomic_load_relaxed(shared.phase)),
                                   detail::atomic_load_relaxed(shared.ppm),
                                   detail::atomic_load_relaxed(shared.fill),
                                   detail::atomic_load_relaxed(shared.underruns),
                                   detail::atomic_load_relaxed(shared.overruns),
                                   detail::atomic_load_relaxed(shared.resyncs)};
            }

            /// Any thread: `Target` and the bank's group delay in source frames, within `Push`
            /// and the margin of it once locked.
            junction_latency latency(const state&) const noexcept {
                return {static_cast<float>(Target)
                            + static_cast<float>(Bank::group_delay.up) / static_cast<float>(Bank::group_delay.down),
                        static_cast<float>(Push + margin_frames)};
            }

          private:
            constexpr basic_async(const async_servo& servo, const Bank& bank) noexcept
                : m_servo(servo)
                , m_bank(bank) {}

            /// The ring's backlog as the consumer sees it, and the frames staged in the resampler.
            static std::uint32_t backlog_of(state& st) noexcept {
                const std::uint32_t head = detail::atomic_load_acquire(st.head);
                const std::uint32_t tail = detail::atomic_load_relaxed(st.tail);
                return head - tail + static_cast<std::uint32_t>(kernel::buffered_frames(st.resampler));
            }

            /// The read position's fraction, in [0, 1), from its top 24 bits.
            static float fraction(const state& st) noexcept {
                return static_cast<float>(static_cast<std::uint32_t>(st.resampler.phase >> 40u)) * 0x1p-24f;
            }

            /// The target and a window are buffered: the oldest frames above them discarded, as a
            /// handoff discards them (D51), so a start sees `Target` whenever it comes; then prime,
            /// seed the servo, keep its estimate.
            void start(state& st) const noexcept {
                kernel::reset(st.resampler);
                const std::uint32_t tail   = detail::atomic_load_relaxed(st.tail);
                const std::uint32_t head   = detail::atomic_load_acquire(st.head);
                const std::uint32_t needed = static_cast<std::uint32_t>(Target + Bank::taps);
                detail::atomic_store_release(st.tail, head - tail > needed ? head - needed : tail);
                auto pop = [&st](value_type* dst, std::size_t most) noexcept { return pop_frames(st, dst, most); };
                static_cast<void>(kernel::prime(st.resampler, pop)); // the backlog holds a window
                detail::async_servo_restart(m_servo, st.servo, true, static_cast<float>(backlog_of(st)));
                st.running   = 1u;
                st.fade_left = static_cast<std::uint32_t>(fade_frames);
            }

            /// A backlog above the high water: what is above the target dropped from the ring
            /// (frames staged in the resampler cannot be), the smoothers seeded. The new backlog.
            static std::uint32_t resync(state& st, std::uint32_t backlog) noexcept {
                const std::uint32_t tail = detail::atomic_load_relaxed(st.tail);
                const std::uint32_t head = detail::atomic_load_acquire(st.head);
                const std::uint32_t drop = std::min(head - tail, backlog - static_cast<std::uint32_t>(Target));
                detail::atomic_store_release(st.tail, tail + drop);
                detail::atomic_store_relaxed(st.resyncs, detail::atomic_load_relaxed(st.resyncs) + 1u);
                const std::uint32_t now = backlog_of(st);
                detail::async_servo_seed(st.servo, static_cast<float>(now) + fraction(st));
                return now;
            }

            /// A linear ramp over the first `fade_frames` frames after a fill.
            static void fade_in(state& st, value_type* out, std::size_t made) noexcept {
                const std::size_t n    = std::min<std::size_t>(made, st.fade_left);
                const std::size_t done = fade_frames - st.fade_left;
                for (std::size_t f = 0; f < n; ++f) {
                    const auto k = static_cast<std::uint32_t>(done + f + 1);
                    for (std::size_t c = 0; c < Ch; ++c) {
                        out[f * Ch + c] = detail::async_fade(out[f * Ch + c], k);
                    }
                }
                st.fade_left -= static_cast<std::uint32_t>(n);
            }

            /// The phase word, the estimate and the smoothed backlog, for `report`.
            static void publish(state& st) noexcept {
                std::uint32_t phase = 0u;
                if (st.running != 0u) {
                    phase = 1u + static_cast<std::uint32_t>(st.servo.stage);
                }
                detail::atomic_store_relaxed(st.phase, phase);
                detail::atomic_store_relaxed(st.ppm, st.servo.estimate * 1e6f);
                detail::atomic_store_relaxed(st.fill, st.servo.quiet[2]);
            }

            /// The consumer's read of up to `most` frames from the ring into `dst`.
            static std::size_t pop_frames(state& st, value_type* dst, std::size_t most) noexcept {
                const std::uint32_t tail  = detail::atomic_load_relaxed(st.tail);
                const std::uint32_t head  = detail::atomic_load_acquire(st.head);
                const std::size_t   given = std::min(most, static_cast<std::size_t>(head - tail));
                const std::size_t   start = (tail & static_cast<std::uint32_t>(Capacity - 1u)) * Ch;
                const std::size_t   first = std::min(given * Ch, Capacity * Ch - start);
                std::copy(st.ring.begin() + static_cast<std::ptrdiff_t>(start),
                          st.ring.begin() + static_cast<std::ptrdiff_t>(start + first), dst);
                std::copy(st.ring.begin(), st.ring.begin() + static_cast<std::ptrdiff_t>(given * Ch - first),
                          dst + first);
                detail::atomic_store_release(st.tail, tail + static_cast<std::uint32_t>(given));
                return given;
            }

            /// `frames` frames from `values` into the ring from frame `at`, in at most two runs.
            static void copy_in(state& st, std::uint32_t at, const value_type* values, std::size_t frames) noexcept {
                const std::size_t start = (at & static_cast<std::uint32_t>(Capacity - 1u)) * Ch;
                const std::size_t first = std::min(frames * Ch, Capacity * Ch - start);
                std::copy(values, values + first, st.ring.begin() + static_cast<std::ptrdiff_t>(start));
                std::copy(values + first, values + frames * Ch, st.ring.begin());
            }

            async_servo m_servo;
            Bank        m_bank;
        };

        template <typename S, std::size_t Ch, std::size_t Capacity, std::size_t Target, std::size_t Push, typename Bank>
        struct is_junction<basic_async<S, Ch, Capacity, Target, Push, Bank>> : std::true_type {};
        template <typename S, std::size_t Ch, std::size_t Capacity, std::size_t Target, std::size_t Push, typename Bank>
        struct holds_view<basic_async<S, Ch, Capacity, Target, Push, Bank>> : holds_view<Bank> {};

        /// The float converter.
        template <std::size_t Ch, std::size_t Capacity, std::size_t Target, std::size_t Push,
                  typename Bank = async_balanced>
        using async = basic_async<float, Ch, Capacity, Target, Push, Bank>;
        /// The double converter, the golden model.
        template <std::size_t Ch, std::size_t Capacity, std::size_t Target, std::size_t Push,
                  typename Bank = async_balanced>
        using async_f64 = basic_async<double, Ch, Capacity, Target, Push, Bank>;
        /// The Q15 converter.
        template <std::size_t Ch, std::size_t Capacity, std::size_t Target, std::size_t Push,
                  typename Bank = async_balanced>
        using async_q15 = basic_async<q15, Ch, Capacity, Target, Push, Bank>;
        /// The Q31 converter.
        template <std::size_t Ch, std::size_t Capacity, std::size_t Target, std::size_t Push,
                  typename Bank = async_balanced>
        using async_q31 = basic_async<q31, Ch, Capacity, Target, Push, Bank>;
        /// The Q4.27 converter: Q31's arithmetic, a headroom format.
        template <std::size_t Ch, std::size_t Capacity, std::size_t Target, std::size_t Push,
                  typename Bank = async_balanced>
        using async_q4_27 = basic_async<q4_27, Ch, Capacity, Target, Push, Bank>;

    } // namespace CATENAE_ABI
} // namespace catenae

#endif // CATENAE_ASYNC_H
