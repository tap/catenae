// Copyright 2026 Timothy Place

/// @file probe_main.cpp
/// @brief The sketch's size and stack probes, one set a build, as catenae's are: what
/// `scripts/ceilings.py` measures of the sets the design's section 12.2 names.
///
/// Throwaway (docs/sketches/multiband). SK_PROBE_CROSSOVER is a static crossover of four LR4 bands from a
/// table with the sum behind it, and a moving one made on the target from a spec whose rate is read at run
/// time and ramped to; SK_PROBE_MULTIBAND is a static multiband of four gains; SK_PROBE_FILTER_BANK is the 31
/// third-octave analyzer of one section, and a moving bank of 31 bands of three sections whose table comes
/// from elsewhere and is taken on the audio thread; SK_PROBE_DESIGNERS is each designer's whole call.
/// Everything is stereo and `float`, in buffers of 64 frames. Each call is a function out of line,
/// `sketch_probe::probe_<call>`, from which the static bound and the painted figure start.

#include <array>
#include <cstddef>

#include "call_marker.h"
#include "catenae/compiler.h"
#include "shapes.h"

#if CATENAE_PROBE_STACK
#include <cstdio>

#include "stack_meter.h"
#endif

#ifndef SK_PROBE_CROSSOVER
#define SK_PROBE_CROSSOVER 0
#endif
#ifndef SK_PROBE_MULTIBAND
#define SK_PROBE_MULTIBAND 0
#endif
#ifndef SK_PROBE_FILTER_BANK
#define SK_PROBE_FILTER_BANK 0
#endif
#ifndef SK_PROBE_DESIGNERS
#define SK_PROBE_DESIGNERS 0
#endif

namespace sketch_probe {

    using shapes::redesign;

    using stereo = std::array<float, 64 * 2>;

    namespace {

        [[maybe_unused]] volatile float s_rate = 48000.0f;
        CATENAE_CONSTINIT stereo        s_in{};

#if SK_PROBE_CROSSOVER || SK_PROBE_DESIGNERS
        /// Crossovers two octaves apart from 200 Hz, or closer from 30 Hz where there are ten bands.
        template <std::size_t Bands>
        sketch::crossover_spec<float, Bands> spec_at(float rate) noexcept {
            sketch::crossover_spec<float, Bands> spec{};
            float                                hertz = Bands > 4 ? 30.0f : 200.0f;
            for (float& f : spec.frequency) {
                f = hertz / rate;
                hertz *= Bands > 4 ? 2.0f : 4.0f;
            }
            return spec;
        }
#endif

    } // namespace

#if SK_PROBE_CROSSOVER

    using moving = shapes::split<2, 4, 4, redesign::ramps>;

    CATENAE_PROBE_NOINLINE void probe_reset() noexcept;
    CATENAE_PROBE_NOINLINE void probe_process(const stereo& in, stereo& out) noexcept;
    CATENAE_PROBE_NOINLINE bool probe_make(float rate) noexcept;
    CATENAE_PROBE_NOINLINE void probe_process_moving(const stereo& in) noexcept;

    namespace {

        constexpr auto         k_path   = shapes::split_sum<2, 4, 4, redesign::steps>();
        CATENAE_CONSTINIT auto s_moving = catenae::chain(moving{shapes::split_design<2, 4, 4, redesign::ramps>()});

        CATENAE_CONSTINIT catenae::memory_of<decltype(k_path)> s_memory{};
        CATENAE_CONSTINIT catenae::memory_of<decltype(s_moving)> s_moving_memory{};
        CATENAE_CONSTINIT std::array<float, 64 * 8> s_bands{};
        CATENAE_CONSTINIT stereo                    s_out{};

    } // namespace

    CATENAE_PROBE_NOINLINE void probe_reset() noexcept {
        k_path.reset(s_memory);
        s_moving.reset(s_moving_memory);
    }

    CATENAE_PROBE_NOINLINE void probe_process(const stereo& in, stereo& out) noexcept {
        k_path.process(s_memory, in, out);
    }

    CATENAE_PROBE_NOINLINE bool probe_make(float rate) noexcept {
        const auto design = moving::design_type::from_spec(spec_at<4>(rate), shapes::ramp_frames);
        if (!design) {
            return false;
        }
        catenae::apply_design<moving>(s_moving, *design);
        return true;
    }

    CATENAE_PROBE_NOINLINE void probe_process_moving(const stereo& in) noexcept {
        s_moving.process(s_moving_memory, in, s_bands);
    }

    template <typename Call>
    bool every(Call&& call) {
        bool made = false;
        call("reset", [] { probe_reset(); });
        call("process", [] { probe_process(s_in, s_out); });
        call("make", [&made] { made = probe_make(s_rate); });
        call("process_moving", [] { probe_process_moving(s_in); });
        return made;
    }

#elif SK_PROBE_MULTIBAND

    CATENAE_PROBE_NOINLINE void probe_reset() noexcept;
    CATENAE_PROBE_NOINLINE void probe_process(const stereo& in, stereo& out) noexcept;

    namespace {

        constexpr auto k_path = shapes::multiband<2, 4, 4, redesign::steps>(shapes::half);

        CATENAE_CONSTINIT catenae::memory_of<decltype(k_path)> s_memory{};
        CATENAE_CONSTINIT stereo                               s_out{};

    } // namespace

    CATENAE_PROBE_NOINLINE void probe_reset() noexcept {
        k_path.reset(s_memory);
    }

    CATENAE_PROBE_NOINLINE void probe_process(const stereo& in, stereo& out) noexcept {
        k_path.process(s_memory, in, out);
    }

    template <typename Call>
    bool every(Call&& call) {
        call("reset", [] { probe_reset(); });
        call("process", [] { probe_process(s_in, s_out); });
        return true;
    }

#elif SK_PROBE_FILTER_BANK

    using moving = shapes::bank<2, 31, 3, redesign::ramps>;
    using table  = moving::design_type::table_type;

    CATENAE_PROBE_NOINLINE void probe_reset() noexcept;
    CATENAE_PROBE_NOINLINE void probe_analyze(const stereo& in, stereo& out) noexcept;
    CATENAE_PROBE_NOINLINE void probe_take(const table& next) noexcept;
    CATENAE_PROBE_NOINLINE void probe_process_moving(const stereo& in) noexcept;

    namespace {

        constexpr auto k_analyzer = catenae::chain(shapes::metered<2, 31, 1>());

        // The table the moving bank views is the audio thread's own; the next one is copied into it.
        CATENAE_CONSTINIT table s_table{shapes::thirds_31x3};
        CATENAE_CONSTINIT auto  s_moving = catenae::chain(moving{shapes::bank_design_of<2, 31, 3, redesign::ramps>()});

        CATENAE_CONSTINIT catenae::memory_of<decltype(k_analyzer)> s_memory{};
        CATENAE_CONSTINIT catenae::memory_of<decltype(s_moving)> s_moving_memory{};
        CATENAE_CONSTINIT std::array<float, 64 * 62> s_bands{};
        CATENAE_CONSTINIT stereo                     s_out{};

    } // namespace

    CATENAE_PROBE_NOINLINE void probe_reset() noexcept {
        k_analyzer.reset(s_memory);
        s_moving.reset(s_moving_memory);
    }

    CATENAE_PROBE_NOINLINE void probe_analyze(const stereo& in, stereo& out) noexcept {
        k_analyzer.process(s_memory, in, out);
    }

    CATENAE_PROBE_NOINLINE void probe_take(const table& next) noexcept {
        s_table = next;
        catenae::apply_design<moving>(
            s_moving, moving::design_type::from_table(s_table.sections, s_table.numbers, shapes::ramp_frames));
    }

    CATENAE_PROBE_NOINLINE void probe_process_moving(const stereo& in) noexcept {
        s_moving.process(s_moving_memory, in, s_bands);
    }

    template <typename Call>
    bool every(Call&& call) {
        call("reset", [] { probe_reset(); });
        call("analyze", [] { probe_analyze(s_in, s_out); });
        call("take", [] { probe_take(shapes::thirds_31x3_q8); });
        call("process_moving", [] { probe_process_moving(s_in); });
        return true;
    }

#elif SK_PROBE_DESIGNERS

    CATENAE_PROBE_NOINLINE bool probe_crossover_4_lr4(const sketch::crossover_spec<float, 4>& spec) noexcept;
    CATENAE_PROBE_NOINLINE bool probe_crossover_10_lr8(const sketch::crossover_spec<float, 10>& spec) noexcept;
    CATENAE_PROBE_NOINLINE bool probe_bank_31x3(const sketch::filter_bank_spec<float, 31>& spec) noexcept;
    CATENAE_PROBE_NOINLINE bool probe_meter_31x1(const sketch::filter_bank_spec<float, 31>& spec, float time) noexcept;
    CATENAE_PROBE_NOINLINE bool probe_svf(float frequency) noexcept;

    namespace {

        using bank  = shapes::bank<2, 31, 3, redesign::steps>;
        using meter = shapes::meter<2, 31, 1>;

        // What each call writes, in static storage, so that a figure is the designer's and not its result's.
        CATENAE_CONSTINIT auto s_four = shapes::split<2, 4, 4, redesign::steps>{shapes::split_at<4, 4>()};
        CATENAE_CONSTINIT auto s_ten  = shapes::split<2, 10, 8, redesign::steps>{shapes::split_at<10, 8>()};
        CATENAE_CONSTINIT auto s_svf =
            catenae::svf_design<float, 1>::from_table({{{0.324919701f, 1.41421354f, 0.0f, 0.0f, 1.0f}}},
                                                      {7.88784266f, 7.8188014f, 1579, 205, 5.34408844e-34f}, 0);
        CATENAE_CONSTINIT std::array<sketch::band_section<float>, 93> s_three{};
        CATENAE_CONSTINIT std::array<sketch::band_section<float>, 31> s_one{};
        CATENAE_CONSTINIT sketch::filter_bank_spec<float, 31> s_thirds{};
        CATENAE_CONSTINIT sketch::crossover_spec<float, 4> s_four_spec{};
        CATENAE_CONSTINIT sketch::crossover_spec<float, 10> s_ten_spec{};
        volatile float                                      s_kept = 0.0f;

    } // namespace

    CATENAE_PROBE_NOINLINE bool probe_crossover_4_lr4(const sketch::crossover_spec<float, 4>& spec) noexcept {
        const auto design = sketch::crossover_design<float, 4, 4>::from_spec(spec);
        if (design) {
            s_four.set_design(*design);
        }
        return design.has_value();
    }

    CATENAE_PROBE_NOINLINE bool probe_crossover_10_lr8(const sketch::crossover_spec<float, 10>& spec) noexcept {
        const auto design = sketch::crossover_design<float, 10, 8>::from_spec(spec);
        if (design) {
            s_ten.set_design(*design);
        }
        return design.has_value();
    }

    CATENAE_PROBE_NOINLINE bool probe_bank_31x3(const sketch::filter_bank_spec<float, 31>& spec) noexcept {
        const auto design = bank::design_type::from_spec(spec, s_three);
        s_kept            = s_three.front().g;
        return design.has_value();
    }

    CATENAE_PROBE_NOINLINE bool probe_meter_31x1(const sketch::filter_bank_spec<float, 31>& spec, float time) noexcept {
        const auto design = meter::design_type::from_spec({spec, time}, s_one);
        s_kept            = s_one.front().g;
        return design.has_value();
    }

    CATENAE_PROBE_NOINLINE bool probe_svf(float frequency) noexcept {
        const auto design =
            catenae::svf_design<float, 1>::from_spec(catenae::svf_spec<float>{}.with_frequency(frequency));
        if (design) {
            s_svf = *design;
        }
        return design.has_value();
    }

    template <typename Call>
    bool every(Call&& call) {
        const float rate = s_rate;
        s_four_spec      = spec_at<4>(rate);
        s_ten_spec       = spec_at<10>(rate);
        s_thirds.bands   = *sketch::at_rate<float>(*sketch::standard_bands<31>(20.0f, 20000.0f), rate);
        bool ok          = true;
        call("crossover_4_lr4", [&ok] { ok = probe_crossover_4_lr4(s_four_spec) && ok; });
        call("crossover_10_lr8", [&ok] { ok = probe_crossover_10_lr8(s_ten_spec) && ok; });
        call("bank_31x3", [&ok] { ok = probe_bank_31x3(s_thirds) && ok; });
        call("meter_31x1", [&ok, rate] { ok = probe_meter_31x1(s_thirds, 0.125f * rate) && ok; });
        call("svf", [&ok, rate] { ok = probe_svf(1000.0f / rate) && ok; });
        return ok;
    }

#else
#error "no probe set"
#endif

} // namespace sketch_probe


int main() {
    sketch_probe::s_in.fill(0.25f);
#if CATENAE_PROBE_STACK
    bool       within = true;
    const bool made   = sketch_probe::every([&within](const char* name, auto&& call) {
        const std::size_t used = catenae_probe::high_water(call);
        std::printf("CATENAE_STACK %s %lu\n", name, static_cast<unsigned long>(used));
        within = within && used < catenae_probe::paint_bytes;
    });
    std::printf("CATENAE_PROBE_DONE ok=%d\n", made && within ? 1 : 0);
    return 0;
#else
    return sketch_probe::every([](const char*, auto&& call) { call(); }) ? 0 : 1;
#endif
}
