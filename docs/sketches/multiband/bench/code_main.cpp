// Copyright 2026 Timothy Place

/// @file code_main.cpp
/// @brief An image that holds one stage of the sketch and prints nothing: what its code is, less the
/// image that holds none, and what catenae's link-stage gate reads.
///
/// Throwaway (docs/sketches/multiband). SK_CODE names the stage: 0 none, 1 the crossover, 2 the filter
/// bank, 3 the meter under a tap, 4 the multiband of gains, 5 catenae's svf of four sections, for
/// scale, 6 none and one product and sum in double, which the gate must refuse. SK_SPEC 0 takes a constant
/// design; 1 makes it in main from a spec whose rate is read at run time, so the image holds the
/// designer. Each resets its state, runs a chain of the stage over one buffer of 64 stereo frames and
/// leaves a sum in a volatile.

#include <array>
#include <cstddef>

#include "catenae/compiler.h"
#include "rows.h"
#include "shapes.h"

#ifndef SK_SPEC
#define SK_SPEC 0
#endif

namespace {

    [[maybe_unused]] constexpr shapes::redesign k_form =
        SK_FORM == 0 ? shapes::redesign::steps : shapes::redesign::ramps;

    [[maybe_unused]] volatile float s_rate = 48000.0f;
    volatile float                  s_sum  = 0.0f;

    std::array<float, 64 * 2>   s_in{};
    std::array<float, 64 * 124> s_out{};

#if SK_CODE == 2
    using bank_t = shapes::bank<2, SK_BANDS, SK_SECTIONS, k_form>;
#endif

#if SK_SPEC && (SK_CODE == 2 || SK_CODE == 3)
    // The ends of the list: 10 octave bands or 31 third-octave ones.
    constexpr float k_lowest  = SK_BANDS == 10 ? 31.5f : 20.0f;
    constexpr float k_highest = SK_BANDS == 10 ? 16000.0f : 20000.0f;
#if !(SK_CODE == 2 && SK_BANDS == 10)
    std::array<sketch::band_section<float>, SK_BANDS * SK_SECTIONS> s_table{};
#endif
#endif

#if SK_SPEC && SK_CODE == 2
    /// The bank of a spec by its form's own maker: held by value at 10 bands, over s_table at 31.
    auto made(const typename bank_t::spec_type& spec) noexcept {
#if SK_BANDS == 10 && SK_FORM == 0
        return bank_t::from_spec(spec);
#elif SK_BANDS == 10
        return bank_t::from_spec(spec, shapes::ramp_frames);
#elif SK_FORM == 0
        return bank_t::from_spec(spec, s_table);
#else
        return bank_t::from_spec(spec, s_table, shapes::ramp_frames);
#endif
    }
#endif

    /// Not used by the images with no stage.
    template <typename Path>
    [[maybe_unused]] CATENAE_NOINLINE void run(const Path& path) noexcept {
        static catenae::state_of<Path>     state{};
        static catenae::workspace_of<Path> workspace{};
        path.reset(state);
        const catenae::span<float> out(s_out.data(), 64 * Path::output_port::values_per_frame);
        static_cast<void>(path.process(state, workspace, catenae::span<const float>(s_in), out));
    }

} // namespace


int main() {
    for (std::size_t i = 0; i < s_in.size(); ++i) {
        s_in[i] = static_cast<float>(i % 7) * 0.125f;
    }
#if SK_CODE == 1 && !SK_SPEC
    static constexpr auto path =
        catenae::chain(shapes::split<2, SK_BANDS, 4, k_form>{shapes::split_design<2, SK_BANDS, 4, k_form>()});
    run(path);
#elif SK_CODE == 1
    using split = shapes::split<2, SK_BANDS, 4, k_form>;
    sketch::crossover_spec<float, SK_BANDS> spec{};
    float                                   hertz = 200.0f;
    for (float& f : spec.frequency) {
        f = hertz / s_rate;
        hertz *= 4.0f;
    }
#if SK_FORM == 0
    const auto stage = split::from_spec(spec);
#else
    const auto stage = split::from_spec(spec, shapes::ramp_frames);
#endif
    if (!stage) {
        return 1;
    }
    run(catenae::chain(*stage));
#elif SK_CODE == 2 && !SK_SPEC
    static constexpr auto path = catenae::chain(bank_t{shapes::bank_design_of<2, SK_BANDS, SK_SECTIONS, k_form>()});
    run(path);
#elif SK_CODE == 3 && !SK_SPEC
    static constexpr auto path = catenae::chain(shapes::metered<2, SK_BANDS, SK_SECTIONS>());
    run(path);
#elif SK_CODE == 2 || SK_CODE == 3
    const float rate = s_rate;
    const auto  list = sketch::at_rate<float>(*sketch::standard_bands<SK_BANDS>(k_lowest, k_highest), rate);
    if (!list) {
        return 1;
    }
#if SK_CODE == 2
    const auto stage = made(typename bank_t::spec_type{*list});
    if (!stage) {
        return 1;
    }
    run(catenae::chain(*stage));
#else
    using meter      = shapes::meter<2, SK_BANDS, SK_SECTIONS>;
    const auto stage = meter::from_spec({{*list}, sketch::time_weighting_fast<float>(rate)}, s_table);
    if (!stage) {
        return 1;
    }
    run(catenae::chain(catenae::tap<2, meter>{*stage}));
#endif
#elif SK_CODE == 4
    static constexpr auto path = shapes::multiband<2, SK_BANDS, 4, k_form>(shapes::half);
    run(path);
#elif SK_CODE == 5
    static constexpr auto path = shapes::svf_4();
    run(path);
#elif SK_CODE == 6
    s_out[0] = static_cast<float>(static_cast<double>(s_rate) * 0.1 + static_cast<double>(s_sum));
#endif
    float sum = 0.0f;
    for (const float v : s_out) {
        sum += v;
    }
    s_sum = sum;
    return 0;
}
