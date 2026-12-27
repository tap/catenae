// Copyright 2026 Timothy Place

/// @file check_main.cpp
/// @brief What the rows assume of one another, checked on every value rather than on a row's checksum of
/// two values a call: run on the host by run.sh before anything is counted.
///
/// Throwaway (docs/sketches/multiband). 1000 calls of 64 stereo frames of each of three inputs, the
/// rows' noise, one frame of 1 and then silence, and a constant 1: the moving crossover at rest is the
/// static one, as the ramping bank at rest is the static bank, and each_band is nested parallels however they are
/// nested, bit for bit; the multiband of two gains is, to a rounding that it prints, the two bands composed as they are
/// today; and a filter bank's row writes what a bank made from its spec writes. It returns 1 where one is not.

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

    template <std::size_t Bands, std::size_t Order>
    bool forms() {
        char what[64];
        std::snprintf(what, sizeof what, "crossover of %d bands, order %d: at rest and static", static_cast<int>(Bands),
                      static_cast<int>(Order));
        return same(what,
                    catenae::chain(shapes::split<2, Bands, Order, redesign::ramps>{
                        shapes::split_design<2, Bands, Order, redesign::ramps>()}),
                    catenae::chain(shapes::split<2, Bands, Order, redesign::steps>{
                        shapes::split_design<2, Bands, Order, redesign::steps>()}));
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
    std::printf(ok ? "every pair is as the rows take it\n" : "a pair is NOT as the rows take it\n");
    return ok ? 0 : 1;
}
