// Copyright 2026 Timothy Place

/// @file check_main.cpp
/// @brief What the rows assume of one another, checked on every value rather than on a row's checksum of
/// two values a call: run on the host by run.sh before anything is counted.
///
/// Throwaway (docs/sketches/multiband). 1000 calls of 64 frames, stereo but where it says mono, of each of
/// three inputs, the
/// rows' noise, one frame of 1 and then silence, and a constant 1: the moving crossover at rest is the
/// static one, as the ramping bank at rest is the static bank, and each_band is nested parallels however they are
/// nested, bit for bit; the multiband of two gains is, to a rounding that it prints, the two bands composed as they are
/// today; and a filter bank's row writes what a bank made from its spec writes. It returns 1 where one is not.
/// Last it says how much of the rows' noise each band's compressor is at work on, at each threshold the rows
/// have, and returns 1 where at the lower one a band is not at work.

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>

#include "shapes.h"

namespace {

    using shapes::redesign;

    enum class input { noise, impulse, constant };

    constexpr std::array<input, 3>       k_inputs = {input::noise, input::impulse, input::constant};
    constexpr std::array<const char*, 3> k_names  = {"noise", "an impulse", "a constant 1"};

    template <typename Path>
    std::vector<float> run(const Path& path, input what) {
        constexpr std::size_t          in_ch  = Path::input_port::values_per_frame;
        constexpr std::size_t          out_ch = Path::output_port::values_per_frame;
        const auto                     memory = std::make_unique<catenae::memory_of<Path>>();
        std::array<float, 64 * in_ch>  in{};
        std::array<float, 64 * out_ch> out{};
        std::vector<float>             all;
        std::uint32_t                  seed = 1;
        path.reset(memory->state);
        for (int call = 0; call < 1000; ++call) {
            for (float& v : in) {
                seed = seed * 1664525u + 1013904223u;
                v    = static_cast<float>(seed / 256u) / 16777216.0f - 0.5f;
            }
            if (what == input::constant) {
                in.fill(1.0f);
            }
            else if (what == input::impulse) {
                in.fill(0.0f);
                for (std::size_t c = 0; c < in_ch && call == 0; ++c) {
                    in[c] = 1.0f;
                }
            }
            path.process(*memory, in, out);
            all.insert(all.end(), out.begin(), out.end());
        }
        return all;
    }

    template <typename A, typename B>
    bool same(const char* what, const A& a, const B& b) {
        std::size_t n     = 0;
        std::size_t count = 0;
        for (const input in : k_inputs) {
            const std::vector<float> x = run(a, in);
            const std::vector<float> y = run(b, in);
            if (x.size() != y.size()) {
                return false;
            }
            for (std::size_t i = 0; i < x.size(); ++i) {
                n += std::memcmp(&x[i], &y[i], sizeof(float)) != 0 ? 1u : 0u;
            }
            count += x.size();
        }
        std::printf("%-58s %8zu values, %zu differ\n", what, count, n);
        return n == 0;
    }

    template <std::size_t Bands, std::size_t Order, std::size_t Ch>
    bool forms_of() {
        char what[64];
        std::snprintf(what, sizeof what, "crossover of %d bands, order %d%s: at rest and static",
                      static_cast<int>(Bands), static_cast<int>(Order), Ch == 1 ? ", mono" : "");
        return same(what,
                    catenae::chain(shapes::split<Ch, Bands, Order, redesign::ramps>{
                        shapes::split_design<Ch, Bands, Order, redesign::ramps>()}),
                    catenae::chain(shapes::split<Ch, Bands, Order, redesign::steps>{
                        shapes::split_design<Ch, Bands, Order, redesign::steps>()}));
    }

    template <std::size_t Bands, std::size_t Order>
    bool forms() {
        return forms_of<Bands, Order, 2>() && forms_of<Bands, Order, 1>();
    }

    template <std::size_t Bands, std::size_t Sections>
    bool banks() {
        char what[64];
        std::snprintf(what, sizeof what, "bank of %d bands, sections %d: at rest and static", static_cast<int>(Bands),
                      static_cast<int>(Sections));
        return same(what,
                    catenae::chain(shapes::bank<2, Bands, Sections, redesign::ramps>{
                        shapes::bank_design_of<2, Bands, Sections, redesign::ramps>()}),
                    catenae::chain(shapes::bank<2, Bands, Sections, redesign::steps>{
                        shapes::bank_design_of<2, Bands, Sections, redesign::steps>()}));
    }

    template <std::size_t Bands>
    bool holders() {
        char       what[64];
        const auto flat = catenae::chain(shapes::flat(shapes::half, std::make_index_sequence<Bands>{}));
        std::snprintf(what, sizeof what, "each_band of %d gains and parallels nested one a level",
                      static_cast<int>(Bands));
        const bool one = same(what, flat, catenae::chain(shapes::nested<Bands>(shapes::half)));
        std::snprintf(what, sizeof what, "each_band of %d gains and parallels nested in halves",
                      static_cast<int>(Bands));
        return same(what, flat, catenae::chain(shapes::balanced<Bands>(shapes::half))) && one;
    }

    /// The largest difference between two paths' outputs, printed for each input beside the largest value.
    template <typename A, typename B>
    bool near(const char* what, const A& a, const B& b) {
        bool ok = true;
        for (std::size_t in = 0; in < k_inputs.size(); ++in) {
            const std::vector<float> x       = run(a, k_inputs[in]);
            const std::vector<float> y       = run(b, k_inputs[in]);
            float                    largest = 0.0f;
            float                    peak    = 0.0f;
            for (std::size_t i = 0; i < x.size(); ++i) {
                largest = std::fmax(largest, std::fabs(x[i] - y[i]));
                peak    = std::fmax(peak, std::fabs(x[i]));
            }
            std::printf("%s, %s: %zu values, at most %.3g apart, the largest %.3g\n", what, k_names[in], x.size(),
                        static_cast<double>(largest), static_cast<double>(peak));
            ok = largest < 1e-4f && ok;
        }
        return ok;
    }

#if SK_HAS_CATEDYN
    /// How much of the rows' noise each band's compressor is at work on: the share of a band's frames whose level is
    /// over the foot of the knee, 3 dB under the threshold, and the least and the most the reduction it
    /// applies is once the first tenth of the run is past. Whether every band's reduction stays above 0.
    template <std::size_t Bands, std::size_t Order>
    bool at_work(const catedyn::compressor_design<float>& design, double threshold_db, const char* name) {
        const auto path = catenae::chain(
            shapes::split<2, Bands, Order, redesign::steps>{shapes::split_design<2, Bands, Order, redesign::steps>()});
        const std::vector<float>            bands = run(path, input::noise);
        const catedyn::compressor<float, 2> stage{design};
        const float                         foot   = static_cast<float>(std::pow(10.0, (threshold_db - 3.0) / 20.0));
        const std::size_t                   frames = bands.size() / (2 * Bands);
        bool                                all    = true;
        std::printf(
            "%s, %d bands of order %d: a band's frames over the knee's foot; its reduction, dB, least and most\n", name,
            static_cast<int>(Bands), static_cast<int>(Order));
        for (std::size_t b = 0; b < Bands; ++b) {
            catenae::state_of<catedyn::compressor<float, 2>> st{};
            catenae::stage_traits<catedyn::compressor<float, 2>>::reset(stage, st);
            typename catedyn::compressor<float, 2>::workspace ws{};
            std::size_t                                       over  = 0;
            double                                            least = 1e9;
            double                                            most  = 0.0;
            for (std::size_t f = 0; f < frames; ++f) {
                const std::array<float, 2> in = {bands[(f * Bands + b) * 2], bands[(f * Bands + b) * 2 + 1]};
                std::array<float, 2>       out{};
                stage.run(st, ws, in, out);
                over += std::fmax(std::fabs(in[0]), std::fabs(in[1])) > foot ? 1u : 0u;
                if (f >= frames / 10) {
                    const double db = static_cast<double>(st.reduced) * 8.685889638065035;
                    least           = std::fmin(least, db);
                    most            = std::fmax(most, db);
                }
            }
            std::printf("   band %d: %5.1f %%, %6.2f to %5.2f\n", static_cast<int>(b),
                        100.0 * static_cast<double>(over) / static_cast<double>(frames), least, most);
            all = all && least > 0.0;
        }
        return all;
    }

    template <std::size_t Bands, std::size_t Order>
    bool at_both() {
        at_work<Bands, Order>(example::bus_design, -18.0, "-18 dB");
        return at_work<Bands, Order>(shapes::low_bus, -40.0, "-40 dB");
    }
#endif

} // namespace

int main() {
    bool ok = forms<2, 4>() && forms<3, 4>() && forms<4, 4>() && forms<5, 4>() && forms<6, 4>() && forms<8, 4>()
              && forms<2, 8>() && forms<3, 8>() && forms<4, 8>() && forms<2, 1>() && forms<2, 2>() && forms<2, 3>();
    ok = banks<10, 1>() && banks<31, 1>() && banks<31, 3>() && ok;
    ok = holders<4>() && holders<8>() && ok;
    ok = same("today's composition, a band's sections in two stages and in one", shapes::today(shapes::half),
              shapes::today_two(shapes::half))
         && ok;
    ok = near("multiband of 2 gains and today's composition", shapes::multiband<2, 2, 4, redesign::steps>(shapes::half),
              shapes::today(shapes::half))
         && ok;

    static std::array<sketch::band_section<float>, 93> table{};
    const auto thirds = *sketch::at_rate<float>(*sketch::standard_bands<31>(20.0f, 20000.0f), 48000.0f);
    using bank        = sketch::filter_bank<float, 2, 31, 3>;
    ok                = same("bank_tables.h's 31 bands of 3 sections and from_spec()'s",
                             catenae::chain(bank{shapes::bank_design<31, 3>()}), catenae::chain(*bank::from_spec({thirds}, table)))
         && ok;
#if SK_HAS_CATEDYN
    bool work = at_both<2, 4>();
    work &= at_both<3, 4>();
    work &= at_both<4, 4>();
    work &= at_both<5, 4>();
    work &= at_both<6, 4>();
    work &= at_both<3, 8>();
    std::printf(work ? "at -40 dB every band's compressor is at work throughout\n"
                     : "at -40 dB a band's compressor is NOT at work throughout\n");
#else
    const bool work = true;
#endif
    std::printf(ok ? "every pair is as the rows take it\n" : "a pair is NOT as the rows take it\n");
    return ok && work ? 0 : 1;
}
