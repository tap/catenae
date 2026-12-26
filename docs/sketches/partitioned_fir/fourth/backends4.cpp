// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir/fourth): what no program here runs, compiled alone by
// backends.sh. Over a configuration header that names CMSIS-DSP or vDSP: the stage and its
// designer where the transform takes scratch, which the library's headers say and no engine is
// needed for. Over one that names the library's own, by a compiler whose std::size_t is 32 bits:
// the sizes that are refused.
//
//   BACKENDS4_CASE    0 float; 1 float and double, vDSP's other type; 2 from_spec() called without
//                     the scratch, whose message backends.sh prints; 3 the sizes

#include "catenae/chain.h"
#include "catenae/steady.h"
#include "partitioned_fir_sketch4.h"

namespace {

    using sketch4::change;
    using sketch4::partitioned_fir;
    using sketch4::take_up;

#if BACKENDS4_CASE != 3

    template <typename Stage>
    std::size_t through(const typename Stage::spec_type&                spec,
                        catenae::span<typename Stage::bin_type>         table,
                        catenae::span<typename Stage::bin_type>         ring,
                        catenae::span<const typename Stage::value_type> in,
                        catenae::span<typename Stage::value_type>       out) {
        using design = typename Stage::design_type;
        static_assert(design::scratch_size > 0, "this back end takes scratch");
#if BACKENDS4_CASE == 2
        const auto made = Stage::from_spec(spec, table);
#else
        static std::array<typename design::scratch_type, design::scratch_size> scratch;
        const auto made = Stage::from_spec(spec, table, scratch);
#endif
        if (!made) {
            return 0;
        }
        static auto strip = catenae::chain(catenae::steady{Stage(*made)});
        static catenae::memory_of<decltype(strip)> memory;
        strip.reset(memory.state, catenae::backing<Stage>(ring));
        return strip.process(memory, in, out);
    }

    template <typename Stage>
    using through_t = std::size_t (*)(const typename Stage::spec_type&,
                                      catenae::span<typename Stage::bin_type>,
                                      catenae::span<typename Stage::bin_type>,
                                      catenae::span<const typename Stage::value_type>,
                                      catenae::span<typename Stage::value_type>);

    using small = partitioned_fir<float, 1, 1, 128, change::fade>;
    using large = partitioned_fir<float, 2, 2, 1024>;
    using first = partitioned_fir<float, 2, 2, 8, change::fade, take_up::first_frame>;

    [[maybe_unused]] constexpr through_t<small> k_small = through<small>;
#if BACKENDS4_CASE != 2
    [[maybe_unused]] constexpr through_t<large> k_large = through<large>;
    [[maybe_unused]] constexpr through_t<first> k_first = through<first>;
#endif
#if BACKENDS4_CASE == 1
    using wide = partitioned_fir<double, 2, 2, 16384, change::fade>;
    [[maybe_unused]] constexpr through_t<wide> k_wide = through<wide>;
#endif

#else

    // Bins of 8 bytes, 257 a spectrum: 3 (m - 1) + 1 spectra are under 2^32 bytes to m = 696,331.
    using design = sketch4::partitioned_fir_design<float, 1, 1, 128>;

    constexpr std::size_t none = std::numeric_limits<std::size_t>::max();
    static_assert(sizeof(std::size_t) == 4, "a target whose sizes are 32 bits");
    static_assert(design::backing_size_for(std::size_t{696331} * 384)
                  == (std::size_t{696330} * 3 + 1) * 257);
    static_assert(design::backing_size_for(std::size_t{696331} * 384 + 1) == none,
                  "its bytes pass a size");
    static_assert(design::table_size_for({std::size_t{2088991} * 384}) == 2088991u * 257u);
    static_assert(design::table_size_for({std::size_t{2088992} * 384}) == none);
    static_assert(design::silence(std::size_t{696331} * 384).has_value());
    static_assert(design::silence(std::size_t{696331} * 384 + 1).error()
                  == catenae::status::out_of_range);

#endif

} // namespace


int main() {
    return 0;
}
