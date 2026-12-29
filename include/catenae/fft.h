/// @file fft.h
/// @brief The real FFT: plans over the constant `fft_tables<S, N>` or a caller's storage, in place.
///
/// A plan of length N transforms N real samples in place: the forward reads them as N/2 complex
/// values and writes the N/2 + 1 bins of the exp(-i) sum, DC to Nyquist, every bin stored, and the
/// inverse reads the bins and writes the samples back where the forward read them, returning the
/// exponent e its frame is scaled by. catenae's own engines are the reference, their output bits
/// pinned and their tables computed in integer arithmetic. In float and double they run a
/// split-radix decimation-in-frequency kernel of length N/2 (Duhamel and Hollmann, "Split radix FFT
/// algorithm", Electron. Lett. 20(1), 1984) and the real transform through it (Sorensen, Jones,
/// Heideman and Burrus, "Real-valued fast Fourier transform algorithms", IEEE Trans. ASSP 35(6),
/// 1987), and at a length 2^k times 3, 5 or 15 a radix-3, -5 or -15 pass ahead of that kernel on
/// each block, in place (Cooley and Tukey's index map; Singleton's transforms for factors 3 and 5;
/// Burrus and Eschenbacher's in-place, in-order prime factor module of 15); in q15 and q31 an int32
/// radix-4 kernel, fixed scaling in the forward (Welch, "A fixed-point fast Fourier transform error
/// analysis", IEEE Trans. Audio Electroacoust. AU-17(2), 1969) and block floating point in q31's
/// inverse (Oppenheim and Schafer, Discrete-Time Signal Processing, 3rd ed., 9.7). A build may give
/// a format to CMSIS-DSP or to vDSP instead, which re-present the same contract within the
/// tolerance their parity battery pins. No transform allocates or throws: each is `noexcept` and
/// re-entrant. It assumes that the storage a plan made at run time views outlives the plan and is
/// not written while the plan is in use.
///
/// | Contract |                                                                                                |
/// |----------|------------------------------------------------------------------------------------------------|
/// | Frame    | N/2 + 1 values of `complex<storage>`, DC to Nyquist, every bin stored                          |
/// | Input    | the N real samples as N/2 complex values: entry n holds {x[2n], x[2n + 1]}                     |
/// | Forward  | X[k] = sum x[n] exp(-i 2 pi k n / N), unscaled in float and double                             |
/// | Inverse  | in place; returns e: the frame x 2^e is sum X[k] exp(+i 2 pi k n / N), = N x                   |
/// | Exponent | e = 1 in float and double; q31: block floating, CMSIS-DSP's fixed; q15: no inverse             |
/// | Lengths  | `fft_accepts<S>`: a power of two, 4 to 2^20 own, 4 to 65536 vDSP, 32 to 4096 or 8192 CMSIS-DSP |
/// | Set      | own float and double also 2^k times 3, 5 or 15, a multiple of 8, from 24 to 2^20               |
/// | Tables   | the own engines': `fft_tables<S, N>` to 65536, and at the set's lengths to 16384               |
/// | Fixed    | `fft_plan<S>::of<N>()`: an `fft_fixed_plan<S, N>`, whose frames have static extent             |
/// | Run time | `fft_plan<S>::from_spec(fft_spec{n}, workspace)`: the own tables built into a caller's storage |
/// | Checked  | a frame or scratch of dynamic extent at every transform, in every build                        |
/// | Back end | `CATENAE_FFT_F32`, `_F64`, `_Q15`, `_Q31`: own, cmsis, vdsp or none                            |
/// | Scratch  | `fft_scratch_size<S>(n)` of `scratch_type`: the own q15 forward's and a back end's; else none  |
/// | Formats  | float, double; q15 and q31 in Q0.15 and Q0.31, the spectrum x 2^-`fft_forward_exponent<S>(N)`  |
/// | Limits   | a tone's error off the powers of two: up to 1.15 times their worst, 1.18 in double             |
///
/// Its requirements, @reqref{CAT-FFT-001} to @reqref{CAT-FFT-014}, are in `requirements/fft.sdoc`.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_FFT_H
#define CATENAE_FFT_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "catenae/check.h"
#include "catenae/expected.h"
#include "catenae/namespace.h"
#include "catenae/sample_format.h"
#include "catenae/span.h"
#include "catenae/table_view.h"
#include "catenae/with.h"

CATENAE_BEGIN_NAMESPACE


CATENAE_BEGIN_FFT_NAMESPACE


/// The shortest length the own engines transform.
inline constexpr std::size_t fft_min_size = 4;

/// The longest length a plan made at run time transforms: 2^20.
inline constexpr std::size_t fft_max_size = 1048576;

/// The longest length with constant tables in the compiled core.
inline constexpr std::size_t fft_max_table_size = 65536;


/// Whether n is a power of two from 4 to 2^20: a length every format's own engine takes. A
/// format's own lengths, in float and double the set's too, are `fft_accepts<S>`'s.
constexpr bool fft_supports(std::size_t n) noexcept {
    return n >= fft_min_size && n <= fft_max_size && (n & (n - 1u)) == 0u;
}


/// Whether n is a power of two from 4 to 65536: a length the compiled core holds constant
/// tables of in every format. A format's own constant lengths are `fft_accepts_constant<S>`'s.
constexpr bool fft_has_tables(std::size_t n) noexcept {
    return fft_supports(n) && n <= fft_max_table_size;
}


/// The bins of a length-n frame: n/2 + 1, DC to Nyquist.
constexpr std::size_t fft_bins(std::size_t n) noexcept {
    return n / 2u + 1u;
}


CATENAE_END_FFT_NAMESPACE


namespace detail {

    CATENAE_BEGIN_FFT_NAMESPACE

    /// log2 n, for a power of two.
    constexpr int fft_log2(std::size_t n) noexcept {
        int l = 0;
        while ((std::size_t{1} << static_cast<unsigned>(l)) < n) {
            ++l;
        }
        return l;
    }

    /// Whether n is a power of two.
    constexpr bool fft_power_of_two(std::size_t n) noexcept {
        return n != 0u && (n & (n - 1u)) == 0u;
    }

    /// The odd factor f of n = f 2^k.
    constexpr std::size_t fft_odd_part(std::size_t n) noexcept {
        std::size_t f = n;
        while (f != 0u && (f & 1u) == 0u) {
            f >>= 1u;
        }
        return f;
    }

    /// Whether n is a length of the set: 2^k times 3, 5 or 15, a multiple of 8, from 24 to 2^20.
    constexpr bool fft_mixed_length(std::size_t n) noexcept {
        const std::size_t f = fft_odd_part(n);
        return n >= 24u && n <= 1048576u && (n & 7u) == 0u && (f == 3u || f == 5u || f == 15u);
    }

    /// The longest length of the set that has constant tables.
    inline constexpr std::size_t k_fft_max_mixed_constant = 16384;

    /// The transpose of a mixed length's blocks, f of L values each (M = f L), moves the value
    /// at i = L k1 + k2 to k1 + f k2: f i mod (M - 1) for 0 < i < M - 1, by a shift and a mask.
    constexpr std::size_t fft_transposed(std::size_t i, std::size_t f, unsigned log2l) noexcept {
        return (i >> log2l) + f * (i & ((std::size_t{1} << log2l) - 1u));
    }

    /// Whether i leads its cycle of the transpose: the least index of a cycle longer than one,
    /// decided by following the cycle until a smaller index or i appears.
    constexpr bool fft_leads(std::size_t i, std::size_t f, unsigned log2l) noexcept {
        std::size_t j = fft_transposed(i, f, log2l);
        if (j == i) {
            return false;
        }
        while (j != i) {
            if (j < i) {
                return false;
            }
            j = fft_transposed(j, f, log2l);
        }
        return true;
    }

    /// The cycles of the transpose at a mixed length n: 2 at 160, 480 and 960, at most 44 at a
    /// constant length, at most 1,330 to 2^20; none at a power of two.
    constexpr std::size_t fft_cycle_count(std::size_t n) noexcept {
        if (!fft_mixed_length(n)) {
            return 0u;
        }
        const std::size_t f     = fft_odd_part(n);
        const std::size_t m     = n / 2u;
        const auto        log2l = static_cast<unsigned>(fft_log2(m / f));
        std::size_t       count = 0u;
        for (std::size_t i = 1u; i + 1u < m; ++i) {
            count += fft_leads(i, f, log2l) ? 1u : 0u;
        }
        return count;
    }

    /// The engine a format's FFT runs on: catenae's own, or the back end its build option
    /// chose.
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

        /// The longest length from_spec() takes: 2^20 for the own engines, 65536 for vDSP, and
        /// for CMSIS-DSP 4096 in float and 8192 in q15 and q31.
        static constexpr std::size_t k_max =
            k_own ? 1048576u
                  : (k_engine == fft_engine::vdsp ? 65536u : (std::is_same<S, float>::value ? 4096u : 8192u));

        /// The longest constant plan: 65536 for the own engines, the longest length otherwise.
        static constexpr std::size_t k_max_constant = k_own ? 65536u : k_max;

        /// Whether a transform takes scratch: the own engines' q15 forward and every back end.
        static constexpr bool k_scratch = !k_own || k_q15;

        /// Whether the engine takes the set's lengths: the own float and double.
        static constexpr bool k_mixed = k_own && (std::is_same<S, float>::value || std::is_same<S, double>::value);

        /// A scratch entry: q15's own forward widens to complex<int32_t>; CMSIS-DSP's q15
        /// works in q15; every other format in its own storage.
        using scratch_type = std::conditional_t<k_q15 && k_own, complex<std::int32_t>, complex<storage_t<S>>>;

        /// The scratch entries a length-n transform is given.
        static constexpr std::size_t scratch_size(std::size_t n) noexcept {
            if constexpr (k_own) {
                return k_q15 ? n / 2u : 0u; // q15's input widened to Q2.29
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

    /// The split-radix kernel's twiddles over blocks of m values: the fused pass's 12 at m = 32
    /// and 48 from m = 64, and 12 (m/16 - 1) from m = 128.
    constexpr std::size_t fft_kernel_table_size(std::size_t m) noexcept {
        return (m >= 64u ? 48u : (m == 32u ? 12u : 0u)) + (m >= 128u ? 12u * (m / 16u - 1u) : 0u);
    }

    /// The values of the floating engine's table at length n: the post-pass's n/2 and the
    /// kernel's twiddles at n/2; at a mixed length n = 2 f L, the post-pass's n/2, the four
    /// module constants, the kernel's twiddles at L, the count of the transpose's cycles and a
    /// leader of each (src/fft_mixed.h).
    constexpr std::size_t fft_float_table_size(std::size_t n) noexcept {
        if (!fft_mixed_length(n)) {
            return n / 2u + fft_kernel_table_size(n / 2u);
        }
        return n / 2u + 4u + fft_kernel_table_size(n / 2u / fft_odd_part(n)) + 1u + fft_cycle_count(n);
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
        static_assert(std::is_same<S, float>::value || std::is_same<S, double>::value || std::is_same<S, q15>::value
                          || std::is_same<S, q31>::value,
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

    CATENAE_END_FFT_NAMESPACE

} // namespace detail


/// What a plan made at run time is asked for: its length. `fft_spec{}` is 1024.
struct fft_spec {
    std::size_t length = 1024; ///< N, a length `fft_accepts`

    /// A copy with this `length`.
    constexpr fft_spec with_length(std::size_t value) const noexcept {
        return with(*this, &fft_spec::length, value);
    }
};


CATENAE_BEGIN_FFT_NAMESPACE


/// How many bits the forward grows a length-n spectrum by, a constant of the format and
/// the length, so a spectrum's format is its type: 0 for float and double, log2 n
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


/// Whether `fft_plan<S>::from_spec(fft_spec{n}, workspace)` takes n: a power of two in the range of this
/// build's engine for S, 4 to 2^20 on the own engines, 4 to 65536 on vDSP, and on
/// CMSIS-DSP 32 to 4096 in float and 32 to 8192 in q15 and q31; and on the own float and
/// double engines also 2^k times 3, 5 or 15, a multiple of 8, from 24 to 2^20.
template <typename S>
constexpr bool fft_accepts(std::size_t n) noexcept {
    using traits = detail::fft_engine_traits<S>;
    return (n >= traits::k_min && n <= traits::k_max && detail::fft_power_of_two(n))
           || (traits::k_mixed && detail::fft_mixed_length(n));
}


/// Whether `fft_plan<S>::of<N>()` compiles for n: a length `fft_accepts`, and on the own
/// engines one with constant tables, to 65536 at a power of two and to 16384 otherwise.
template <typename S>
constexpr bool fft_accepts_constant(std::size_t n) noexcept {
    return fft_accepts<S>(n)
           && n <= (detail::fft_power_of_two(n) ? detail::fft_engine_traits<S>::k_max_constant
                                                : detail::k_fft_max_mixed_constant);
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
/// engine's: on the own engines N/2 for q15's forward, its input widened to Q2.29, and
/// none for float, double and q31; on CMSIS-DSP N/2 in float and N in q15 and q31, its
/// output; on vDSP N/2 and 256 bytes, its two halves, each placed.
template <typename S>
constexpr std::size_t fft_scratch_size(std::size_t n) noexcept {
    static_assert(detail::fft_checked<S>::k_ok, "");
    return detail::fft_engine_traits<S>::scratch_size(n);
}


/// The values of `storage_t<S>` `fft_plan<S>::from_spec(fft_spec{n}, workspace)` needs: its tables.
template <typename S>
constexpr std::size_t fft_workspace_size(std::size_t n) noexcept {
    return fft_table_size<S>(n);
}


CATENAE_END_FFT_NAMESPACE


namespace detail {

    CATENAE_BEGIN_FFT_NAMESPACE

    /// The values of a constant length's table, evaluated once a length: the size of a mixed
    /// length counts the transpose's cycles, and Clang does not remember a constexpr call's
    /// value.
    template <typename S, std::size_t N>
    inline constexpr std::size_t k_fft_table_size = fft_table_size<S>(N);

    /// Whether S's constant tables come at length n: on the own engines the lengths
    /// `fft_accepts_constant<S>`, and on a back end, whose tables are its own, a power of two.
    template <typename S>
    constexpr bool fft_constant_tables(std::size_t n) noexcept {
        return fft_engine_traits<S>::k_own ? fft_accepts_constant<S>(n) : fft_has_tables(n);
    }

    CATENAE_END_FFT_NAMESPACE

} // namespace detail


CATENAE_BEGIN_FFT_NAMESPACE


/// The constant tables of one length and format, in ROM and shared by every plan of
/// that length. Defined in the compiled core, so an image holds only the lengths it uses.
template <typename S, std::size_t N>
struct fft_tables {
    static_assert(detail::fft_checked<S>::k_ok, "");
    static_assert(detail::fft_constant_tables<S>(N),
                  "catenae: an FFT's constant tables are, in float and double, a power of two from 4 to 65536 or "
                  "2^k times 3, 5 or 15 from 24 to 16384, a multiple of 8; in q15 and q31, a power of two from 4 "
                  "to 65536");

    /// The tables (src/fft_srdif.h and src/fft_mixed.h say what is where).
    static const std::array<storage_t<S>, detail::k_fft_table_size<S, N>> values;
};


template <typename S, std::size_t N>
class fft_fixed_plan;


/// A real FFT of one length: a view of its tables and the length.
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
    static expected<fft_plan, status> from_spec(const fft_spec& spec, span<value_type> workspace) noexcept;

    /// The length N.
    constexpr std::size_t size() const noexcept {
        return m_size;
    }

    /// The forward transform in place over `frame`, N/2 + 1 values: the samples in, as
    /// {x[2n], x[2n + 1]} in entries 0 to N/2 - 1, and the bins out. A frame of any
    /// other size fails `check::fft_frame_size`. Only where the engine takes no scratch.
    void forward(span<complex_type> frame) const noexcept {
        static_assert(!(traits::k_q15 && traits::k_own),
                      "catenae: a q15 forward takes its scratch: forward(frame, scratch)");
        static_assert(!traits::k_scratch,
                      "catenae: this build's FFT back end takes its scratch: forward(frame, scratch)");
        check_always(frame.size() == fft_bins(m_size), check::fft_frame_size);
        run_forward_any(frame.data());
    }

    /// The forward, as above, with `scratch` of `fft_scratch_size<S>(N)` entries, which
    /// it overwrites (none where the engine takes none); scratch of any other size fails
    /// `check::fft_scratch_size`. The same call on every engine.
    void forward(span<complex_type> frame, span<scratch_type> scratch) const noexcept {
        check_always(frame.size() == fft_bins(m_size), check::fft_frame_size);
        check_always(scratch.size() == fft_scratch_size<S>(m_size), check::fft_scratch_size);
        if constexpr (traits::k_scratch) {
            run_forward(frame.data(), scratch.data());
        }
        else {
            run_forward_any(frame.data());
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
        check_always(frame.size() == fft_bins(m_size), check::fft_frame_size);
        return run_inverse_any(frame.data());
    }

    /// The inverse, as above, with `scratch` of `fft_scratch_size<S>(N)` entries, which it
    /// overwrites; scratch of any other size fails `check::fft_scratch_size`. @return e.
    [[nodiscard]] int inverse(span<complex_type> frame, span<scratch_type> scratch) const noexcept {
        static_assert(!traits::k_q15, "catenae: a q15 spectrum is for analysis only: it has no inverse (D38)");
        check_always(frame.size() == fft_bins(m_size), check::fft_frame_size);
        check_always(scratch.size() == fft_scratch_size<S>(m_size), check::fft_scratch_size);
        if constexpr (traits::k_scratch) {
            return run_inverse(frame.data(), scratch.data());
        }
        else {
            return run_inverse_any(frame.data());
        }
    }

  private:
    template <typename, std::size_t>
    friend class fft_fixed_plan;

    constexpr fft_plan(const value_type* tables, std::size_t n) noexcept
    : m_tables(tables)
    , m_size(n) {}

    /// The transforms over a frame of fft_bins(m_size) values, in the compiled core: without
    /// scratch on the own engines, with it on the own q15 forward and every back end. On the
    /// own float and double, run_forward and run_inverse transform a power of two and the mixed
    /// ones a length with a factor 3 or 5: each a path of its own, so a constant plan links its
    /// length's alone.
    void run_forward(complex_type* frame) const noexcept;
    void run_forward(complex_type* frame, scratch_type* scratch) const noexcept;
    int  run_inverse(complex_type* frame) const noexcept;
    int  run_inverse(complex_type* frame, scratch_type* scratch) const noexcept;
    void run_forward_mixed(complex_type* frame) const noexcept;
    int  run_inverse_mixed(complex_type* frame) const noexcept;

    /// The transform without scratch at a length known when it runs: a plan made at run time
    /// dispatches on it, and so references both paths.
    void run_forward_any(complex_type* frame) const noexcept {
        if constexpr (traits::k_mixed) {
            if (!detail::fft_power_of_two(m_size)) {
                run_forward_mixed(frame);
                return;
            }
        }
        run_forward(frame);
    }

    int run_inverse_any(complex_type* frame) const noexcept {
        if constexpr (traits::k_mixed) {
            if (!detail::fft_power_of_two(m_size)) {
                return run_inverse_mixed(frame);
            }
        }
        return run_inverse(frame);
    }

    const value_type* m_tables; ///< fft_table_size<S>(m_size) values; none on a back end
    std::size_t       m_size;   ///< N
};


/// A real FFT whose length N is in its type, over `fft_tables<S, N>` on the own
/// engines: a frame or scratch of static extent is checked when it compiles, one of dynamic
/// extent when it runs.
template <typename S, std::size_t N>
class fft_fixed_plan {
    static_assert(detail::fft_checked<S>::k_ok, "");
    using traits = detail::fft_engine_traits<S>;
    static_assert(!traits::k_own || fft_accepts_constant<S>(N),
                  "catenae: an FFT's constant tables are, in float and double, a power of two from 4 to 65536 or "
                  "2^k times 3, 5 or 15 from 24 to 16384, a multiple of 8; in q15 and q31, a power of two from 4 "
                  "to 65536");
    static_assert(traits::k_engine != detail::fft_engine::cmsis || !std::is_same<S, float>::value || fft_accepts<S>(N),
                  "catenae: CMSIS-DSP's float FFT takes a power of two from 32 to 4096 (PLAN.md 7.2)");
    static_assert(traits::k_engine != detail::fft_engine::cmsis || std::is_same<S, float>::value || fft_accepts<S>(N),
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
    static constexpr std::size_t size() noexcept {
        return N;
    }

    /// The same plan, for code that takes any length: `fft_plan<S>(fixed)`.
    constexpr explicit operator fft_plan<S>() const noexcept {
        return plan();
    }

    /// The forward transform in place over `frame` (see fft_plan<S>::forward), where the
    /// engine takes no scratch.
    template <std::size_t E>
    void forward(span<complex_type, E> frame) const noexcept {
        static_assert(!(traits::k_q15 && traits::k_own),
                      "catenae: a q15 forward takes its scratch: forward(frame, scratch)");
        static_assert(!traits::k_scratch,
                      "catenae: this build's FFT back end takes its scratch: forward(frame, scratch)");
        check_frame_extent<E>(frame.size());
        run_forward_n(frame.data());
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
        check_frame_extent<E>(frame.size());
        check_scratch_extent<ES>(scratch.size());
        if constexpr (traits::k_scratch) {
            plan().run_forward(frame.data(), scratch.data());
        }
        else {
            run_forward_n(frame.data());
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
        check_frame_extent<E>(frame.size());
        return run_inverse_n(frame.data());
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
        check_frame_extent<E>(frame.size());
        check_scratch_extent<ES>(scratch.size());
        if constexpr (traits::k_scratch) {
            return plan().run_inverse(frame.data(), scratch.data());
        }
        else {
            return run_inverse_n(frame.data());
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
    /// A frame of static extent other than `bins` does not compile; one of dynamic extent
    /// fails `check::fft_frame_size` when it runs.
    template <std::size_t E>
    static void check_frame_extent(std::size_t size) noexcept {
        if constexpr (E == dynamic_extent) {
            check_always(size == bins, check::fft_frame_size);
        }
        else {
            static_cast<void>(size);
            static_assert(E == bins, "catenae: an FFT frame of length N holds N/2 + 1 bins");
        }
    }

    /// A scratch of static extent other than `scratch_size` does not compile; one of dynamic
    /// extent fails `check::fft_scratch_size` when it runs.
    template <std::size_t ES>
    static void check_scratch_extent(std::size_t size) noexcept {
        if constexpr (ES == dynamic_extent) {
            check_always(size == scratch_size, check::fft_scratch_size);
        }
        else {
            static_cast<void>(size);
            static_assert(ES == scratch_size || !(traits::k_q15 && traits::k_own),
                          "catenae: a q15 FFT's scratch of length N holds N/2 entries");
            static_assert(ES == scratch_size || (traits::k_q15 && traits::k_own),
                          "catenae: an FFT's scratch of length N holds fft_scratch_size<S>(N) entries");
        }
    }

    /// Whether N is a length of the mixed path.
    static constexpr bool k_mixed_n = traits::k_mixed && !detail::fft_power_of_two(N);

    /// The transforms without scratch on N's own path alone.
    static void run_forward_n(complex_type* frame) noexcept {
        if constexpr (k_mixed_n) {
            plan().run_forward_mixed(frame);
        }
        else {
            plan().run_forward(frame);
        }
    }

    static int run_inverse_n(complex_type* frame) noexcept {
        if constexpr (k_mixed_n) {
            return plan().run_inverse_mixed(frame);
        }
        else {
            return plan().run_inverse(frame);
        }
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

/// The lengths of the set the compiled core holds tables for, in float and double alone: 2^k
/// times 3, 5 or 15, a multiple of 8, to 16384.
// clang-format off
#define CATENAE_FFT_MIXED_LENGTHS(X)                                                                                   \
    X(24) X(40) X(48) X(80) X(96) X(120) X(160) X(192) X(240) X(320) X(384) X(480) X(640) X(768) X(960) X(1280)        \
    X(1536) X(1920) X(2560) X(3072) X(3840) X(5120) X(6144) X(7680) X(10240) X(12288) X(15360)
// clang-format on

// The compiled members alone: the checked transforms stay inline in the caller's file. On
// the own engines the constant tables of every length too; a back end has none.
#if CATENAE_FFT_F32 != CATENAE_FFT_NONE
#if CATENAE_FFT_F32 == CATENAE_FFT_OWN
#define CATENAE_FFT_DECLARE_F32(n) extern template struct fft_tables<float, n>;
CATENAE_FFT_LENGTHS(CATENAE_FFT_DECLARE_F32)
CATENAE_FFT_MIXED_LENGTHS(CATENAE_FFT_DECLARE_F32)
#undef CATENAE_FFT_DECLARE_F32
extern template void fft_plan<float>::run_forward(complex<float>*) const noexcept;
extern template int  fft_plan<float>::run_inverse(complex<float>*) const noexcept;
extern template void fft_plan<float>::run_forward_mixed(complex<float>*) const noexcept;
extern template int  fft_plan<float>::run_inverse_mixed(complex<float>*) const noexcept;
#else
extern template void fft_plan<float>::run_forward(complex<float>*, complex<float>*) const noexcept;
extern template int  fft_plan<float>::run_inverse(complex<float>*, complex<float>*) const noexcept;
#endif
extern template expected<fft_plan<float>, status> fft_plan<float>::from_spec(const fft_spec&, span<float>) noexcept;
#endif
#if CATENAE_FFT_F64 != CATENAE_FFT_NONE
#if CATENAE_FFT_F64 == CATENAE_FFT_OWN
#define CATENAE_FFT_DECLARE_F64(n) extern template struct fft_tables<double, n>;
CATENAE_FFT_LENGTHS(CATENAE_FFT_DECLARE_F64)
CATENAE_FFT_MIXED_LENGTHS(CATENAE_FFT_DECLARE_F64)
#undef CATENAE_FFT_DECLARE_F64
extern template void fft_plan<double>::run_forward(complex<double>*) const noexcept;
extern template int  fft_plan<double>::run_inverse(complex<double>*) const noexcept;
extern template void fft_plan<double>::run_forward_mixed(complex<double>*) const noexcept;
extern template int  fft_plan<double>::run_inverse_mixed(complex<double>*) const noexcept;
#else
extern template void fft_plan<double>::run_forward(complex<double>*, complex<double>*) const noexcept;
extern template int  fft_plan<double>::run_inverse(complex<double>*, complex<double>*) const noexcept;
#endif
extern template expected<fft_plan<double>, status> fft_plan<double>::from_spec(const fft_spec&, span<double>) noexcept;
#endif
#if CATENAE_FFT_Q15 != CATENAE_FFT_NONE
#if CATENAE_FFT_Q15 == CATENAE_FFT_OWN
#define CATENAE_FFT_DECLARE_Q15(n) extern template struct fft_tables<q15, n>;
CATENAE_FFT_LENGTHS(CATENAE_FFT_DECLARE_Q15)
#undef CATENAE_FFT_DECLARE_Q15
extern template void fft_plan<q15>::run_forward(complex<std::int16_t>*, complex<std::int32_t>*) const noexcept;
#else
extern template void fft_plan<q15>::run_forward(complex<std::int16_t>*, complex<std::int16_t>*) const noexcept;
#endif
extern template expected<fft_plan<q15>, status> fft_plan<q15>::from_spec(const fft_spec&, span<std::int16_t>) noexcept;
#endif
#if CATENAE_FFT_Q31 != CATENAE_FFT_NONE
#if CATENAE_FFT_Q31 == CATENAE_FFT_OWN
#define CATENAE_FFT_DECLARE_Q31(n) extern template struct fft_tables<q31, n>;
CATENAE_FFT_LENGTHS(CATENAE_FFT_DECLARE_Q31)
#undef CATENAE_FFT_DECLARE_Q31
extern template void fft_plan<q31>::run_forward(complex<std::int32_t>*) const noexcept;
extern template int  fft_plan<q31>::run_inverse(complex<std::int32_t>*) const noexcept;
#else
extern template void fft_plan<q31>::run_forward(complex<std::int32_t>*, complex<std::int32_t>*) const noexcept;
extern template int  fft_plan<q31>::run_inverse(complex<std::int32_t>*, complex<std::int32_t>*) const noexcept;
#endif
extern template expected<fft_plan<q31>, status> fft_plan<q31>::from_spec(const fft_spec&, span<std::int32_t>) noexcept;
#endif

CATENAE_END_FFT_NAMESPACE


/// A plan of a length known when it runs views its tables, which may be a caller's: true on every
/// engine, a back end that has none among them. A plan of a constant length holds nothing.
template <typename S>
struct holds_view<fft_plan<S>> : std::true_type {};


CATENAE_END_NAMESPACE

#endif // CATENAE_FFT_H
