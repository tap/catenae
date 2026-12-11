// Throwaway (docs/sketches/key): what the prototype prints for each mistake with a key. Each
// CASE is a program no compiler accepts; refusals.sh compiles each and prints every assertion's
// message, or the first error where no assertion fails.
//
// Copyright 2026 Timothy Place

#include <array>

#include "catenae/agc.h"
#include "catenae/delay.h"
#include "catenae/fed_by.h"
#include "catenae/feeding.h"
#include "catenae/gain.h"
#include "catenae/generator_traits.h"
#include "catenae/handoff.h"
#include "catenae/oversample.h"
#include "catenae/parallel.h"
#include "catenae/planar_section.h"
#include "catenae/stft.h"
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

/// A frame-synchronous stage of any ports, for a filter's refusals and a spectral key.
template <typename In, typename Out, bool InPlace>
struct ported : one_to_one_immediate {
    using input_port                    = In;
    using output_port                   = Out;
    static constexpr bool is_in_place   = InPlace;
    static constexpr bool rests_at_zero = true;
    struct state {
        int unused;
    };
    using workspace = no_workspace;
    template <typename I, typename O>
    std::size_t run(state&, workspace&, I in, O) const noexcept {
        return in.size();
    }
};

/// A keyed stage over a spectrum, its run taking the key after out.
struct spectral_keyed : one_to_one_immediate {
    using input_port                    = spectrum<float, 1, 257>;
    using output_port                   = spectrum<float, 1, 257>;
    using controls                      = control_list<key_port<float, 1>>;
    static constexpr bool is_in_place   = true;
    static constexpr bool rests_at_zero = true;
    struct state {
        int unused;
    };
    using workspace = no_workspace;
    template <typename I, typename O, typename K>
    std::size_t run(state&, workspace&, I in, O, K) const noexcept {
        return in.size();
    }
    template <typename I, typename O>
    std::size_t run_held(state&, workspace&, I in, O) const noexcept {
        return in.size();
    }
};

/// A generator that declares a key among its ports.
struct keyed_generator {
    using output_port = port<float, 1>;
    using controls    = control_list<key_port<float, 1>>;
    struct state {
        float level;
    };
    void reset(state& st) const noexcept {
        st.level = 0.0f;
    }
    void generate(state&, span<float> out, span<const float> key) const noexcept {
        for (std::size_t i = 0; i < out.size(); ++i) {
            out[i] = key[i];
        }
    }
    void generate_held(state&, span<float> out) const noexcept {
        for (float& v : out) {
            v = 0.0f;
        }
    }
};

struct other;

} // namespace

namespace catenae {
template <typename L>
struct is_stage<listed<L>> : std::true_type {};
template <typename In, typename Out, bool P>
struct is_stage<ported<In, Out, P>> : std::true_type {};
template <>
struct is_stage<spectral_keyed> : std::true_type {};
template <>
struct is_generator<keyed_generator> : std::true_type {};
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
#elif CASE == 14 // a keyed chain feeding a junction
    using link_t  = handoff<float, 2, 1024, 256, 64>;
    const auto c  = chain(K1(cd));
    static_cast<void>(sizeof(feeding_state<decltype(c)>));
    link_t::state                      ls{};
    feeding_state<decltype(c)>         fs{};
    feeding_workspace<decltype(c)>     fw{};
    static_cast<void>(feeding(link_t{}, ls, c, fs, fw, span<const float>(in)));
#elif CASE == 15 // a keyed chain on a pull side
    const auto c = chain(K1(cd));
    static_cast<void>(sizeof(fed_by_state<decltype(c)>));
#elif CASE == 16 // a keyed stage inside oversample
    const auto o = oversample<2, M1>{M1(cd)};
    static_cast<void>(o);
#elif CASE == 17 // a keyed stage between an STFT and its inverse
    const auto c =
        stft<float, 512, 128, 1>{window::hann} | spectral_keyed{} | istft<float, 512, 128, 1>{window::hann};
    static_cast<void>(c);
#elif CASE == 18 // a generator that declares a key
    static_cast<void>(generator_traits<keyed_generator>::opted_in);
#elif CASE == 19 // a detector's filter that takes a key itself
    using C = sketch::compressor<float, 2, sketch::detect::input<K1>>;
    static_cast<void>(sizeof(stage_traits<C>::workspace));
#elif CASE == 20 // a detector's block of no frames
    using P = ported<port<float, 2>, port<float, 2>, true>;
    using C = sketch::compressor<float, 2, sketch::detect::input<P>, 0>;
    static_cast<void>(sizeof(stage_traits<C>::workspace));
#elif CASE == 21 // a q15 detector's filter that is not in place
    using P = ported<port<q4_27, 2>, port<q4_27, 2>, false>;
    using C = sketch::compressor<q15, 2, sketch::detect::input<P>>;
    static_cast<void>(sizeof(stage_traits<C>::workspace));
#elif CASE == 22 // a detector's filter whose output is another port
    using P = ported<port<float, 2>, port<double, 2>, false>;
    using C = sketch::compressor<float, 2, sketch::detect::input<P>>;
    static_cast<void>(sizeof(stage_traits<C>::workspace));
#elif CASE == 23 // a key by a type two stages of the chain share
    const auto c = chain(K1(cd)) | K1(cd);
    memory_of<decltype(c)> m{};
    static_cast<void>(c.process(m, in, out, key<K1>(mono), key<K1>(mono)));
#elif CASE == 24 // a key's values given bare, not through key<Stage>(values)
    const auto c = chain(K1(cd));
    memory_of<decltype(c)> m{};
    static_cast<void>(c.process(m, in, out, span<const float>(mono)));
#endif
    static_cast<void>(cd);
    static_cast<void>(in);
    static_cast<void>(out);
    static_cast<void>(mono);
    static_cast<void>(wrong);
    return 0;
}
