/// @file refusals.cpp
/// The audit's check of 3.1's refusals against an amended copy of the headers: a generator with
/// one control and one defect, by -DCASE=. 0 has no defect and compiles. Throwaway.
///
///   1  its `controls` is not a list
///   2  its `controls` lists a plain port
///   3  a `generate` of two arguments, not noexcept, beside the list
///   4  a `generate` of two arguments, noexcept, beside the list
///   5  no `generate_held`
//
// Copyright 2026 Timothy Place

#include <cstdint>

#include "catenae/generator_traits.h"
#include "catenae/port.h"
#include "catenae/span.h"
#include "catenae/unit.h"

class source {
  public:
    using output_port = catenae::port<float, 1>;
#if CASE == 1
    using controls = int;
#elif CASE == 2
    using controls = catenae::control_list<catenae::port<float, 1>>;
#else
    using controls = catenae::control_list<catenae::control_port<float, catenae::unit::level>>;
#endif
    static constexpr bool rests_at_zero = true;

    struct state {
        std::uint32_t frames;
    };

    void generate(state& st, catenae::span<float> out, catenae::span<const float> level) const noexcept {
        for (std::size_t n = 0; n < out.size(); ++n) {
            out[n] = level[n] * static_cast<float>(st.frames++ % 8u);
        }
    }

#if CASE != 5
    void generate_held(state& st, catenae::span<float> out) const noexcept {
        for (float& v : out) {
            v = static_cast<float>(st.frames++ % 8u);
        }
    }
#endif

#if CASE == 3
    void generate(state& st, catenae::span<float> out) const {
        st.frames += static_cast<std::uint32_t>(out.size());
    }
#elif CASE == 4
    void generate(state& st, catenae::span<float> out) const noexcept {
        st.frames += static_cast<std::uint32_t>(out.size());
    }
#endif
};

static_assert(!catenae::generator_traits<source>::opted_in, "the traits are instantiated");

int main() {
    return 0;
}
