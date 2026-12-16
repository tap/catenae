// Throwaway (docs/sketches/caller_storage): what the contract's patch prints for each mistake
// with a backing. Each CASE is a program no compiler should accept; refusals.sh compiles each and
// prints every assertion's message, or the first error where no assertion fails.
//
// Copyright 2026 Timothy Place

#include <array>
#include <vector>

#include "catenae/agc.h"
#include "catenae/compressor.h"
#include "catenae/emit.h"
#include "catenae/fed_by.h"
#include "catenae/feeding.h"
#include "catenae/gain.h"
#include "catenae/handoff.h"
#include "catenae/named.h"
#include "catenae/oversample.h"
#include "catenae/planar_section.h"
#include "delay_line_sketch.h"

using namespace catenae;
using sketch::delay_line;
using sketch::delay_read;

namespace {

using H2 = delay_line<float, 2, delay_read::hermite>;
using H1 = delay_line<float, 1, delay_read::hermite>;

/// A stage with a backing written wrongly in one way each (`Mistake`), to show the traits' refusals.
template <int Mistake>
struct backed : one_to_one_immediate {
    using input_port                  = port<float, 1>;
    using output_port                 = port<float, 1>;
    using backing_value               = float;
    static constexpr bool is_in_place = true;
    struct state {
        float* line;
    };
    using workspace = no_workspace;
    std::size_t run(state&, workspace&, span<const float> in, span<float>) const noexcept {
        return in.size();
    }
    void reset(state& st, span<float> b) const noexcept {
        st.line = b.data();
    }
    std::size_t backing_size() const noexcept {
        return 8;
    }
};

const auto k_design = sketch::delay_line_design<float, delay_read::hermite>::from_spec({480, 0.37f, 1000, 64}).value();

struct slap {};

/// A generator that declares a backing, which no generator may.
struct backed_generator {
    using output_port   = port<float, 1>;
    using backing_value = float;
    struct state {
        float* line;
    };
    void generate(state&, output_port::output_view) const noexcept {
    }
    void reset(state& st, span<float> b) const noexcept {
        st.line = b.data();
    }
    std::size_t backing_size() const noexcept {
        return 8;
    }
};

#if CASE == 12
template <>
struct backed<12> : one_to_one_immediate {
    using input_port                  = port<float, 1>;
    using output_port                 = port<float, 1>;
    using backing_value               = float;
    static constexpr bool is_in_place = true;
    struct state {
        float* line;
    };
    using workspace = no_workspace;
    std::size_t run(state&, workspace&, span<const float> in, span<float>) const noexcept {
        return in.size();
    }
    void reset(state& st, span<float> b) const noexcept {
        st.line = b.data();
    }
    void reset(state& st) const noexcept {
        st.line = nullptr;
    }
    std::size_t backing_size() const noexcept {
        return 8;
    }
};
#elif CASE == 13
template <>
struct backed<13> : one_to_one_immediate {
    using input_port                  = port<float, 1>;
    using output_port                 = port<float, 1>;
    using backing_value               = float;
    static constexpr bool is_in_place = true;
    struct state {
        float* line;
    };
    using workspace = no_workspace;
    std::size_t run(state&, workspace&, span<const float> in, span<float>) const noexcept {
        return in.size();
    }
    void reset(state& st, span<float> b) const noexcept {
        st.line = b.data();
    }
};
#elif CASE == 14
template <>
struct backed<14> : one_to_one_immediate {
    using input_port                    = port<float, 1>;
    using output_port                   = port<float, 1>;
    using backing_value                 = float;
    static constexpr bool is_in_place   = true;
    static constexpr bool rests_at_zero = true;
    struct state {
        float* line;
    };
    using workspace = no_workspace;
    std::size_t run(state&, workspace&, span<const float> in, span<float>) const noexcept {
        return in.size();
    }
    void reset(state& st, span<float> b) const noexcept {
        st.line = b.data();
    }
    std::size_t backing_size() const noexcept {
        return 8;
    }
};
#elif CASE == 16
template <>
struct backed<16> : one_to_one_immediate {
    using input_port                  = port<float, 1>;
    using output_port                 = port<float, 1>;
    using backing_value               = float;
    static constexpr bool is_in_place = true;
    struct state {
        float* line;
    };
    using workspace = no_workspace;
    std::size_t run(state&, workspace&, span<const float> in, span<float>) const noexcept {
        return in.size();
    }
    void reset(state& st, span<double> b) const noexcept {
        st.line = nullptr;
        static_cast<void>(b);
    }
    std::size_t backing_size() const noexcept {
        return 8;
    }
};
#endif

} // namespace

namespace catenae {

    template <int Mistake>
    struct is_stage<backed<Mistake>> : std::true_type {};

    template <>
    struct is_generator<backed_generator> : std::true_type {};

} // namespace catenae

int main() {
    std::vector<float> line(H2(k_design).backing_size());
    const auto         c = gain<float, 2>(1.0f, 0) | H2(k_design);
    memory_of<decltype(c)> m{};
#if CASE == 1 // a chain that takes no backing, given one
    const auto             g = chain(gain<float, 2>(1.0f, 0));
    memory_of<decltype(g)> n{};
    g.reset(n.state, backing<H2>(line));
#elif CASE == 2 // a bare span, with no stage
    c.reset(m.state, span<float>(line));
#elif CASE == 3 // a const container
    const std::vector<float>& fixed = line;
    c.reset(m.state, backing<H2>(fixed));
#elif CASE == 4 // a temporary container
    c.reset(m.state, backing<H2>(std::vector<float>(line.size())));
#elif CASE == 5 // a backing naming a stage that takes none
    c.reset(m.state, backing<gain<float, 2>>(line));
#elif CASE == 6 // a backing naming a stage the chain has two of
    const auto             two = H2(k_design) | H2(k_design);
    memory_of<decltype(two)> n{};
    two.reset(n.state, backing<H2>(line), backing<H2>(line));
#elif CASE == 7 // a backing given twice
    c.reset(m.state, backing<H2>(line), backing<H2>(line));
#elif CASE == 8 // a backing missing: the reset of a chain with none
    c.reset(m.state);
#elif CASE == 9 // a backing of another value type
    std::vector<double> wide(line.size());
    c.reset(m.state, backing<H2>(wide));
#elif CASE == 10 // planar_section over a stage with a backing
    const auto p = planar_section<2, H1>(chain(H1(k_design)));
    static_cast<void>(p);
#elif CASE == 11 // oversample over a stage with a backing
    const auto o = oversample<2, H2>(H2(k_design));
    static_cast<void>(o);
#elif CASE == 12 // a stage with a backing that also writes reset(state&)
    const auto b = chain(backed<12>{});
    static_cast<void>(b);
#elif CASE == 13 // a stage with a backing and no backing_size()
    const auto b = chain(backed<13>{});
    static_cast<void>(b);
#elif CASE == 14 // a stage with a backing that declares rests_at_zero
    const auto b = chain(backed<14>{});
    static_cast<void>(b);
#elif CASE == 15 // a stage with a backing reset by the traits without it
    H2::state st{};
    stage_traits<H2>::reset(H2(k_design), st);
#elif CASE == 16 // a stage whose reset takes a span of another type than its backing_value
    const auto b = chain(backed<16>{});
    static_cast<void>(b);
#elif CASE == 17 // a backing that is no container: one value
    float one = 0.0f;
    c.reset(m.state, backing<H2>(one));
#elif CASE == 18 // a backing that is no container: a pointer
    c.reset(m.state, backing<H2>(line.data()));
#elif CASE == 19 // agc's weighting with a backing
    using leveler = agc<float, 1, H1>;
    static_assert(sizeof(leveler) > 0);
#elif CASE == 20 // a detector's filter with a backing
    using ducked = compressor<float, 1, detect::input<H1>>;
    static_assert(sizeof(ducked) > 0);
#elif CASE == 21 // feeding a chain with a backing
    const auto one_line = chain(H2(k_design));
    auto       f = &feeding<handoff<float, 2, 1024, 320, 64>, decltype(one_line)>;
    static_cast<void>(f);
#elif CASE == 22 // fed_by a chain with a backing
    fed_by_memory<decltype(chain(H1(k_design)))> fm{};
    static_cast<void>(fm);
#elif CASE == 23 // a generator with a backing, in emit
    const auto e = chain(emit<1, backed_generator>(backed_generator{}));
    static_cast<void>(e);
#elif CASE == 24 // the trusted reset with a backing missing
    c.reset_backings(m.state);
#endif
    return 0;
}
