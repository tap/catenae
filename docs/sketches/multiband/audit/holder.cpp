// Copyright 2026 Timothy Place

/// @file holder.cpp
/// @brief The holder of bands: its flush at one frame in and two out beside nested pairs', the workspace
/// its bands take, two stages side by side taken for a crossover, a band found by its place in a chain
/// that is not a multiband, and a tail past the largest.
///
/// Throwaway (docs/sketches/multiband/audit).

#include "catenae/catenae.h"
#include "holder/multiband_support.h"
#include "support.h"

namespace {

    using holder_test::nested;
    using holder_test::nested_by_caller;
    using sketch::each_band;
    using sketch::each_band_by_caller;


    /// The holder and nested pairs of the same bands: the values each gives to the end of its flush,
    /// whether what both give is the same bits, and what each states.
    template <typename A, typename B>
    void beside(const char* name, const A& each, const B& pairs) {
        const auto in   = holder_test::noise<float>(1311, A::input_port::values_per_frame);
        const auto a    = holder_test::run_to_the_end(each, in, 1, 200);
        const auto b    = holder_test::run_to_the_end(pairs, in, 2, 90);
        const bool same = std::memcmp(a.data(), b.data(), std::min(a.size(), b.size()) * sizeof(float)) == 0;
        std::printf(
            "  %-26s %zu and %zu values, what both give %s; tails %zu and %zu; latency %.0f +- %.0f and %.0f +- "
            "%.0f\n",
            name, a.size(), b.size(), same ? "the same bits" : "different", each.tail_frames(), pairs.tail_frames(),
            static_cast<double>(each.latency().nominal), static_cast<double>(each.latency().deviation),
            static_cast<double>(pairs.latency().nominal), static_cast<double>(pairs.latency().deviation));
    }


    /// A stage whose tail never ends.
    class endless : public catenae::one_to_one {
      public:
        using input_port                                  = catenae::port<float, 1>;
        using output_port                                 = input_port;
        using workspace                                   = catenae::no_workspace;
        static constexpr bool           is_in_place       = true;
        static constexpr bool           rests_at_zero     = true;
        static constexpr bool           has_exact_latency = true;
        static constexpr catenae::ratio exact_latency{0, 1};

        struct state {
            float sum;
        };

        std::size_t run(state& st, workspace&, catenae::span<const float> in, catenae::span<float> out) const noexcept {
            for (std::size_t n = 0; n < in.size(); ++n) {
                st.sum += in[n];
                out[n] = st.sum;
            }
            return in.size();
        }

        catenae::stage_latency latency() const noexcept {
            return {0.0F, 0.0F};
        }

        std::size_t tail_frames() const noexcept {
            return SIZE_MAX;
        }

        std::size_t practical_tail_frames() const noexcept {
            return SIZE_MAX;
        }

        float flush_residue() const noexcept {
            return 0.0F;
        }
    };


    struct low;
    struct high;

    template <typename T>
    constexpr std::size_t workspace_bytes = sizeof(catenae::workspace_of<T>);

} // namespace


template <>
struct catenae::is_stage<endless> : std::true_type {};


int main() {
    audit::flush_to_zero();
    std::printf("A. Every band 1 frame in and 2 out, and by the caller: the holder and nested pairs\n");
    const catenae::up2<float, 1> up{};
    const auto                   one   = up | catenae::delay<float, 1, 1>{};
    const auto                   two   = up | catenae::delay<float, 1, 2>{};
    const auto                   three = up | catenae::delay<float, 1, 3>{};
    beside("1:2, delays 2, 0, 1", catenae::chain(each_band{two, up, one}), catenae::chain(nested(two, up, one)));
    beside("1:2, delays 3, 2, 0, 1", catenae::chain(each_band{three, two, up, one}),
           catenae::chain(nested(three, two, up, one)));
    const catenae::gain<float, 1>      still(1.0F, 0);
    const catenae::delay<float, 1, 10> ten{};
    const catenae::delay<float, 1, 20> twenty{};
    const catenae::delay<float, 1, 30> thirty{};
    beside("by caller, 0, 10, 20", catenae::chain(each_band_by_caller{still, ten, twenty}),
           catenae::chain(nested_by_caller(still, ten, twenty)));
    beside("by caller, 0, 10, 20, 30", catenae::chain(each_band_by_caller{still, ten, twenty, thirty}),
           catenae::chain(nested_by_caller(still, ten, twenty, thirty)));

    std::printf("\nB. The bytes of workspace\n");
    using trim      = catenae::gain<float, 2>;
    using pair      = decltype(std::declval<trim>() | std::declval<trim>());
    using long_band = catenae::steady<catenae::fft_fir<float, 1, 257, 256>>;
    std::printf("  a band of gain | gain %zu; each_band of 1, 4 and 8 of them %zu, %zu and %zu\n",
                workspace_bytes<pair>, workspace_bytes<each_band<pair>>,
                workspace_bytes<each_band<pair, pair, pair, pair>>,
                workspace_bytes<each_band<pair, pair, pair, pair, pair, pair, pair, pair>>);
    std::printf("  a band of steady<fft_fir> of 257 taps %zu; each_band of 8 %zu\n", workspace_bytes<long_band>,
                workspace_bytes<
                    each_band<long_band, long_band, long_band, long_band, long_band, long_band, long_band, long_band>>);

    std::printf("\nC. Two mono-to-stereo copies side by side, handed to multiband_of() as its first part: ");
    const catenae::mix<float, 1, 2> copy({1.0F, 1.0F}, 0);
    const trim                      unity(1.0F, 0);
    const auto                      taken = sketch::multiband_of(each_band{copy, copy}, unity, unity);
    const std::vector<float>        in    = {1.0F, 0.0F, 0.0F, 10.0F};
    const auto                      out   = holder_test::run(taken, in, 2);
    std::printf("made\n   its input left 1 and right 0, then 0 and 10; its output %g %g, then %g %g\n",
                static_cast<double>(out[0]), static_cast<double>(out[1]), static_cast<double>(out[2]),
                static_cast<double>(out[3]));

    std::printf("\nD. Two multibands in one chain, their bands named alike, and stage<1> of the whole\n");
    using split         = sketch::crossover<float, 1, 2, 4, sketch::redesign::steps>;
    const auto crossing = holder_test::crossed<split>(1000.0);
    const auto first    = sketch::multiband_of(crossing, catenae::name<low>(still), catenae::name<high>(still));
    auto       both     = first | first;
    catenae::apply_design<low>(catenae::stage<1>(both), catenae::gain<float, 1>::design_type{}.with_level(0.5F));
    std::printf(
        "  apply_design<low>(stage<1>(chain), 0.5): the first multiband's low band is at %g, the second's at %g\n",
        static_cast<double>(catenae::stage<low>(catenae::stage<1>(both)).design().level),
        static_cast<double>(catenae::stage<low>(catenae::stage<4>(both)).design().level));

    std::printf("\nE. A band whose tail never ends beside a delay of 10: ");
    std::printf("the chain's tail is %zu frames in each_band and %zu in parallel\n",
                catenae::chain(each_band{endless{}, ten}).tail_frames(),
                catenae::chain(catenae::parallel{endless{}, ten}).tail_frames());
    return 0;
}
