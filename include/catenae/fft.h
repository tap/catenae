/// @file fft.h
/// @brief The real FFT: plans over the constant `fft_tables<S, N>` or a caller's storage, in place.
///
/// | Contract  |                                                                                  |
/// |-----------|----------------------------------------------------------------------------------|
/// | Frame     | N/2 + 1 values of `complex<storage>`, DC to Nyquist, every bin stored (D25)      |
/// | Forward   | X[k] = sum x[n] exp(-i 2 pi k n / N), unscaled in float and double               |
/// | Input     | the N real samples as N/2 complex values: entry n holds {x[2n], x[2n + 1]}       |
/// | Inverse   | in place; returns e: the frame x 2^e is sum X[k] exp(+i 2 pi k n / N), = N x     |
/// |           | (float, double: e = 1; q31: block floating, CMSIS-DSP's fixed; q15: none, D38)   |
/// | Lengths   | `fft_accepts<S>`: a power of two, 4 to 2^20 own, 4 to 65536 vDSP, 32 to 4096   |
/// |           | (float) or 8192 (q15, q31) CMSIS-DSP; constant plans to 65536 own              |
/// | Tables    | the own engines': `fft_tables<S, N>`, constant, in ROM, from the core           |
/// | Fixed     | `fft_plan<S>::of<N>()`: an `fft_fixed_plan<S, N>`, whose frames have static extent |
/// | Run time  | `fft_plan<S>::make(n, workspace)`: the own tables built into a caller's storage |
/// | Checked   | a frame or scratch of dynamic extent at every transform, in every build          |
/// | Back end  | `CATENAE_FFT_F32`, `_F64`, `_Q15`, `_Q31`: own, cmsis, vdsp or none (PLAN.md 7.2) |
/// | Formats   | float and double; q15 and q31 in Q0.15 and Q0.31, their spectrum x 2^-log2 N    |
/// |           | and x 2^-(log2 N + 1) (`fft_forward_exponent`), the forward fixed scaling (D38)  |
/// | Scratch   | `fft_scratch_size<S>(n)` of `scratch_type`, the engine's: the own q15 forward's |
/// |           | N/2 complex<int32_t>, CMSIS-DSP's output, vDSP's split halves; else none       |
/// | Limits    | no heap, no exceptions; a transform is noexcept, allocation-free, re-entrant     |
/// | Method    | own: split-radix DIF in float and double (src/fft_srdif.h), radix-4 in int32 for |
/// |           | q15 and q31 (src/fft_fixed.h); back ends: src/fft_cmsis.cpp, src/fft_vdsp.cpp    |
/// | Rationale | D25, D28, D38, D47, D48, D4, D22                                                 |
///
/// @req{CAT-FFT-001} The forward writes, for N real samples, the N/2 + 1 bins of
/// sum x[n] exp(-i 2 pi k n / N) x 2^-`fft_forward_exponent<S>(N)`, DC to Nyquist, with the
/// imaginary parts of DC and Nyquist zero, within the floor its battery pins against a
/// double-length reference (in q15 and q31, the samples and the bins read as fractions of full
/// scale), and on a back end within the tolerance its parity battery pins against the double one.
/// @req{CAT-FFT-002} The inverse returns e, and the frame it writes times 2^e is
/// sum X[k] exp(+i 2 pi k n / N) over the full spectrum: a forward then an inverse gives
/// N x 2^-e = (N/2) x in float and double, where e is 1 at every length. The own q31 inverse is
/// block floating, e from 1 to log2 N + 2, the larger the louder the spectrum; CMSIS-DSP's is fixed,
/// e log2 N, or log2 N + 1 built for Helium; a forward then an inverse gives x 2^-(e + 1).
/// @req{CAT-FFT-003} The own engines' output bits are a function of the input and the length
/// alone, pinned per length from 4 to 2^20 in float, double, q15 and q31.
/// @req{CAT-FFT-004} `make()` accepts a length exactly when `fft_accepts<S>(n)` and returns
/// `status::out_of_range` otherwise and `status::size_mismatch` for a workspace below
/// `fft_workspace_size<S>(n)`; `of<N>()` compiles exactly when `fft_accepts_constant<S>(N)`.
/// @req{CAT-FFT-005} An own plan made at run time holds the same tables, bit for bit, as
/// `fft_tables<S, N>`, and transforms to the same bits.
/// @req{CAT-FFT-006} A plan is a trivially copyable constant: a view of its tables and its
/// length. A transform writes only the frame and the scratch it is given, so plans and tables
/// are shared by any number of threads at once.
/// @req{CAT-FFT-007} The fixed-point formats' forward grows the output by a constant of the
/// length: `fft_forward_exponent<q15>(n)` is log2 n, `<q31>` log2 n + 1, and 0 for float and
/// double. Its bound: no forward saturates, whatever its input.
/// @req{CAT-FFT-008} A plan from `of<N>()` has N in its type: a frame of static extent other
/// than N/2 + 1, as a span, a `std::array` or an array, does not compile, and it converts
/// explicitly to the `fft_plan<S>` of the same length and tables.
/// @req{CAT-FFT-009} A transform given a frame of dynamic extent other than N/2 + 1 fails the
/// boundary check `check::fft_frame_size`, in every build, before it writes anything.
/// @req{CAT-FFT-010} Where the engine takes scratch, a transform takes `fft_scratch_size<S>(n)`
/// entries; scratch of another size fails `check::fft_scratch_size` before anything is written,
/// the form without scratch does not compile, and neither does a q15 inverse (D38).
// Copyright 2026 Timothy Place and the catenae contributors
#ifndef CATENAE_FFT_H
#define CATENAE_FFT_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "catenae/check.h"
#include "catenae/detail/abi.h"
#include "catenae/expected.h"
#include "catenae/sample_format.h"
#include "catenae/span.h"

namespace catenae {
    inline namespace CATENAE_ABI {

        /// The shortest length the own engines transform.
        inline constexpr std::size_t fft_min_size = 4;
        /// The longest length a plan made at run time transforms: 2^20.
        inline constexpr std::size_t fft_max_size = 1048576;
        /// The longest length with constant tables in the compiled core.
        inline constexpr std::size_t fft_max_table_size = 65536;

        /// Whether `make()` accepts n: a power of two from 4 to 2^20.
        constexpr bool fft_supports(std::size_t n) noexcept {
            return n >= fft_min_size && n <= fft_max_size && (n & (n - 1u)) == 0u;
        }

        /// Whether the compiled core holds constant tables of length n: a power of two from 4 to
        /// 65536.
        constexpr bool fft_has_tables(std::size_t n) noexcept {
            return fft_supports(n) && n <= fft_max_table_size;
        }

        /// The bins of a length-n frame: n/2 + 1, DC to Nyquist (D25).
        constexpr std::size_t fft_bins(std::size_t n) noexcept {
            return n / 2u + 1u;
        }

        namespace detail {

            /// log2 n, for a power of two.
            constexpr int fft_log2(std::size_t n) noexcept {
                int l = 0;
                while ((std::size_t{1} << static_cast<unsigned>(l)) < n) {
                    ++l;
                }
                return l;
            }

            /// The engine a format's FFT runs on: catenae's own, or the back end its build option
            /// chose (D28, PLAN.md 7.2).
            enum class fft_engine : std::uint8_t {
                own,   ///< catenae's own: the reference, the bits pinned
                cmsis, ///< CMSIS-DSP, the consumer's copy
                vdsp,  ///< Apple's vDSP
            };

            /// The engine of a build option's value.
            constexpr fft_engine fft_engine_of(int option) noexcept {
                return option == CATENAE_FFT_CMSIS ? fft_engine::cmsis
                                                   : (option == CATENAE_FFT_VDSP ? fft_engine::vdsp : fft_engine::own);
            }

            /// Whether this build carries an FFT for S, and on which engine.
            template <typename S>
            struct fft_format;
            template <>
            struct fft_format<float> {
                static constexpr bool       k_built  = CATENAE_FFT_F32 != CATENAE_FFT_NONE;
                static constexpr bool       k_ready  = true;
                static constexpr fft_engine k_engine = fft_engine_of(CATENAE_FFT_F32);
            };
            template <>
            struct fft_format<double> {
                static constexpr bool       k_built  = CATENAE_FFT_F64 != CATENAE_FFT_NONE;
                static constexpr bool       k_ready  = true;
                static constexpr fft_engine k_engine = fft_engine_of(CATENAE_FFT_F64);
            };
            template <>
            struct fft_format<q15> {
                static constexpr bool       k_built  = CATENAE_FFT_Q15 != CATENAE_FFT_NONE;
                static constexpr bool       k_ready  = true;
                static constexpr fft_engine k_engine = fft_engine_of(CATENAE_FFT_Q15);
            };
            template <>
            struct fft_format<q31> {
                static constexpr bool       k_built  = CATENAE_FFT_Q31 != CATENAE_FFT_NONE;
                static constexpr bool       k_ready  = true;
                static constexpr fft_engine k_engine = fft_engine_of(CATENAE_FFT_Q31);
            };

            /// The extra entries vDSP's scratch holds beyond its two halves, 256 bytes: room to
            /// place each half 32 bytes past a 64-byte boundary (src/fft_vdsp.cpp says why).
            template <typename S>
            inline constexpr std::size_t k_fft_vdsp_pad = 256u / (2u * sizeof(storage_t<S>));

            /// What a format's engine takes: its lengths, and the scratch a transform is given.
            template <typename S>
            struct fft_engine_traits {
                static constexpr fft_engine k_engine = fft_format<S>::k_engine;
                static constexpr bool       k_own    = k_engine == fft_engine::own;
                static constexpr bool       k_q15    = std::is_same<S, q15>::value;
                /// The shortest length: 4 for the own engines and vDSP, 32 for CMSIS-DSP.
                static constexpr std::size_t k_min = k_engine == fft_engine::cmsis ? 32u : 4u;
                /// The longest length make() takes: 2^20 for the own engines, 65536 for vDSP, and
                /// for CMSIS-DSP 4096 in float and 8192 in q15 and q31.
                static constexpr std::size_t k_max =
                    k_own ? 1048576u
                          : (k_engine == fft_engine::vdsp ? 65536u : (std::is_same<S, float>::value ? 4096u : 8192u));
                /// The longest constant plan: 65536 for the own engines, the longest length otherwise.
                static constexpr std::size_t k_max_constant = k_own ? 65536u : k_max;
                /// Whether a transform takes scratch: the own engines' q15 forward and every back end.
                static constexpr bool k_scratch = !k_own || k_q15;
                /// A scratch entry: q15's own forward widens to complex<int32_t>; CMSIS-DSP's q15
                /// works in q15; every other format in its own storage.
                using scratch_type = std::conditional_t<k_q15 && k_own, complex<std::int32_t>, complex<storage_t<S>>>;
                /// The scratch entries a length-n transform is given.
                static constexpr std::size_t scratch_size(std::size_t n) noexcept {
                    if constexpr (k_own) {
                        return k_q15 ? n / 2u : 0u; // q15's block widened to Q2.29
                    }
                    else if constexpr (k_engine == fft_engine::vdsp) {
                        return n / 2u + k_fft_vdsp_pad<S>; // the two halves, each placed
                    }
                    else if constexpr (std::is_same<S, float>::value) {
                        return n / 2u; // CMSIS-DSP's float output, N values
                    }
                    else {
                        return n; // CMSIS-DSP's fixed-point output, 2N values on a scalar core
                    }
                }
            };

            /// The values of the floating engine's table at length n: the post-pass's n/2, the
            /// fused pass's 12 at n = 64 and 48 from n = 128, and 12 (n/32 - 1) from n = 256.
            constexpr std::size_t fft_float_table_size(std::size_t n) noexcept {
                const std::size_t m = n / 2u;
                return n / 2u + (m >= 64u ? 48u : (m == 32u ? 12u : 0u)) + (m >= 128u ? 12u * (m / 16u - 1u) : 0u);
            }

            /// The int32 values of the fixed-point engine's table at length n: the kernel's
            /// twiddles W_M^k for k < 3M/4 (none below M = 8), then the post-pass's N/4, each
            /// complex value as two (src/fft_fixed.h). A q15 table holds each as two int16 halves.
            constexpr std::size_t fft_fixed_table_size(std::size_t n) noexcept {
                const std::size_t m = n / 2u;
                return 2u * ((m >= 8u ? 3u * m / 4u : 0u) + n / 4u);
            }

            /// The assertions every FFT name makes of its format.
            template <typename S>
            struct fft_checked {
                static_assert(std::is_same<S, float>::value || std::is_same<S, double>::value
                                  || std::is_same<S, q15>::value || std::is_same<S, q31>::value,
                              "catenae: an FFT is float, double, q15 or q31");
                static_assert(!std::is_same<S, float>::value || fft_format<float>::k_built,
                              "catenae: this build has no float FFT (CATENAE_FFT_F32=none)");
                static_assert(!std::is_same<S, double>::value || fft_format<double>::k_built,
                              "catenae: this build has no double FFT (CATENAE_FFT_F64=none)");
                static_assert(!std::is_same<S, q15>::value || fft_format<q15>::k_built,
                              "catenae: this build has no q15 FFT (CATENAE_FFT_Q15=none)");
                static_assert(!std::is_same<S, q31>::value || fft_format<q31>::k_built,
                              "catenae: this build has no q31 FFT (CATENAE_FFT_Q31=none)");
                static_assert(fft_format<S>::k_ready, "catenae: the fixed-point FFT engine arrives at C6 (D48)");
                static constexpr bool k_ok = true;
            };

        } // namespace detail

        /// How many bits the forward grows a length-n spectrum by, a constant of the format and
        /// the length, so a spectrum's format is its type (D38): 0 for float and double, log2 n
        /// for q15 and log2 n + 1 for q31.
        template <typename S>
        constexpr int fft_forward_exponent(std::size_t n) noexcept {
            if constexpr (std::is_same<S, q15>::value) {
                return detail::fft_log2(n);
            }
            else if constexpr (std::is_same<S, q31>::value) {
                return detail::fft_log2(n) + 1;
            }
            else {
                static_cast<void>(n);
                return 0;
            }
        }

        /// Whether `fft_plan<S>::make(n, workspace)` takes n: a power of two in the range of this
        /// build's engine for S, 4 to 2^20 on the own engines, 4 to 65536 on vDSP, and on
        /// CMSIS-DSP 32 to 4096 in float and 32 to 8192 in q15 and q31 (PLAN.md 7.2).
        template <typename S>
        constexpr bool fft_accepts(std::size_t n) noexcept {
            using traits = detail::fft_engine_traits<S>;
            return n >= traits::k_min && n <= traits::k_max && (n & (n - 1u)) == 0u;
        }

        /// Whether `fft_plan<S>::of<N>()` compiles for n: a length `fft_accepts`, and on the own
        /// engines one with constant tables, to 65536.
        template <typename S>
        constexpr bool fft_accepts_constant(std::size_t n) noexcept {
            return fft_accepts<S>(n) && n <= detail::fft_engine_traits<S>::k_max_constant;
        }

        /// The values of `storage_t<S>` a length-n plan's tables hold: none on a back end, whose
        /// tables are its own.
        template <typename S>
        constexpr std::size_t fft_table_size(std::size_t n) noexcept {
            static_assert(detail::fft_checked<S>::k_ok, "");
            if constexpr (!detail::fft_engine_traits<S>::k_own) {
                static_cast<void>(n);
                return 0u;
            }
            else if constexpr (std::is_same<S, q15>::value) {
                return 2u * detail::fft_fixed_table_size(n);
            }
            else if constexpr (std::is_same<S, q31>::value) {
                return detail::fft_fixed_table_size(n);
            }
            else {
                return detail::fft_float_table_size(n);
            }
        }

        /// The entries of `fft_plan<S>::scratch_type` a length-n transform is given, this build's
        /// engine's: on the own engines N/2 for q15's forward, its block widened to Q2.29, and
        /// none for float, double and q31; on CMSIS-DSP N/2 in float and N in q15 and q31, its
        /// output; on vDSP N/2 and 256 bytes, its two halves, each placed (PLAN.md 7.2).
        template <typename S>
        constexpr std::size_t fft_scratch_size(std::size_t n) noexcept {
            static_assert(detail::fft_checked<S>::k_ok, "");
            return detail::fft_engine_traits<S>::scratch_size(n);
        }

        /// The values of `storage_t<S>` `fft_plan<S>::make(n, workspace)` needs: its tables.
        template <typename S>
        constexpr std::size_t fft_workspace_size(std::size_t n) noexcept {
            return fft_table_size<S>(n);
        }

        /// The constant tables of one length and format, in ROM and shared by every plan of
        /// that length. Defined in the compiled core, so an image holds only the lengths it uses.
        template <typename S, std::size_t N>
        struct fft_tables {
            static_assert(detail::fft_checked<S>::k_ok, "");
            static_assert(fft_has_tables(N), "catenae: an FFT's constant tables are a power of two from 4 to 65536");
            /// The tables (src/fft_srdif.h says what is where).
            static const std::array<storage_t<S>, fft_table_size<S>(N)> values;
        };

        template <typename S, std::size_t N>
        class fft_fixed_plan;

        /// @brief A real FFT of one length: a view of its tables and the length.
        template <typename S>
        class fft_plan {
            static_assert(detail::fft_checked<S>::k_ok, "");
            using traits = detail::fft_engine_traits<S>;

          public:
            using value_type   = storage_t<S>;                  ///< a sample
            using complex_type = complex<value_type>;           ///< a bin
            using scratch_type = typename traits::scratch_type; ///< an entry of a transform's scratch

            /// The plan of length N, a constant with N in its type: over `fft_tables<S, N>` on the
            /// own engines, over the back end's own tables otherwise.
            template <std::size_t N>
            static constexpr fft_fixed_plan<S, N> of() noexcept {
                return fft_fixed_plan<S, N>{};
            }

            /// A plan of length n whose tables are built into `workspace`, which must hold
            /// `fft_workspace_size<S>(n)` values (none on a back end) and outlive the plan:
            /// `status::out_of_range` for a length `fft_accepts` refuses. Not for the audio
            /// thread: it computes N/8 angles in integer arithmetic.
            static expected<fft_plan, status> make(std::size_t n, span<value_type> workspace) noexcept;

            /// The length N.
            constexpr std::size_t size() const noexcept { return m_size; }

            /// The forward transform in place over `frame`, N/2 + 1 values: the samples in, as
            /// {x[2n], x[2n + 1]} in entries 0 to N/2 - 1, and the bins out. A frame of any
            /// other size fails `check::fft_frame_size`. Only where the engine takes no scratch.
            void forward(span<complex_type> frame) const noexcept {
                static_assert(!(traits::k_q15 && traits::k_own),
                              "catenae: a q15 forward takes its scratch: forward(frame, scratch)");
                static_assert(!traits::k_scratch,
                              "catenae: this build's FFT back end takes its scratch: forward(frame, scratch)");
                detail::check_always(frame.size() == fft_bins(m_size), check::fft_frame_size);
                run_forward(frame.data());
            }

            /// The forward, as above, with `scratch` of `fft_scratch_size<S>(N)` entries, which
            /// it overwrites (none where the engine takes none); scratch of any other size fails
            /// `check::fft_scratch_size`. The same call on every engine.
            void forward(span<complex_type> frame, span<scratch_type> scratch) const noexcept {
                detail::check_always(frame.size() == fft_bins(m_size), check::fft_frame_size);
                detail::check_always(scratch.size() == fft_scratch_size<S>(m_size), check::fft_scratch_size);
                if constexpr (traits::k_scratch) {
                    run_forward(frame.data(), scratch.data());
                }
                else {
                    run_forward(frame.data());
                }
            }

            /// The inverse transform in place over `frame`: the bins in, and the samples out
            /// as the forward reads them, scaled so that the frame x 2^e is the unnormalized
            /// inverse. A frame of any other size fails `check::fft_frame_size`. Only where the
            /// engine takes no scratch. @return e.
            [[nodiscard]] int inverse(span<complex_type> frame) const noexcept {
                static_assert(!traits::k_q15, "catenae: a q15 spectrum is for analysis only: it has no inverse (D38)");
                static_assert(!traits::k_scratch,
                              "catenae: this build's FFT back end takes its scratch: inverse(frame, scratch)");
                detail::check_always(frame.size() == fft_bins(m_size), check::fft_frame_size);
                return run_inverse(frame.data());
            }

            /// The inverse, as above, with `scratch` of `fft_scratch_size<S>(N)` entries, which it
            /// overwrites; scratch of any other size fails `check::fft_scratch_size`. @return e.
            [[nodiscard]] int inverse(span<complex_type> frame, span<scratch_type> scratch) const noexcept {
                static_assert(!traits::k_q15, "catenae: a q15 spectrum is for analysis only: it has no inverse (D38)");
                detail::check_always(frame.size() == fft_bins(m_size), check::fft_frame_size);
                detail::check_always(scratch.size() == fft_scratch_size<S>(m_size), check::fft_scratch_size);
                if constexpr (traits::k_scratch) {
                    return run_inverse(frame.data(), scratch.data());
                }
                else {
                    return run_inverse(frame.data());
                }
            }

          private:
            template <typename, std::size_t>
            friend class fft_fixed_plan;

            constexpr fft_plan(const value_type* tables, std::size_t n) noexcept
                : m_tables(tables)
                , m_size(n) {}

            /// The transforms over a frame of fft_bins(m_size) values, in the compiled core: without
            /// scratch on the own engines, with it on the own q15 forward and every back end.
            void run_forward(complex_type* frame) const noexcept;
            void run_forward(complex_type* frame, scratch_type* scratch) const noexcept;
            int  run_inverse(complex_type* frame) const noexcept;
            int  run_inverse(complex_type* frame, scratch_type* scratch) const noexcept;

            const value_type* m_tables; ///< fft_table_size<S>(m_size) values; none on a back end
            std::size_t       m_size;   ///< N
        };

        /// @brief A real FFT whose length N is in its type, over `fft_tables<S, N>` on the own
        /// engines: a frame or scratch of static extent is checked when it compiles, one of dynamic
        /// extent when it runs.
        template <typename S, std::size_t N>
        class fft_fixed_plan {
            static_assert(detail::fft_checked<S>::k_ok, "");
            using traits = detail::fft_engine_traits<S>;
            static_assert(!traits::k_own || fft_has_tables(N),
                          "catenae: an FFT's constant tables are a power of two from 4 to 65536");
            static_assert(traits::k_engine != detail::fft_engine::cmsis || !std::is_same<S, float>::value
                              || fft_accepts<S>(N),
                          "catenae: CMSIS-DSP's float FFT takes a power of two from 32 to 4096 (PLAN.md 7.2)");
            static_assert(traits::k_engine != detail::fft_engine::cmsis || std::is_same<S, float>::value
                              || fft_accepts<S>(N),
                          "catenae: CMSIS-DSP's q15 and q31 FFTs take a power of two from 32 to 8192 (PLAN.md 7.2)");
            static_assert(traits::k_engine != detail::fft_engine::vdsp || fft_accepts<S>(N),
                          "catenae: vDSP's FFT takes a power of two from 4 to 65536 here (PLAN.md 7.2)");

          public:
            using value_type   = storage_t<S>;                  ///< a sample
            using complex_type = complex<value_type>;           ///< a bin
            using scratch_type = typename traits::scratch_type; ///< an entry of a transform's scratch
            /// The bins of a frame: N/2 + 1.
            static constexpr std::size_t bins = fft_bins(N);
            /// The entries of a transform's scratch: `fft_scratch_size<S>(N)`.
            static constexpr std::size_t scratch_size = fft_scratch_size<S>(N);

            /// The length N.
            static constexpr std::size_t size() noexcept { return N; }

            /// The same plan, for code that takes any length: `fft_plan<S>(fixed)`.
            constexpr explicit operator fft_plan<S>() const noexcept { return plan(); }

            /// The forward transform in place over `frame` (see fft_plan<S>::forward), where the
            /// engine takes no scratch.
            template <std::size_t E>
            void forward(span<complex_type, E> frame) const noexcept {
                static_assert(!(traits::k_q15 && traits::k_own),
                              "catenae: a q15 forward takes its scratch: forward(frame, scratch)");
                static_assert(!traits::k_scratch,
                              "catenae: this build's FFT back end takes its scratch: forward(frame, scratch)");
                if constexpr (E == dynamic_extent) {
                    plan().forward(frame);
                }
                else {
                    static_assert(E == bins, "catenae: an FFT frame of length N holds N/2 + 1 bins");
                    plan().run_forward(frame.data());
                }
            }
            /// The same over a `std::array`.
            template <std::size_t E>
            void forward(std::array<complex_type, E>& frame) const noexcept {
                forward(span<complex_type, E>(frame));
            }
            /// The same over an array.
            template <std::size_t E>
            void forward(complex_type (&frame)[E]) const noexcept {
                forward(span<complex_type, E>(frame));
            }

            /// The forward with its scratch (see fft_plan<S>::forward): extents of static size are
            /// checked when they compile, dynamic ones when they run. The same call on every engine.
            template <std::size_t E, std::size_t ES>
            void forward(span<complex_type, E> frame, span<scratch_type, ES> scratch) const noexcept {
                if constexpr (E == dynamic_extent || ES == dynamic_extent) {
                    plan().forward(span<complex_type>(frame.data(), frame.size()),
                                   span<scratch_type>(scratch.data(), scratch.size()));
                }
                else {
                    static_assert(E == bins, "catenae: an FFT frame of length N holds N/2 + 1 bins");
                    check_scratch_extent<ES>();
                    if constexpr (traits::k_scratch) {
                        plan().run_forward(frame.data(), scratch.data());
                    }
                    else {
                        plan().run_forward(frame.data());
                    }
                }
            }
            /// The same over two `std::array`s.
            template <std::size_t E, std::size_t ES>
            void forward(std::array<complex_type, E>& frame, std::array<scratch_type, ES>& scratch) const noexcept {
                forward(span<complex_type, E>(frame), span<scratch_type, ES>(scratch));
            }
            /// The same over two arrays.
            template <std::size_t E, std::size_t ES>
            void forward(complex_type (&frame)[E], scratch_type (&scratch)[ES]) const noexcept {
                forward(span<complex_type, E>(frame), span<scratch_type, ES>(scratch));
            }

            /// The inverse transform in place over `frame` (see fft_plan<S>::inverse), where the
            /// engine takes no scratch. @return e.
            template <std::size_t E>
            [[nodiscard]] int inverse(span<complex_type, E> frame) const noexcept {
                static_assert(!traits::k_q15, "catenae: a q15 spectrum is for analysis only: it has no inverse (D38)");
                static_assert(!traits::k_scratch,
                              "catenae: this build's FFT back end takes its scratch: inverse(frame, scratch)");
                if constexpr (E == dynamic_extent) {
                    return plan().inverse(frame);
                }
                else {
                    static_assert(E == bins, "catenae: an FFT frame of length N holds N/2 + 1 bins");
                    return plan().run_inverse(frame.data());
                }
            }
            /// The same over a `std::array`. @return e.
            template <std::size_t E>
            [[nodiscard]] int inverse(std::array<complex_type, E>& frame) const noexcept {
                return inverse(span<complex_type, E>(frame));
            }
            /// The same over an array. @return e.
            template <std::size_t E>
            [[nodiscard]] int inverse(complex_type (&frame)[E]) const noexcept {
                return inverse(span<complex_type, E>(frame));
            }

            /// The inverse with its scratch (see fft_plan<S>::inverse). @return e.
            template <std::size_t E, std::size_t ES>
            [[nodiscard]] int inverse(span<complex_type, E> frame, span<scratch_type, ES> scratch) const noexcept {
                static_assert(!traits::k_q15, "catenae: a q15 spectrum is for analysis only: it has no inverse (D38)");
                if constexpr (E == dynamic_extent || ES == dynamic_extent) {
                    return plan().inverse(span<complex_type>(frame.data(), frame.size()),
                                          span<scratch_type>(scratch.data(), scratch.size()));
                }
                else {
                    static_assert(E == bins, "catenae: an FFT frame of length N holds N/2 + 1 bins");
                    check_scratch_extent<ES>();
                    if constexpr (traits::k_scratch) {
                        return plan().run_inverse(frame.data(), scratch.data());
                    }
                    else {
                        return plan().run_inverse(frame.data());
                    }
                }
            }
            /// The same over two `std::array`s. @return e.
            template <std::size_t E, std::size_t ES>
            [[nodiscard]] int inverse(std::array<complex_type, E>&  frame,
                                      std::array<scratch_type, ES>& scratch) const noexcept {
                return inverse(span<complex_type, E>(frame), span<scratch_type, ES>(scratch));
            }
            /// The same over two arrays. @return e.
            template <std::size_t E, std::size_t ES>
            [[nodiscard]] int inverse(complex_type (&frame)[E], scratch_type (&scratch)[ES]) const noexcept {
                return inverse(span<complex_type, E>(frame), span<scratch_type, ES>(scratch));
            }

          private:
            /// A scratch of static extent other than `scratch_size` does not compile.
            template <std::size_t ES>
            static constexpr void check_scratch_extent() noexcept {
                static_assert(ES == scratch_size || !(traits::k_q15 && traits::k_own),
                              "catenae: a q15 FFT's scratch of length N holds N/2 entries");
                static_assert(ES == scratch_size || (traits::k_q15 && traits::k_own),
                              "catenae: an FFT's scratch of length N holds fft_scratch_size<S>(N) entries");
            }

            static constexpr fft_plan<S> plan() noexcept {
                if constexpr (traits::k_own) {
                    return fft_plan<S>(fft_tables<S, N>::values.data(), N);
                }
                else {
                    return fft_plan<S>(nullptr, N);
                }
            }
        };

        /// The lengths the compiled core holds tables for, one explicit instantiation each.
#define CATENAE_FFT_LENGTHS(X)                                                                                         \
    X(4) X(8) X(16) X(32) X(64) X(128) X(256) X(512) X(1024) X(2048) X(4096) X(8192) X(16384) X(32768) X(65536)

        // The compiled members alone: the checked transforms stay inline in the caller's file. On
        // the own engines the constant tables of every length too; a back end has none.
#if CATENAE_FFT_F32 == CATENAE_FFT_OWN
#define CATENAE_FFT_DECLARE_F32(n) extern template struct fft_tables<float, n>;
        CATENAE_FFT_LENGTHS(CATENAE_FFT_DECLARE_F32)
#undef CATENAE_FFT_DECLARE_F32
        extern template void fft_plan<float>::run_forward(complex<float>*) const noexcept;
        extern template int  fft_plan<float>::run_inverse(complex<float>*) const noexcept;
#elif CATENAE_FFT_F32 != CATENAE_FFT_NONE
        extern template void fft_plan<float>::run_forward(complex<float>*, complex<float>*) const noexcept;
        extern template int  fft_plan<float>::run_inverse(complex<float>*, complex<float>*) const noexcept;
#endif
#if CATENAE_FFT_F32 != CATENAE_FFT_NONE
        extern template expected<fft_plan<float>, status> fft_plan<float>::make(std::size_t, span<float>) noexcept;
#endif
#if CATENAE_FFT_F64 == CATENAE_FFT_OWN
#define CATENAE_FFT_DECLARE_F64(n) extern template struct fft_tables<double, n>;
        CATENAE_FFT_LENGTHS(CATENAE_FFT_DECLARE_F64)
#undef CATENAE_FFT_DECLARE_F64
        extern template void fft_plan<double>::run_forward(complex<double>*) const noexcept;
        extern template int  fft_plan<double>::run_inverse(complex<double>*) const noexcept;
#elif CATENAE_FFT_F64 != CATENAE_FFT_NONE
        extern template void fft_plan<double>::run_forward(complex<double>*, complex<double>*) const noexcept;
        extern template int  fft_plan<double>::run_inverse(complex<double>*, complex<double>*) const noexcept;
#endif
#if CATENAE_FFT_F64 != CATENAE_FFT_NONE
        extern template expected<fft_plan<double>, status> fft_plan<double>::make(std::size_t, span<double>) noexcept;
#endif
#if CATENAE_FFT_Q15 == CATENAE_FFT_OWN
#define CATENAE_FFT_DECLARE_Q15(n) extern template struct fft_tables<q15, n>;
        CATENAE_FFT_LENGTHS(CATENAE_FFT_DECLARE_Q15)
#undef CATENAE_FFT_DECLARE_Q15
        extern template void fft_plan<q15>::run_forward(complex<std::int16_t>*, complex<std::int32_t>*) const noexcept;
#elif CATENAE_FFT_Q15 != CATENAE_FFT_NONE
        extern template void fft_plan<q15>::run_forward(complex<std::int16_t>*, complex<std::int16_t>*) const noexcept;
#endif
#if CATENAE_FFT_Q15 != CATENAE_FFT_NONE
        extern template expected<fft_plan<q15>, status> fft_plan<q15>::make(std::size_t, span<std::int16_t>) noexcept;
#endif
#if CATENAE_FFT_Q31 == CATENAE_FFT_OWN
#define CATENAE_FFT_DECLARE_Q31(n) extern template struct fft_tables<q31, n>;
        CATENAE_FFT_LENGTHS(CATENAE_FFT_DECLARE_Q31)
#undef CATENAE_FFT_DECLARE_Q31
        extern template void fft_plan<q31>::run_forward(complex<std::int32_t>*) const noexcept;
        extern template int  fft_plan<q31>::run_inverse(complex<std::int32_t>*) const noexcept;
#elif CATENAE_FFT_Q31 != CATENAE_FFT_NONE
        extern template void fft_plan<q31>::run_forward(complex<std::int32_t>*, complex<std::int32_t>*) const noexcept;
        extern template int  fft_plan<q31>::run_inverse(complex<std::int32_t>*, complex<std::int32_t>*) const noexcept;
#endif
#if CATENAE_FFT_Q31 != CATENAE_FFT_NONE
        extern template expected<fft_plan<q31>, status> fft_plan<q31>::make(std::size_t, span<std::int32_t>) noexcept;
#endif

    } // namespace CATENAE_ABI
} // namespace catenae

#endif // CATENAE_FFT_H
