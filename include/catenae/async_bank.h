/// @file async_bank.h
/// @brief The asynchronous converter's polyphase banks: four as tables in ROM, and any other made
/// into the caller's storage (D37, PLAN.md 3.3).
///
/// | Contract   |                                                                              |
/// |------------|------------------------------------------------------------------------------|
/// | A bank     | `Phases` + 1 rows of `Taps` coefficients in S's coefficient type, each row  |
/// |            | tap-reversed (oldest input first); row p is branch p of a prototype of      |
/// |            | `Phases` x `Taps` taps, and row `Phases` is row 0 one input frame on        |
/// | Spec       | `async_bank_spec`: passband and stopband edges as exact fractions of the    |
/// |            | rate, the stopband's attenuation, and whether to place image zeros           |
/// | Prototype  | a Kaiser-windowed sinc cut off at (passband + stopband) of the rate, beta    |
/// |            | from the attenuation, its gain `Phases` at DC; with image zeros, a cosine   |
/// |            | series pre-compensating a rectangle of `Phases` samples whose zeros sit at  |
/// |            | every multiple of the rate, using `Taps` - 1 of each branch's taps         |
/// | ROM banks  | `async_fast` 128 x 32, 3/8 to 5/8, 96 dB, no image zeros; `async_balanced`    |
/// |            | 256 x 48, 5/12 to 7/12, 120 dB; `async_program` 512 x 32, 3/8 to 5/8, 96 dB;  |
/// |            | `async_transparent` 512 x 80, 5/12 to 13/24, 140 dB. Generated tables, in    |
/// |            | the compiled core, one source a bank, linked only where named               |
/// | Formats    | float and double round each tap once; q15 (Q1.14), q31 and Q4.27 (Q1.30)    |
/// |            | quantize each row preserving its sum; the last row is copied from row 0     |
/// |            | as quantized, so the wrap from phase `Phases` to 0 is exact. A float row    |
/// |            | sums to 1 within 3.6e-6 (fast) and 6.5e-8 (the others), as printed by       |
/// |            | `ctest -R async_reference` (its `[ measured ]` lines), x86-64, GCC 13       |
/// | Latency    | `group_delay`: (Phases Taps - 1) / (2 Phases) input frames, exactly          |
/// | Made       | `async_bank_design<S, Phases, Taps>::make(spec, table, workspace)`: into the |
/// |            | caller's table, through `workspace_size` doubles; outside the audio path    |
/// | Rejects    | `status::invalid_argument`: a ratio over 0, an attenuation not finite,      |
/// |            | image zeros under 8 taps; `status::out_of_range`: a passband of 0, a        |
/// |            | stopband not above it or above 1, their sum above 1, an attenuation         |
/// |            | outside 0 to 200 dB                                                          |
/// | Table      | `from_table` checks every tap finite and the last row row 0 one frame on   |
/// | Method     | DspTap's design_prototype and design_prototype_compensated (kaiser.h) and   |
/// |            | quantize_row_preserving_sum at 4b30a02; SampleRateTap's bank layout and     |
/// |            | profiles (polyphase_filter.h at 4496888), NOTICE.md; Kaiser 1974            |
/// | Rationale  | D16, D22, D24, D37, D54, PLAN.md 3.3 and 12                                  |
///
/// @req{CAT-ASYNC-BANK-001} Each ROM bank's tables are SampleRateTap's for its profile at 48 kHz,
/// bit for bit: its float, Q1.14 and Q1.30 tables as polyphase_filter_bank builds them, and its
/// double table the prototype DspTap designs, in the same layout.
/// @req{CAT-ASYNC-BANK-002} A bank's last row is row 0 one input frame on, exactly, in every
/// format; in a fixed format every row sums to the scaled sum of its double row, rounded; every
/// row of a float table sums to 1 within twice the card's measured departure.
/// @req{CAT-ASYNC-BANK-003} `async_bank_design::make` writes what the ROM bank of the same spec
/// and geometry holds, bit for bit, and rejects what its card names with the status it names.
/// @req{CAT-ASYNC-BANK-004} `from_table` accepts a table that `make` wrote and refuses one whose
/// last row is not row 0 one frame on, or with a tap not finite: in a constant it does not
/// compile (`compile_fail/async_bank_table_unwrapped.cpp`), at run time `check::table_rejected`.
/// @req{CAT-ASYNC-BANK-005} A bank's phases, taps, phase bits, table size and group delay are
/// its card's, constants of its type; a ROM bank holds nothing, and a made one views the caller's
/// table and is one pointer.
// Copyright 2026 Timothy Place and the catenae contributors
#ifndef CATENAE_ASYNC_BANK_H
#define CATENAE_ASYNC_BANK_H

#include <cstddef>
#include <cstdint>
#include <limits>
#include <type_traits>

#include "catenae/check.h"
#include "catenae/detail/abi.h"
#include "catenae/detail/convert.h"
#include "catenae/expected.h"
#include "catenae/ratio.h"
#include "catenae/sample_format.h"
#include "catenae/sample_traits.h"
#include "catenae/span.h"
#include "catenae/table_view.h"

namespace catenae {
    inline namespace CATENAE_ABI {

        /// What a bank is designed from: its band edges as fractions of the rate, exactly.
        struct async_bank_spec {
            ratio  passband;       ///< the edge of the flat band, above 0
            ratio  stopband;       ///< the first image to suppress, above the passband, at most 1
            double attenuation_db; ///< the prototype's stopband, which sets the window's beta
            bool   image_zeros;    ///< zeros at every multiple of the rate (8 taps or more)
        };

        namespace detail {
            /// A bank's coefficient: sample_traits' for the format's storage.
            template <typename S>
            using async_coefficient_t = typename sample_traits<storage_t<S>>::coeff;

            /// What the compiled designer takes: the spec checked, as doubles.
            struct async_bank_request {
                double cutoff;         ///< (passband + stopband) of the rate, rounded once
                double passband;       ///< the passband of the rate, rounded once
                double attenuation_db; ///< the stopband's depth
                bool   image_zeros;    ///< whether to design the compensated prototype
            };

            // The compiled designer (src/async_bank_design.cpp): design-time arithmetic in double.

            /// The request if a bank of `taps` taps a branch can be made from `spec`; the card's
            /// statuses otherwise.
            expected<async_bank_request, status> async_bank_checked(const async_bank_spec& spec,
                                                                    std::size_t            taps) noexcept;
            /// The prototype, `phases` x taps doubles, into `h`, through `work`. Precondition: a
            /// request async_bank_checked accepted for those taps, `h.size()` phases x taps, and
            /// `work` at least async_bank_work_size(phases, taps).
            void async_bank_prototype(const async_bank_request& request, std::size_t phases, span<double> h,
                                      span<double> work) noexcept;

            /// The doubles the compensated design works in beside the prototype: its window and
            /// its fine grid, and 1,340 for its fit; the plain design and the rows need less.
            constexpr std::size_t async_bank_work_size(std::size_t phases, std::size_t taps) noexcept {
                return 2 * phases * (taps - 1) + 1340;
            }

            /// DspTap's correction of a row: `residual` steps of one, each to the tap of the
            /// largest remainder that can still move that way (the lowest index on a tie).
            template <typename C>
            void async_spread(double* remainder, C* q, std::size_t n, std::int64_t residual) noexcept {
                while (residual != 0) {
                    const double sgn  = residual > 0 ? 1.0 : -1.0;
                    const C      rail = residual > 0 ? std::numeric_limits<C>::max() : std::numeric_limits<C>::min();
                    std::size_t  best = n;
                    for (std::size_t u = 0; u < n; ++u) {
                        if (q[u] != rail && (best == n || sgn * remainder[u] > sgn * remainder[best])) {
                            best = u;
                        }
                    }
                    if (best == n) {
                        return; // every tap at this rail
                    }
                    const std::int64_t step = residual > 0 ? 1 : -1;
                    q[best]                 = narrow<C>(q[best] + step);
                    remainder[best] -= sgn;
                    residual -= step;
                }
            }

            /// The table from the prototype `h`: each branch gathered tap-reversed into `row`,
            /// quantized as a unit (DspTap's quantize_row_preserving_sum, `remainder` its
            /// scratch), then the last row from row 0 as quantized.
            template <typename T>
            void async_bank_rows(const double* h, std::size_t phases, std::size_t taps, double* row, double* remainder,
                                 typename sample_traits<T>::coeff* table) noexcept {
                using traits = sample_traits<T>;
                using coeff  = typename traits::coeff;
                for (std::size_t p = 0; p < phases; ++p) {
                    for (std::size_t t = 0; t < taps; ++t) {
                        row[taps - 1 - t] = h[t * phases + p];
                    }
                    coeff* out = table + p * taps;
                    if constexpr (!traits::is_fixed_point) {
                        for (std::size_t t = 0; t < taps; ++t) {
                            out[t] = traits::make_coeff(row[t]);
                        }
                    }
                    else {
                        double       exact_sum = 0.0;
                        std::int64_t quant_sum = 0;
                        for (std::size_t t = 0; t < taps; ++t) {
                            const double scaled = row[t] * traits::coeff_scale;
                            out[t]              = traits::make_coeff(row[t]);
                            remainder[t]        = scaled - static_cast<double>(out[t]);
                            exact_sum += scaled;
                            quant_sum += out[t];
                        }
                        async_spread<coeff>(remainder, out, taps, round_sat<std::int64_t>(exact_sum) - quant_sum);
                    }
                }
                coeff* last = table + phases * taps;
                last[0]     = coeff{0};
                for (std::size_t u = 1; u < taps; ++u) {
                    last[u] = table[u - 1];
                }
            }

            /// Whether a coefficient is finite (false for a NaN); a fixed one always is.
            template <typename C>
            constexpr bool async_finite(C c) noexcept {
                if constexpr (std::is_floating_point<C>::value) {
                    return c <= std::numeric_limits<C>::max() && c >= -std::numeric_limits<C>::max();
                }
                else {
                    return true;
                }
            }

            /// Whether two coefficients are one value, compared without == for a float.
            template <typename C>
            constexpr bool async_same(C a, C b) noexcept {
                return !(a < b) && !(a > b);
            }

            /// Whether a table is finite and its last row row 0 one frame on.
            template <typename C>
            constexpr bool async_table_ok(const C* table, std::size_t phases, std::size_t taps) noexcept {
                bool ok = true;
                for (std::size_t i = 0; i < (phases + 1) * taps; ++i) {
                    ok = ok && async_finite(table[i]);
                }
                const C* last = table + phases * taps;
                ok            = ok && async_same(last[0], C{0});
                for (std::size_t u = 1; u < taps; ++u) {
                    ok = ok && async_same(last[u], table[u - 1]);
                }
                return ok;
            }

            /// log2 of a power of two.
            constexpr std::size_t async_log2(std::size_t x) noexcept {
                std::size_t bits = 0;
                while (x > 1) {
                    x >>= 1u;
                    ++bits;
                }
                return bits;
            }

        } // namespace detail

        /// @brief The sizes every bank states, from its geometry.
        template <std::size_t Phases, std::size_t Taps>
        struct async_bank_geometry {
            static_assert(Phases >= 2 && Phases <= 65536 && (Phases & (Phases - 1)) == 0,
                          "catenae: a bank's phases are a power of two from 2 to 65,536");
            static_assert(Taps >= 4 && Taps <= 1024, "catenae: a bank has 4 to 1,024 taps a branch");
            static constexpr std::size_t phases      = Phases;                     ///< L
            static constexpr std::size_t taps        = Taps;                       ///< T, a branch
            static constexpr std::size_t phase_bits  = detail::async_log2(Phases); ///< log2 L
            static constexpr std::size_t table_size  = (Phases + 1) * Taps;        ///< its values
            static constexpr ratio       group_delay = reduce(ratio{static_cast<std::uint32_t>(Phases * Taps - 1),
                                                              static_cast<std::uint32_t>(2 * Phases)}); ///< frames
        };

        /// The four banks in ROM.
        enum class async_bank_id : std::uint8_t {
            fast,        ///< 128 x 32: 96 dB, no image zeros
            balanced,    ///< 256 x 48: 120 dB, the default
            program,     ///< 512 x 32: 96 dB, image zeros, two thirds of balanced's work
            transparent, ///< 512 x 80: 140 dB
        };

        namespace detail {
            // The tables, generated (tools/tablegen/async_bank_tables.cpp) into src/async_bank_*.cpp.
            extern const double       k_async_fast_f64[129 * 32];
            extern const float        k_async_fast_f32[129 * 32];
            extern const std::int16_t k_async_fast_q15[129 * 32];
            extern const std::int32_t k_async_fast_q31[129 * 32];
            extern const double       k_async_balanced_f64[257 * 48];
            extern const float        k_async_balanced_f32[257 * 48];
            extern const std::int16_t k_async_balanced_q15[257 * 48];
            extern const std::int32_t k_async_balanced_q31[257 * 48];
            extern const double       k_async_program_f64[513 * 32];
            extern const float        k_async_program_f32[513 * 32];
            extern const std::int16_t k_async_program_q15[513 * 32];
            extern const std::int32_t k_async_program_q31[513 * 32];
            extern const double       k_async_transparent_f64[513 * 80];
            extern const float        k_async_transparent_f32[513 * 80];
            extern const std::int16_t k_async_transparent_q15[513 * 80];
            extern const std::int32_t k_async_transparent_q31[513 * 80];

            /// A ROM bank's geometry, spec and tables, by its identity.
            template <async_bank_id Id>
            struct async_rom;
            template <>
            struct async_rom<async_bank_id::fast> : async_bank_geometry<128, 32> {
                static constexpr async_bank_spec     k_spec{ratio{3, 8}, ratio{5, 8}, 96.0, false};
                static constexpr const double*       table(double) noexcept { return k_async_fast_f64; }
                static constexpr const float*        table(float) noexcept { return k_async_fast_f32; }
                static constexpr const std::int16_t* table(std::int16_t) noexcept { return k_async_fast_q15; }
                static constexpr const std::int32_t* table(std::int32_t) noexcept { return k_async_fast_q31; }
            };
            template <>
            struct async_rom<async_bank_id::balanced> : async_bank_geometry<256, 48> {
                static constexpr async_bank_spec     k_spec{ratio{5, 12}, ratio{7, 12}, 120.0, true};
                static constexpr const double*       table(double) noexcept { return k_async_balanced_f64; }
                static constexpr const float*        table(float) noexcept { return k_async_balanced_f32; }
                static constexpr const std::int16_t* table(std::int16_t) noexcept { return k_async_balanced_q15; }
                static constexpr const std::int32_t* table(std::int32_t) noexcept { return k_async_balanced_q31; }
            };
            template <>
            struct async_rom<async_bank_id::program> : async_bank_geometry<512, 32> {
                static constexpr async_bank_spec     k_spec{ratio{3, 8}, ratio{5, 8}, 96.0, true};
                static constexpr const double*       table(double) noexcept { return k_async_program_f64; }
                static constexpr const float*        table(float) noexcept { return k_async_program_f32; }
                static constexpr const std::int16_t* table(std::int16_t) noexcept { return k_async_program_q15; }
                static constexpr const std::int32_t* table(std::int32_t) noexcept { return k_async_program_q31; }
            };
            template <>
            struct async_rom<async_bank_id::transparent> : async_bank_geometry<512, 80> {
                static constexpr async_bank_spec     k_spec{ratio{5, 12}, ratio{13, 24}, 140.0, true};
                static constexpr const double*       table(double) noexcept { return k_async_transparent_f64; }
                static constexpr const float*        table(float) noexcept { return k_async_transparent_f32; }
                static constexpr const std::int16_t* table(std::int16_t) noexcept { return k_async_transparent_q15; }
                static constexpr const std::int32_t* table(std::int32_t) noexcept { return k_async_transparent_q31; }
            };
        } // namespace detail

        /// @brief A bank in ROM: a type with no data, its tables constants of the core.
        template <async_bank_id Id>
        struct async_bank : async_bank_geometry<detail::async_rom<Id>::phases, detail::async_rom<Id>::taps> {
            static constexpr async_bank_spec spec = detail::async_rom<Id>::k_spec; ///< what it was designed from
            /// The table in S's coefficient type: (phases + 1) x taps, rows tap-reversed.
            template <typename S>
            static constexpr span<const detail::async_coefficient_t<S>,
                                  (detail::async_rom<Id>::phases + 1) * detail::async_rom<Id>::taps>
            table() noexcept {
                using coeff = detail::async_coefficient_t<S>;
                return span<const coeff, (detail::async_rom<Id>::phases + 1) * detail::async_rom<Id>::taps>(
                    detail::async_rom<Id>::table(coeff{}),
                    (detail::async_rom<Id>::phases + 1) * detail::async_rom<Id>::taps);
            }
        };

        using async_fast        = async_bank<async_bank_id::fast>;        ///< 128 x 32, 96 dB
        using async_balanced    = async_bank<async_bank_id::balanced>;    ///< 256 x 48, 120 dB
        using async_program     = async_bank<async_bank_id::program>;     ///< 512 x 32, 96 dB, image zeros
        using async_transparent = async_bank<async_bank_id::transparent>; ///< 512 x 80, 140 dB

        /// @brief A bank of any geometry in S, made into the caller's table, which it views. A
        /// class, not an aggregate: only `make()` and `from_table()` produce one.
        template <typename S, std::size_t Phases, std::size_t Taps>
        class async_bank_design : public async_bank_geometry<Phases, Taps> {
            static_assert(std::is_same<S, float>::value || std::is_same<S, double>::value || std::is_same<S, q15>::value
                              || std::is_same<S, q31>::value || std::is_same<S, q4_27>::value,
                          "catenae: a bank is float, double, q15, q31 or q4_27");
            using geometry = async_bank_geometry<Phases, Taps>;

          public:
            using coefficient_type = detail::async_coefficient_t<S>; ///< one coefficient
            /// The doubles of the caller's that make() works in: the prototype and the design's.
            static constexpr std::size_t workspace_size = Phases * Taps + detail::async_bank_work_size(Phases, Taps);

            /// A bank from `spec`, written into `table`, which it then views, through `workspace`.
            /// Outside the audio path.
            static expected<async_bank_design, status> make(const async_bank_spec&                       spec,
                                                            span<coefficient_type, geometry::table_size> table,
                                                            span<double, workspace_size> workspace) noexcept {
                const expected<detail::async_bank_request, status> request = detail::async_bank_checked(spec, Taps);
                if (!request) {
                    return unexpected(request.error());
                }
                double* const h    = workspace.data();
                double* const work = h + Phases * Taps;
                detail::async_bank_prototype(*request, Phases, span<double>(h, Phases * Taps),
                                             span<double>(work, detail::async_bank_work_size(Phases, Taps)));
                detail::async_bank_rows<storage_t<S>>(h, Phases, Taps, work, work + Taps, table.data());
                return async_bank_design(table_view<coefficient_type, geometry::table_size>(table));
            }

            /// A bank from its table, checked: every value finite and the last row row 0 one
            /// frame on. A table that fails does not initialise a constant; at run time it
            /// reaches the handler.
            static constexpr async_bank_design
            from_table(const table_view<coefficient_type, geometry::table_size>& table) noexcept {
                detail::check_always(detail::async_table_ok(table.data(), Phases, Taps), check::table_rejected);
                return async_bank_design(table);
            }

            /// The table: (Phases + 1) x Taps, rows tap-reversed.
            constexpr span<const coefficient_type, geometry::table_size> table() const noexcept {
                return m_table.values();
            }

          private:
            explicit constexpr async_bank_design(
                const table_view<coefficient_type, geometry::table_size>& table) noexcept
                : m_table(table) {}

            table_view<coefficient_type, geometry::table_size> m_table;
        };

        template <typename S, std::size_t Phases, std::size_t Taps>
        struct holds_view<async_bank_design<S, Phases, Taps>> : std::true_type {};

    } // namespace CATENAE_ABI
} // namespace catenae

#endif // CATENAE_ASYNC_BANK_H
