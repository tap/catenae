/// @file designers_probe.cpp
/// @brief What the designers' from_spec() and from_taps() cost in stack (PLAN.md 3.3: on each
/// design's card): one cookbook section, the Butterworth at each section count, three FIR designs,
/// the three dynamics designs, an FFT FIR's spectrum, the EBU's peak programme meter, the
/// K-weighting, the state-variable filter's four sections in float and in double, a leveler's
/// design and a pink noise's.
//
// Copyright 2026 Timothy Place
//
// Each call is one from_spec() or from_taps() through the compiled designers
// (src/biquad_design.cpp) and the header tail search (catenae/detail/recursive_tail.h), whose
// matrices are on the stack: its static worst path and its painted high-water are each a figure
// of this probe set (scripts/ceilings.py). Painted over 32 KiB: the search takes about 20 KiB at eight sections.
// An FIR's from_spec() designs half its taps in double, on the stack by value (63 float taps, 255
// Q15 taps) or in the caller's workspace (1,023 float taps into a table). An FFT FIR's spectrum
// runs the double transform of 512 over the 255 ROM taps of examples/fft_fir_tables.h, in the
// caller's workspace. The peak programme meter's simulates its integration's burst in double;
// the K-weighting's makes its two sections again and searches their tails, as a cascade's does.
// The state-variable filter's works in the design's own type (src/svf_design.cpp) and searches
// nothing; its float image without double is svf_float_designer_probe.cpp. The leveler's is the
// stereo programme's of examples/leveling_tables.h: a few log10, exp and expm1 in double. The
// pink noise's is the example's of examples/test_signals.cpp, 0.1 RMS at a crest factor of 6 dB:
// a bisection in double through erfc and exp (src/pink_noise_design.cpp).
// This image links the designers' software double and libm; the recursive and FIR probes are
// the ones the link-stage gate reads.

#include <array>
#include <cstddef>

#include "call_marker.h"
#include "catenae/agc_design.h"
#include "catenae/biquad_design.h"
#include "catenae/dynamics_design.h"
#include "catenae/fft_fir_design.h"
#include "catenae/fir_design.h"
#include "catenae/loudness_design.h"
#include "catenae/pink_noise.h"
#include "catenae/ppm_design.h"
#include "catenae/svf_design.h"
#include "fft_fir_tables.h"
#include "leveling_tables.h"

#if CATENAE_PROBE_STACK
#include <cstdio>

#define CATENAE_PROBE_PAINT_BYTES 32768
#include "stack_meter.h"
#endif

namespace catenae_probe {

    CATENAE_PROBE_NOINLINE bool probe_cookbook() noexcept;
    CATENAE_PROBE_NOINLINE bool probe_butterworth_2() noexcept;
    CATENAE_PROBE_NOINLINE bool probe_butterworth_4() noexcept;
    CATENAE_PROBE_NOINLINE bool probe_butterworth_8() noexcept;
    CATENAE_PROBE_NOINLINE bool probe_butterworth_16() noexcept;
    CATENAE_PROBE_NOINLINE bool probe_fir_63() noexcept;
    CATENAE_PROBE_NOINLINE bool probe_fir_q15_255() noexcept;
    CATENAE_PROBE_NOINLINE bool probe_fir_1023() noexcept;
    CATENAE_PROBE_NOINLINE bool probe_compressor() noexcept;
    CATENAE_PROBE_NOINLINE bool probe_limiter() noexcept;
    CATENAE_PROBE_NOINLINE bool probe_expander() noexcept;
    CATENAE_PROBE_NOINLINE bool probe_fft_fir_255() noexcept;
    CATENAE_PROBE_NOINLINE bool probe_ppm() noexcept;
    CATENAE_PROBE_NOINLINE bool probe_k_weighting() noexcept;
    CATENAE_PROBE_NOINLINE bool probe_svf() noexcept;
    CATENAE_PROBE_NOINLINE bool probe_svf_double() noexcept;
    CATENAE_PROBE_NOINLINE bool probe_agc() noexcept;
    CATENAE_PROBE_NOINLINE bool probe_pink_noise() noexcept;

    namespace {

        using long_fir = catenae::fir_design<float, 1023>;
        std::array<float, 1023>                      s_fir_table{};
        std::array<double, long_fir::workspace_size> s_fir_workspace{};
        using spectrum = catenae::fft_fir_design<float, 255, 256>;
        spectrum::table_type                                           s_spectrum{};
        std::array<catenae::complex<double>, spectrum::workspace_size> s_spectrum_workspace{};

    } // namespace

    CATENAE_PROBE_NOINLINE bool probe_cookbook() noexcept {
        return catenae::biquad_design<float>::from_spec({catenae::biquad_response::peaking, 0.05, 2.0, 6.0})
            .has_value();
    }

    CATENAE_PROBE_NOINLINE bool probe_butterworth_2() noexcept {
        return catenae::butterworth_design<float, 2>::from_spec(catenae::butterworth_spec{0.1}).has_value();
    }

    CATENAE_PROBE_NOINLINE bool probe_butterworth_4() noexcept {
        return catenae::butterworth_design<float, 4>::from_spec(catenae::butterworth_spec{0.1}).has_value();
    }

    CATENAE_PROBE_NOINLINE bool probe_butterworth_8() noexcept {
        return catenae::butterworth_design<float, 8>::from_spec(catenae::butterworth_spec{0.1}).has_value();
    }

    CATENAE_PROBE_NOINLINE bool probe_butterworth_16() noexcept {
        return catenae::butterworth_design<float, 16>::from_spec(catenae::butterworth_spec{0.1}).has_value();
    }

    CATENAE_PROBE_NOINLINE bool probe_fir_63() noexcept {
        return catenae::fir_design<float, 63>::from_spec(catenae::fir_lowpass{0.1, 60.0}).has_value();
    }

    CATENAE_PROBE_NOINLINE bool probe_fir_q15_255() noexcept {
        return catenae::fir_design<catenae::q15, 255>::from_spec(catenae::fir_lowpass{0.05, 80.0}).has_value();
    }

    CATENAE_PROBE_NOINLINE bool probe_fir_1023() noexcept {
        return long_fir::from_spec(catenae::fir_lowpass{0.02, 100.0}, catenae::span<float, 1023>(s_fir_table),
                                   catenae::span<double, long_fir::workspace_size>(s_fir_workspace))
            .has_value();
    }

    CATENAE_PROBE_NOINLINE bool probe_compressor() noexcept {
        return catenae::compressor_design<float>::from_spec({-18.0, 4.0, 6.0, 240.0, 4800.0, 6.0}).has_value();
    }

    CATENAE_PROBE_NOINLINE bool probe_limiter() noexcept {
        return catenae::limiter_design<float>::from_spec({-1.0, 2400.0}).has_value();
    }

    CATENAE_PROBE_NOINLINE bool probe_expander() noexcept {
        return catenae::expander_design<float>::from_spec({-50.0, 4.0, 6.0, 40.0, 48.0, 2400, 4800.0}).has_value();
    }

    CATENAE_PROBE_NOINLINE bool probe_fft_fir_255() noexcept {
        return spectrum::from_taps(
                   example::long_lowpass, catenae::span<spectrum::bin_type, spectrum::bins>(s_spectrum),
                   catenae::span<catenae::complex<double>, spectrum::workspace_size>(s_spectrum_workspace))
            .has_value();
    }

    CATENAE_PROBE_NOINLINE bool probe_ppm() noexcept {
        return catenae::ppm_design<float>::from_spec(catenae::ebu_ppm(48000.0)).has_value();
    }

    CATENAE_PROBE_NOINLINE bool probe_k_weighting() noexcept {
        return catenae::k_weighting_design<float>::from_spec(catenae::loudness_spec{48000.0}).has_value();
    }

    /// Four sections, a low-pass at 0.05 with a resonance of 0.9.
    template <typename S>
    bool svf_four() noexcept {
        using real = typename catenae::svf_spec<S>::real;
        return catenae::svf_design<S, 4>::from_spec(catenae::svf_spec<S>{}
                                                        .with_response(catenae::svf_response::lowpass)
                                                        .with_frequency(static_cast<real>(0.05))
                                                        .with_resonance(static_cast<real>(0.9)))
            .has_value();
    }

    CATENAE_PROBE_NOINLINE bool probe_svf() noexcept {
        return svf_four<float>();
    }

    CATENAE_PROBE_NOINLINE bool probe_svf_double() noexcept {
        return svf_four<double>();
    }

    CATENAE_PROBE_NOINLINE bool probe_agc() noexcept {
        return catenae::agc_design<float, 2>::from_spec(example::programme_spec).has_value();
    }

    CATENAE_PROBE_NOINLINE bool probe_pink_noise() noexcept {
        return catenae::pink_noise_design<float>::from_spec(catenae::pink_noise_spec{0.1, 6.0}).has_value();
    }

} // namespace catenae_probe


int main() {
#if CATENAE_PROBE_STACK
    bool              made     = true;
    const std::size_t cookbook = catenae_probe::high_water([&made] { made = catenae_probe::probe_cookbook() && made; });
    const std::size_t b2 = catenae_probe::high_water([&made] { made = catenae_probe::probe_butterworth_2() && made; });
    const std::size_t b4 = catenae_probe::high_water([&made] { made = catenae_probe::probe_butterworth_4() && made; });
    const std::size_t b8 = catenae_probe::high_water([&made] { made = catenae_probe::probe_butterworth_8() && made; });
    const std::size_t b16 =
        catenae_probe::high_water([&made] { made = catenae_probe::probe_butterworth_16() && made; });
    std::printf("CATENAE_STACK cookbook %lu\n", static_cast<unsigned long>(cookbook));
    std::printf("CATENAE_STACK butterworth_2 %lu\n", static_cast<unsigned long>(b2));
    std::printf("CATENAE_STACK butterworth_4 %lu\n", static_cast<unsigned long>(b4));
    std::printf("CATENAE_STACK butterworth_8 %lu\n", static_cast<unsigned long>(b8));
    std::printf("CATENAE_STACK butterworth_16 %lu\n", static_cast<unsigned long>(b16));
    const std::size_t f63   = catenae_probe::high_water([&made] { made = catenae_probe::probe_fir_63() && made; });
    const std::size_t f255  = catenae_probe::high_water([&made] { made = catenae_probe::probe_fir_q15_255() && made; });
    const std::size_t f1023 = catenae_probe::high_water([&made] { made = catenae_probe::probe_fir_1023() && made; });
    std::printf("CATENAE_STACK fir_63 %lu\n", static_cast<unsigned long>(f63));
    std::printf("CATENAE_STACK fir_q15_255 %lu\n", static_cast<unsigned long>(f255));
    std::printf("CATENAE_STACK fir_1023 %lu\n", static_cast<unsigned long>(f1023));
    const std::size_t comp = catenae_probe::high_water([&made] { made = catenae_probe::probe_compressor() && made; });
    const std::size_t lim  = catenae_probe::high_water([&made] { made = catenae_probe::probe_limiter() && made; });
    const std::size_t expd = catenae_probe::high_water([&made] { made = catenae_probe::probe_expander() && made; });
    std::printf("CATENAE_STACK compressor %lu\n", static_cast<unsigned long>(comp));
    std::printf("CATENAE_STACK limiter %lu\n", static_cast<unsigned long>(lim));
    std::printf("CATENAE_STACK expander %lu\n", static_cast<unsigned long>(expd));
    const std::size_t ffir = catenae_probe::high_water([&made] { made = catenae_probe::probe_fft_fir_255() && made; });
    std::printf("CATENAE_STACK fft_fir_255 %lu\n", static_cast<unsigned long>(ffir));
    const std::size_t ppm = catenae_probe::high_water([&made] { made = catenae_probe::probe_ppm() && made; });
    std::printf("CATENAE_STACK ppm %lu\n", static_cast<unsigned long>(ppm));
    const std::size_t kw = catenae_probe::high_water([&made] { made = catenae_probe::probe_k_weighting() && made; });
    std::printf("CATENAE_STACK k_weighting %lu\n", static_cast<unsigned long>(kw));
    const std::size_t sf = catenae_probe::high_water([&made] { made = catenae_probe::probe_svf() && made; });
    const std::size_t sd = catenae_probe::high_water([&made] { made = catenae_probe::probe_svf_double() && made; });
    std::printf("CATENAE_STACK svf %lu\n", static_cast<unsigned long>(sf));
    std::printf("CATENAE_STACK svf_double %lu\n", static_cast<unsigned long>(sd));
    const std::size_t ag = catenae_probe::high_water([&made] { made = catenae_probe::probe_agc() && made; });
    std::printf("CATENAE_STACK agc %lu\n", static_cast<unsigned long>(ag));
    const std::size_t pn = catenae_probe::high_water([&made] { made = catenae_probe::probe_pink_noise() && made; });
    std::printf("CATENAE_STACK pink_noise %lu\n", static_cast<unsigned long>(pn));
    const bool ok = made && b16 < catenae_probe::paint_bytes && f255 < catenae_probe::paint_bytes;
    std::printf("CATENAE_PROBE_DONE ok=%d\n", ok ? 1 : 0);
    return ok ? 0 : 1;
#else
    const bool made =
        catenae_probe::probe_cookbook() && catenae_probe::probe_butterworth_2() && catenae_probe::probe_butterworth_4()
        && catenae_probe::probe_butterworth_8() && catenae_probe::probe_butterworth_16()
        && catenae_probe::probe_fir_63() && catenae_probe::probe_fir_q15_255() && catenae_probe::probe_fir_1023()
        && catenae_probe::probe_compressor() && catenae_probe::probe_limiter() && catenae_probe::probe_expander()
        && catenae_probe::probe_fft_fir_255() && catenae_probe::probe_ppm() && catenae_probe::probe_k_weighting()
        && catenae_probe::probe_svf() && catenae_probe::probe_svf_double() && catenae_probe::probe_agc()
        && catenae_probe::probe_pink_noise();
    return made ? 0 : 1;
#endif
}
