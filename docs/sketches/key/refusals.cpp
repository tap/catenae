// Throwaway (docs/sketches/key): what the prototype prints for each mistake with a key. Each
// CASE is a program no compiler accepts; refusals.sh compiles each and prints the first
// assertion's message, or the first error where no assertion fails.
//
// Copyright 2026 Timothy Place

#include <array>

#include "catenae/agc.h"
#include "catenae/delay.h"
#include "catenae/gain.h"
#include "catenae/oversample.h"
#include "catenae/parallel.h"
#include "catenae/planar_section.h"
#include "catenae_fixtures/stages.h"
#include "key_sketch.h"

using namespace catenae;

namespace {

using K1 = sketch::compressor<float, 2, sketch::detect::key<1>>;
using M1 = sketch::compressor<float, 1, sketch::detect::key<1>>;

/// A stage whose list is written by hand, to show what the traits refuse.
template <typename List>
struct listed : one_to_one_immediate {
    using input_port                    = port<float, 1>;
    using output_port                   = port<float, 1>;
    using controls                      = List;
    static constexpr bool is_in_place   = true;
    static constexpr bool rests_at_zero = true;
    struct state {
        int unused;
    };
    using workspace = no_workspace;
    template <typename A, typename... C>
    std::size_t run(state&, workspace&, span<const float> in, span<float>, A, C...) const noexcept {
        return in.size();
    }
    std::size_t run_held(state&, workspace&, span<const float> in, span<float>) const noexcept {
        return in.size();
    }
};

struct other;

} // namespace

namespace catenae {
template <typename L>
struct is_stage<listed<L>> : std::true_type {};
} // namespace catenae

int main() {
    const auto        cd = compressor_design<float>::make(compressor_spec{-30.0, 4.0, 6.0, 48.0, 4800.0, 3.0}).value();
    std::array<float, 128> in{};
    std::array<float, 128> out{};
    std::array<float, 64>  mono{};
    std::array<double, 64> wrong{};
#if CASE == 1 // a keyed stage's chain called without its key
    const auto c = chain(gain<float, 2>(1.0f, 0u)) | K1(cd);
    memory_of<decltype(c)> m{};
    static_cast<void>(c.process(m, in, out));
#elif CASE == 2 // a key for a chain that takes none
    const auto c = chain(gain<float, 2>(1.0f, 0u));
    memory_of<decltype(c)> m{};
    static_cast<void>(c.process(m, in, out, key<gain<float, 2>>(mono)));
#elif CASE == 3 // a key given twice
    const auto c = chain(K1(cd));
    memory_of<decltype(c)> m{};
    static_cast<void>(c.process(m, in, out, key<K1>(mono), key<K1>(mono)));
#elif CASE == 4 // a key's values of another type
    const auto c = chain(K1(cd));
    memory_of<decltype(c)> m{};
    static_cast<void>(c.process(m, in, out, key<K1>(wrong)));
#elif CASE == 5 // a key naming no stage of the chain
    const auto c = chain(K1(cd));
    memory_of<decltype(c)> m{};
    static_cast<void>(c.process(m, in, out, key<other>(mono)));
#elif CASE == 6 // a fixed block whose key's length is not the block's frames times its channels
    const auto c = chain(K1(cd));
    memory_of<decltype(c)> m{};
    static_cast<void>(c.process(m, in, out, key<K1>(in)));
#elif CASE == 7 // a keyed stage in parallel
    const auto p = parallel(K1(cd), gain<float, 2>(1.0f, 0u));
    static_cast<void>(p);
#elif CASE == 8 // a keyed stage behind a block stage
    const auto c = chain(catenae_fixtures::block_stage<2, 16>{}) | K1(cd);
    static_cast<void>(c);
#elif CASE == 9 // a keyed stage in a planar section
    const auto p = planar_section<2, M1>(M1(cd));
    static_cast<void>(p);
#elif CASE == 10 // a stage declaring two keys
    using L = listed<control_list<key_port<float, 1>, key_port<float, 2>>>;
    static_cast<void>(stage_traits<L>::has_key);
#elif CASE == 11 // a stage whose key is not the first of its list
    using L = listed<control_list<control_port<float, unit::level>, key_port<float, 1>>>;
    static_cast<void>(stage_traits<L>::has_key);
#elif CASE == 12 // a key in another format than its stage's
    using L = listed<control_list<key_port<double, 1>>>;
    static_cast<void>(stage_traits<L>::has_key);
#elif CASE == 13 // a keyed stage as agc's weighting
    using W = sketch::compressor<float, 2, sketch::detect::key<1>>;
    const auto a = agc<float, 2, W>(agc_design<float, 2>::make(agc_spec{}).value(), W(cd));
    static_cast<void>(a);
#endif
    static_cast<void>(cd);
    static_cast<void>(in);
    static_cast<void>(out);
    static_cast<void>(mono);
    static_cast<void>(wrong);
    return 0;
}
