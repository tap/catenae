// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir/fourth): seven forms of the stage, each in a chain and,
// where its ports are alike, in `steady`, against the library's every header, for forms.sh to read
// under the library's warnings and clang-tidy and for the stack a hop takes. Nothing runs it.

#include "catenae/catenae.h"
#include "partitioned_fir_sketch4.h"

using sketch4::change;
using sketch4::partitioned_fir;
using sketch4::take_up;

template <typename Stage>
struct form {
    using design = typename Stage::design_type;
    using bin    = typename Stage::bin_type;
    using value  = typename Stage::value_type;

    static_assert(catenae::is_stage<Stage>::value && catenae::stage_traits<Stage>::has_backing,
                  "a stage that holds a backing");
    static_assert(catenae::holds_view<Stage>::value && catenae::holds_view<design>::value,
                  "both hold a view");
    static_assert(sizeof(Stage) <= 512 && std::is_trivially_copyable<Stage>::value,
                  "a configuration");
    static_assert(std::is_aggregate<typename Stage::state>::value
                      && std::is_trivially_default_constructible<typename Stage::state>::value
                      && std::is_aggregate<typename Stage::workspace>::value,
                  "plain storage");

    static std::size_t run(const typename Stage::spec_type& spec, catenae::span<bin> table,
                           catenae::span<bin> ring, catenae::span<const value> in,
                           catenae::span<value> out) {
        const auto made = Stage::from_spec(spec, table);
        if (!made) {
            return 0;
        }
        static auto                                strip = catenae::chain(*made);
        static catenae::memory_of<decltype(strip)> memory;
        strip.reset(memory.state, catenae::backing<Stage>(ring));
        const auto again = design::from_table(
            sketch4::sized_table_view<bin>::over(table.data(), made->design().table().size()),
            made->design().counts());
        if (again) {
            catenae::apply_design<Stage>(strip, *again);
        }
        std::size_t written = strip.process(memory, in, out);
        if constexpr (Stage::inputs == Stage::outputs) {
            static auto even = catenae::chain(catenae::steady<Stage>(*made));
            static catenae::memory_of<decltype(even)> held;
            even.reset(held.state, catenae::backing<Stage>(ring));
            written += even.process(held, in, out);
        }
        return written + strip.tail_frames() + strip.practical_tail_frames();
    }
};

template struct form<partitioned_fir<float, 1, 1, 128>>;
template struct form<partitioned_fir<float, 2, 2, 480, change::fade>>;
template struct form<partitioned_fir<double, 2, 1, 64, change::fade>>;
template struct form<partitioned_fir<double, 1, 2, 2>>;
template struct form<partitioned_fir<float, 62, 2, 64, change::fade>>;
template struct form<partitioned_fir<float, 1, 1, 128, change::fade, take_up::first_frame>>;
template struct form<partitioned_fir<float, 1, 1, 128, change::step, take_up::first_frame,
                                     sketch4::sum_order::draft>>;
