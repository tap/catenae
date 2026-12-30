/// @file third_octaves.cpp
/// @brief The C ABI's section for notebooks/third_octaves.ipynb: the analyzer of
/// examples/third_octaves.h, made at a rate and a time constant into the caller's table and read as
/// mean squares and in dB; the same with one section a band; and the bank each runs, one channel in
/// and the 31 bands out.
//
// Copyright 2026 Timothy Place

#include "third_octaves.h"

#include <array>
#include <cstddef>
#include <limits>

#include "catenae/band_meter.h"
#include "catenae/bands.h"
#include "catenae/chain.h"
#include "catenae/expected.h"
#include "catenae/filter_bank.h"
#include "catenae/span.h"
#include "catenae/tap.h"
#include "catenae_c_definitions.h"

namespace catenae_c_types {

    namespace third_octave {

        /// A number of the caller's in float, an infinity where float does not reach it: a cast there
        /// is undefined. What takes the number refuses the infinity.
        inline float single(double v) noexcept {
            constexpr double most = static_cast<double>(std::numeric_limits<float>::max());
            constexpr float  past = std::numeric_limits<float>::infinity();
            return v > most ? past : v < -most ? -past : static_cast<float>(v);
        }

        /// The caller's table as the words of a bank of `Sections` sections a band, and its layout.
        template <std::size_t Sections>
        struct words {
            using section = catenae::band_section<float>;

            static constexpr std::size_t count = 31 * Sections;

            static constexpr catenae_c_design_layout layout() noexcept {
                return {sizeof(section) * count, alignof(section), 0, 1};
            }

            static catenae::span<section, count> of(void* table) noexcept {
                return catenae::span<section, count>(static_cast<section*>(table), count);
            }

            /// A table the library holds, for what an entry of no generated table ships.
            static catenae::span<section, count> held() noexcept {
                static std::array<section, count> table{};
                return table;
            }
        };

        /// The 31 bands at `rate` hertz, read by their edges.
        inline catenae::expected<catenae::filter_bank_spec<float, 31>, catenae::status> bands_at(double rate) noexcept {
            const auto centres = catenae::at_rate<float>(example::third_octave_centres, single(rate));
            if (!centres) {
                return catenae::unexpected(centres.error());
            }
            return catenae::filter_bank_spec<float, 31>{}.with_bands(*centres);
        }

        /// An analyzer of `Sections` sections a band on two channels, over any table.
        template <std::size_t Sections>
        struct analyzer {
            using meter = catenae::band_meter<float, 2, 31, Sections>;
            using type  = catenae::chain<catenae::tap<2, meter>>;

            static constexpr catenae_c_design_layout make_layout() noexcept {
                return words<Sections>::layout();
            }

            /// At `rate` hertz, a level's time constant `time_constant_frames` frames.
            static catenae::expected<type, catenae::status> make(void*  table, std::size_t, void*, std::size_t,
                                                                 double rate, double time_constant_frames) noexcept {
                return made(words<Sections>::of(table), rate, time_constant_frames);
            }

            static catenae::expected<type, catenae::status>
            made(catenae::span<typename words<Sections>::section, words<Sections>::count> table, double rate,
                 double time_constant_frames) noexcept {
                const auto spec = bands_at(rate);
                if (!spec) {
                    return catenae::unexpected(spec.error());
                }
                const auto m = meter::from_spec({*spec, single(time_constant_frames)}, table);
                if (!m) {
                    return catenae::unexpected(m.error());
                }
                return catenae::chain(catenae::tap{*m});
            }

            /// A new time constant, the bands as they are; one the designer refuses leaves the old.
            static void set_time_constant_frames(type& c, double frames) noexcept {
                using design = typename meter::design_type;
                const auto a = design::coefficient_of(single(frames));
                if (a) {
                    const auto& bands = catenae::stage<meter>(c).design().bank();
                    catenae::apply_design<meter>(c, design::from_table(bands, *a));
                }
            }

            /// The latest result, band b's channel c at 2 b + c.
            static void mean_squares(const type& c, const catenae::state_of<type>& st, float* out) noexcept {
                const auto& levels = catenae::stage<meter>(c).result(type::template stage_state<meter>(st));
                for (std::size_t i = 0; i < levels.size(); ++i) {
                    out[i] = levels[i];
                }
            }

            /// The same in dB, 0 for a mean square of 1.
            static void levels_db(const type& c, const catenae::state_of<type>& st, float* out) noexcept {
                mean_squares(c, st, out);
                for (std::size_t i = 0; i < 2 * std::size_t{31}; ++i) {
                    out[i] = meter::decibels(out[i]);
                }
            }
        };

        /// The bank of `Sections` sections a band alone, one channel in and band b out at b.
        template <std::size_t Sections>
        struct bank {
            using stage = catenae::filter_bank<float, 1, 31, Sections>;
            using type  = catenae::chain<stage>;

            static constexpr catenae_c_design_layout make_layout() noexcept {
                return words<Sections>::layout();
            }

            /// At `rate` hertz.
            static catenae::expected<type, catenae::status> make(void*  table, std::size_t, void*, std::size_t,
                                                                 double rate) noexcept {
                return made(words<Sections>::of(table), rate);
            }

            static catenae::expected<type, catenae::status>
            made(catenae::span<typename words<Sections>::section, words<Sections>::count> table, double rate) noexcept {
                const auto spec = bands_at(rate);
                if (!spec) {
                    return catenae::unexpected(spec.error());
                }
                const auto b = stage::from_spec(*spec, table);
                if (!b) {
                    return catenae::unexpected(b.error());
                }
                return catenae::chain(*b);
            }
        };

    } // namespace third_octave

    /// The example's analyzer, F at 48 kHz over its table in ROM.
    struct third_octaves : third_octave::analyzer<3> {
        static type shipped() noexcept {
            return example::analyzer;
        }
    };

    /// The same with one section a band.
    struct third_octaves_one_section : third_octave::analyzer<1> {
        static type shipped() noexcept {
            return *made(third_octave::words<1>::held(), 48000.0, 6000.0);
        }
    };

    /// The bank the example's analyzer runs, over the same table.
    struct third_octave_bank : third_octave::bank<3> {
        static type shipped() noexcept {
            return catenae::chain(stage{example::third_octaves_design});
        }
    };

    /// The bank of one section a band.
    struct third_octave_bank_one_section : third_octave::bank<1> {
        static type shipped() noexcept {
            return *made(third_octave::words<1>::held(), 48000.0);
        }
    };

} // namespace catenae_c_types


CATENAE_C_DEFINE_SECTION(CATENAE_C_THIRD_OCTAVES)
