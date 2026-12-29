// Copyright 2026 Timothy Place

/// @file band_meter.h
/// @brief `band_meter<S, Ch, Bands, Sections, Hop, Channels>`: an analyzer that reads the level in
/// each band of a filter bank, a real-time analyzer's meter (the design's MB12).
///
/// Throwaway (docs/sketches/multiband). The meter holds the static filter bank's design and its
/// memory, runs the bank's own kernel over the frames it is shown and keeps, for each band and
/// channel, a mean square with exponential time weighting: `m += (y^2 - m) a` every frame, y the
/// band's output and `a = 1 - exp(-1 / T)`, T the time constant in frames. Under `catenae::tap` it
/// stands in a chain and passes its signal untouched.
///
/// The time constant is the design's, made from a spec that says it in frames: a rate is known at
/// run time, and a display that switches from one weighting to the other sets a design between
/// calls, as `catenae::ppm_meter` takes its ballistics. `time_weighting_fast(rate)` and
/// `time_weighting_slow(rate)` are the frames of 125 ms and of 1 s, the two time weightings sound
/// level meters name F and S (IEC 61672-1, as its clause on time weighting is recalled; the
/// standard was not read for this sketch, and no class of IEC 61260-1 or IEC 61672-1 is claimed).
/// `Hop` is the type's: a result is the levels as they stood at the last whole hop, by default 480
/// frames, 10 ms at 48 kHz. `Channels` is the type's too: `each`, a level a band and a channel, or
/// `summed`, a band's levels added over the channels.
///
/// A reading is a mean square, 1/2 for a sine of amplitude 1 at a band's centre; `decibels()` is 10
/// log10 of one, off the audio path, 0 dB for a mean square of 1. At each whole hop, and nowhere
/// else, a level below the format's smallest normal value becomes 0, so no result depends on how the
/// frames were split into calls, on a thread that flushes subnormals and on one that does not; one
/// that is not a number stays so until a reset.
///
/// A level has a dead band. Its step is `(y^2 - m) a`, and a step under half the level's last place
/// leaves it where it stands, so a level stops short of a steady square by up to half its last place
/// over `a`: T 2^-24 of itself in float, a time constant of T frames, which is 0.012 dB at 48,000 frames
/// and a sixteenth, 0.26 dB low where it rose and 0.28 high where it fell, at the longest. A band whose
/// square moves within the time constant dithers its own rounding and stops nearer (bank/README.md). A
/// time constant is at most `longest_time_constant_frames`, 2^(digits - 4) frames of the format,
/// where that dead band is a sixteenth: 1,048,576 in float, 21.8 s at 48 kHz, and 2^49 in double. A
/// longer average is refused in float and is double's.
///
/// The meter is held to the bytes a stage may be, since `tap` is a stage and its configuration is
/// the analyzer's: its design holds the bank's, by value where that fits and by view beyond, and a
/// meter that views says so, as does the `tap` over it.
///
/// | Contract   |                                                                                        |
/// |------------|----------------------------------------------------------------------------------------|
/// | Reads      | `port<S, Ch>`                                                                          |
/// | Result     | `std::array<S, Bands * Lanes>`, mean squares: band b's lane c at `b * Lanes + c`,      |
/// |            | Lanes `Ch` for `each` and 1 for `summed`; every `Hop` frames                           |
/// | Configured | a `band_meter_design<S, Bands, Sections>`: the bank's design and the coefficient       |
/// | Made by    | `from_spec(spec)`, `from_spec(spec, table)` where the bank's design views, or          |
/// |            | `from_table(bank, coefficient)`, checked: the coefficient of 1 to 2^(digits - 4)       |
/// |            | frames, as a spec's                                                                    |
/// | Held       | the bank's edge: a band whose upper edge would pass 0.49 of the rate reads low         |
/// | Refused    | the bank's refusals; `invalid_argument`: a time constant not finite or not above 0;    |
/// |            | `out_of_range`: one below a frame, or above 2^(digits - 4) frames of the format        |
/// | State      | the bank's memory, a level a band and a channel, the latest result, two counts;        |
/// |            | at rest all zero                                                                       |
/// | Cost       | `Bands * Sections * Ch` sections a frame, and two multiplies and two adds a band's     |
/// |            | channel                                                                                |
/// | Formats    | float and double                                                                       |
/// | Limits     | a level's dead band, T 2^-24 of it in float: 0.28 dB at the longest time constant,     |
/// |            | 0.012 at 48,000 frames; the bank's own                                                 |
///
/// Of `catenae::detail` it names `power_db` and `reading_t`, with the filter bank's names.

#ifndef SKETCH_BAND_METER_H
#define SKETCH_BAND_METER_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <type_traits>

#include "catenae/analyzer_traits.h"
#include "catenae/detail/meter.h"
#include "catenae/tap.h"
#include "sketch/filter_bank.h"

namespace sketch {


    /// What a result holds of the channels.
    enum class meter_channels : std::uint8_t {
        each,   ///< a level a band and a channel
        summed, ///< a band's levels added over the channels
    };


    /// The frames of time weighting F, 125 ms, at `rate` frames a second.
    template <typename R, typename Rate>
    constexpr R time_weighting_fast(Rate rate) noexcept {
        return static_cast<R>(rate) * static_cast<R>(0.125);
    }


    /// The frames of time weighting S, 1 s, at `rate` frames a second.
    template <typename R, typename Rate>
    constexpr R time_weighting_slow(Rate rate) noexcept {
        return static_cast<R>(rate);
    }


    /// What a meter's design is made from: the bank's spec and the time constant, in frames. A default
    /// spec is the default bank's, read with the F weighting at 48 kHz.
    template <typename S, std::size_t Bands>
    struct band_meter_spec {
        using real = typename filter_bank_spec<S, Bands>::real; ///< the type the designer works in

        filter_bank_spec<S, Bands> bank;                              ///< the bands and how each is read
        real                       time_constant_frames = real{6000}; ///< F at 48 kHz

        /// A copy with this `bank`.
        constexpr band_meter_spec with_bank(const filter_bank_spec<S, Bands>& value) const noexcept {
            return catenae::with(*this, &band_meter_spec::bank, value);
        }

        /// A copy with this `time_constant_frames`.
        constexpr band_meter_spec with_time_constant_frames(real value) const noexcept {
            return catenae::with(*this, &band_meter_spec::time_constant_frames, value);
        }
    };


    namespace detail {

        // `1 - exp(-1 / frames)`, by `expm1`, in the type it is given
        // (bank/filter_bank_design.cpp).
        float  meter_coefficient(float frames) noexcept;
        double meter_coefficient(double frames) noexcept;

        /// The longest time constant a meter takes, in frames: 2^(digits - 4) of the format, where a
        /// level's dead band, T 2^-digits of it, is a sixteenth.
        template <typename T>
        constexpr T k_meter_longest_frames =
            static_cast<T>(std::uint64_t{1} << static_cast<unsigned>(std::numeric_limits<T>::digits - 4));

        /// The least coefficient a meter steps by: `c (1 - c)`, c the reciprocal of the longest time
        /// constant, which lies between that time constant's coefficient, `c - c^2 / 2` and a little,
        /// and the next whole frame's.
        template <typename T>
        constexpr T k_meter_least_coefficient =
            (T{1} / k_meter_longest_frames<T>)*(T{1} - T{1} / k_meter_longest_frames<T>);

        /// The largest coefficient a meter steps by, that of the shortest time constant, one frame:
        /// `1 - 1 / e`, and four of its last places over, since a maths library's `expm1` may round
        /// its own up.
        template <typename T>
        constexpr T k_meter_largest_coefficient =
            static_cast<T>(0.632120558828557678404476229838539) * (T{1} + T{4} * std::numeric_limits<T>::epsilon());

        /// Whether a coefficient is one a meter steps by: at least the longest time constant's, at
        /// most the shortest's.
        template <typename T>
        constexpr bool meter_coefficient_accepted(T a) noexcept {
            return a >= k_meter_least_coefficient<T> && a <= k_meter_largest_coefficient<T>;
        }

    } // namespace detail


    /// What a meter is configured by: the bank's design and the step's coefficient. A class: only
    /// `from_spec()` and `from_table()` make one.
    template <typename S, std::size_t Bands, std::size_t Sections = 1>
    class band_meter_design {
      public:
        using bank_type    = filter_bank_design<S, Bands, Sections>; ///< the bank's design
        using section_type = typename bank_type::section_type;       ///< one section's words
        using spec_type    = band_meter_spec<S, Bands>;              ///< what it is made from

        /// Whether the bank's sections are held by value.
        static constexpr bool holds_by_value = bank_type::holds_by_value;

        /// The longest time constant a design is made of, in frames: 2^(digits - 4) of the format,
        /// 1,048,576 in float and 2^49 in double.
        static constexpr typename spec_type::real longest_time_constant_frames =
            detail::k_meter_longest_frames<typename spec_type::real>;

        /// A design whose bank is held by value, or the designer's status. Outside the audio path.
        static catenae::expected<band_meter_design, catenae::status> from_spec(const spec_type& spec) noexcept {
            const catenae::expected<S, catenae::status> a = coefficient_of(spec.time_constant_frames);
            if (!a) {
                return catenae::unexpected(a.error());
            }
            const catenae::expected<bank_type, catenae::status> bank = bank_type::from_spec(spec.bank);
            if (!bank) {
                return catenae::unexpected(bank.error());
            }
            return band_meter_design(*bank, *a);
        }

        /// A design whose bank views `table`, which its caller keeps, or the designer's status.
        /// Outside the audio path.
        static catenae::expected<band_meter_design, catenae::status>
        from_spec(const spec_type& spec, catenae::span<section_type, Bands * Sections> table) noexcept {
            const catenae::expected<S, catenae::status> a = coefficient_of(spec.time_constant_frames);
            if (!a) {
                return catenae::unexpected(a.error());
            }
            const catenae::expected<bank_type, catenae::status> bank = bank_type::from_spec(spec.bank, table);
            if (!bank) {
                return catenae::unexpected(bank.error());
            }
            return band_meter_design(*bank, *a);
        }

        /// A design from a bank's design and a coefficient, checked: the coefficient at least the
        /// longest time constant's and at most the shortest's, one frame's. One that fails does not
        /// initialise a constant; at run time it reaches the handler.
        static constexpr band_meter_design from_table(const bank_type& bank, S coefficient) noexcept {
            catenae::check_always(detail::meter_coefficient_accepted(coefficient), catenae::check::table_rejected);
            return band_meter_design(bank, coefficient);
        }

        /// The step's coefficient of a time constant in frames, or why not.
        static catenae::expected<S, catenae::status> coefficient_of(typename spec_type::real frames) noexcept {
            if (!catenae::detail::svf_finite(frames) || !(frames > 0)) {
                return catenae::unexpected(catenae::status::invalid_argument);
            }
            if (frames < 1 || frames > longest_time_constant_frames) {
                return catenae::unexpected(catenae::status::out_of_range);
            }
            const S a = static_cast<S>(detail::meter_coefficient(frames));
            if (!detail::meter_coefficient_accepted(a)) {
                return catenae::unexpected(catenae::status::out_of_range);
            }
            return a;
        }

        /// The bank's design.
        constexpr const bank_type& bank() const noexcept {
            return m_bank;
        }

        /// The step's coefficient, `1 - exp(-1 / T)`.
        constexpr S coefficient() const noexcept {
            return m_coefficient;
        }

      private:
        constexpr band_meter_design(const bank_type& bank, S coefficient) noexcept
        : m_bank(bank)
        , m_coefficient(coefficient) {}

        bank_type m_bank;
        S         m_coefficient;
    };


    /// The level in each band of a filter bank over a `port<S, Ch>`.
    template <typename S, std::size_t Ch, std::size_t Bands, std::size_t Sections = 1, std::size_t Hop = 480,
              meter_channels Channels = meter_channels::each>
    class band_meter {
        static_assert(Ch >= 1, "sketch: a band meter has at least one channel");
        static_assert(Bands >= 1, "sketch: a band meter has a band or more");
        static_assert(Hop >= 1 && Hop <= std::size_t{1} << 31u, "sketch: a meter's hop is 1 to 2^31 frames");
        // The meter's own bytes, not the bank's: whether the bank's design is held by value is
        // decided by the bank's table, and the meter adds its coefficient to that.
        static_assert(sizeof(band_meter_design<S, Bands, Sections>) <= catenae::max_configuration_bytes,
                      "sketch: a band meter's design, the bank's and a coefficient, is past the bytes a stage's "
                      "configuration may be");

      public:
        using input_port   = catenae::port<S, Ch>;                  ///< what it reads
        using bank_type    = filter_bank<S, Ch, Bands, Sections>;   ///< the bank whose bands it reads
        using design_type  = band_meter_design<S, Bands, Sections>; ///< the bank's design and the coefficient
        using spec_type    = typename design_type::spec_type;       ///< what a design is made from
        using reading_type = catenae::detail::reading_t<S>;         ///< what a reading in dB is in

        static constexpr std::size_t    bands         = Bands;    ///< how many bands
        static constexpr std::size_t    sections      = Sections; ///< sections a band
        static constexpr meter_channels channels      = Channels; ///< what a result holds
        static constexpr std::size_t    lanes         = Channels == meter_channels::each ? Ch : 1; ///< levels a band
        static constexpr std::size_t    hop_frames    = Hop;  ///< a result every Hop frames
        static constexpr std::size_t    window_frames = Hop;  ///< the weighting holds the rest
        static constexpr bool           rests_at_zero = true; ///< all zero is at rest

        /// Band b's lane c at `b * lanes + c`: mean squares.
        using result_type = std::array<S, Bands * lanes>;

        /// The bank's memory, the levels, the latest result and the counts.
        struct state {
            typename bank_type::state bank;   ///< the sections' memory
            std::array<S, Bands * Ch> level;  ///< band b's channel c at b * Ch + c
            result_type               latest; ///< the levels at the last whole hop
            std::uint32_t             frames; ///< frames into the hop
            std::uint32_t             ready;  ///< results since reset, wrapping
        };

        /// A meter of `design`.
        explicit constexpr band_meter(const design_type& design) noexcept
        : m_design(design) {}

        /// The meter of the design `spec` asks for, its bank held by value, or the designer's
        /// status. Outside the audio path.
        static catenae::expected<band_meter, catenae::status> from_spec(const spec_type& spec) noexcept {
            return catenae::made<band_meter>(design_type::from_spec(spec));
        }

        /// The meter of a larger design, the bank's sections written into `table`, which the meter
        /// views and its caller keeps. Outside the audio path.
        static catenae::expected<band_meter, catenae::status>
        from_spec(const spec_type& spec, catenae::span<band_section<S>, Bands * Sections> table) noexcept {
            return catenae::made<band_meter>(design_type::from_spec(spec, table));
        }

        /// The design it runs.
        constexpr const design_type& design() const noexcept {
            return m_design;
        }

        /// A new design, from the next frame: the bank's words step over the memory the old ones
        /// left and the levels carry on by the new coefficient. Between calls only.
        constexpr void set_design(const design_type& design) noexcept {
            m_design = design;
        }

        /// The frames of `in` through every band, each band's level stepped every frame; at each whole
        /// hop a level under the smallest normal value becomes 0 and the result is taken.
        void analyze(state& st, catenae::span<const S> in) const noexcept {
            const std::size_t            frames = in.size() / Ch;
            const S* const               x      = in.data();
            const band_section<S>* const rows   = m_design.bank().data();
            const S                      a      = m_design.coefficient();
            std::size_t                  done   = 0;
            while (done < frames) {
                const std::size_t n = frames - done < Hop - st.frames ? frames - done : Hop - st.frames;
                for (std::size_t b = 0; b < Bands; ++b) {
                    std::array<band_section<S>, Sections> words{};
                    for (std::size_t s = 0; s < Sections; ++s) {
                        words[s] = rows[b * Sections + s];
                    }
                    for (std::size_t c = 0; c < Ch; ++c) {
                        std::array<pair<S>, Sections> ic = st.bank.ic[b][c];
                        S                             m  = st.level[b * Ch + c];
                        for (std::size_t f = done; f < done + n; ++f) {
                            const S y = detail::band_frame(words, ic, x[f * Ch + c]);
                            m += (y * y - m) * a;
                        }
                        st.bank.ic[b][c]     = ic;
                        st.level[b * Ch + c] = m;
                    }
                }
                done += n;
                st.frames += static_cast<std::uint32_t>(n);
                if (st.frames == Hop) {
                    // A level that is subnormal, where nothing flushes one, becomes 0 here and not at
                    // the end of a piece, which is where the caller's call ends: a result hangs on the
                    // hops alone.
                    for (S& level : st.level) {
                        level = level < std::numeric_limits<S>::min() ? S{} : level;
                    }
                    take(st);
                    st.frames = 0;
                    ++st.ready;
                }
            }
        }

        /// The levels at the last whole hop.
        const result_type& result(const state& st) const noexcept {
            return st.latest;
        }

        /// Results since the reset, wrapping.
        std::uint32_t results_ready(const state& st) const noexcept {
            return st.ready;
        }

        /// A mean square in decibels, 10 log10 of it: 0 for a mean square of 1, minus infinity for 0.
        /// Off the audio path.
        static reading_type decibels(S mean_square) noexcept {
            return catenae::detail::power_db(static_cast<reading_type>(mean_square));
        }

      private:
        /// The result from the levels.
        static void take(state& st) noexcept {
            if constexpr (Channels == meter_channels::each) {
                st.latest = st.level;
            }
            else {
                for (std::size_t b = 0; b < Bands; ++b) {
                    S sum = st.level[b * Ch];
                    for (std::size_t c = 1; c < Ch; ++c) {
                        sum += st.level[b * Ch + c];
                    }
                    st.latest[b] = sum;
                }
            }
        }

        design_type m_design;
    };


} // namespace sketch


namespace catenae {

    template <typename S, std::size_t Ch, std::size_t Bands, std::size_t Sections, std::size_t Hop,
              sketch::meter_channels Channels>
    struct is_analyzer<sketch::band_meter<S, Ch, Bands, Sections, Hop, Channels>> : std::true_type {};

    /// A meter whose bank's design views its caller's table says so, and so does the tap over it.
    template <typename S, std::size_t Bands, std::size_t Sections>
    struct holds_view<sketch::band_meter_design<S, Bands, Sections>>
    : holds_view<sketch::filter_bank_design<S, Bands, Sections>> {};

    template <typename S, std::size_t Ch, std::size_t Bands, std::size_t Sections, std::size_t Hop,
              sketch::meter_channels Channels>
    struct holds_view<sketch::band_meter<S, Ch, Bands, Sections, Hop, Channels>>
    : holds_view<sketch::filter_bank_design<S, Bands, Sections>> {};

    template <std::size_t Ch, typename S, std::size_t Bands, std::size_t Sections, std::size_t Hop,
              sketch::meter_channels Channels>
    struct holds_view<tap<Ch, sketch::band_meter<S, Ch, Bands, Sections, Hop, Channels>>>
    : holds_view<sketch::filter_bank_design<S, Bands, Sections>> {};

} // namespace catenae

#endif // SKETCH_BAND_METER_H
