// Copyright 2026 Timothy Place
// What a designer links: an image that makes one design at run time and prints nothing, for the link-stage gate
// (scripts/link_gate.py IMAGE refuses a software-double or a double maths routine).
//   CUT_FAMILY  0 butterworth_design<CUT_S, 8>, 1 svf_design<CUT_S, 4>, the order in the spec
//   CUT_S       float, catenae::q31 or catenae::q15
//   CUT_TODAY   defined over the unpatched tree: the spec has no order, and the designs are the types' own
#include <cstddef>
#include <cstdint>

#include "catenae/biquad_design.h"
#include "catenae/svf_design.h"

namespace {

    volatile std::uint32_t s_order = 3;
    volatile std::uint32_t s_corner = 2048; ///< in 2^-16 of a cycle per sample

    template <typename D>
    std::uint32_t word_of(const D& design) noexcept {
        std::uint32_t      sum = 0;
        const unsigned char* p = reinterpret_cast<const unsigned char*>(&design);
        for (std::size_t i = 0; i < sizeof(D); ++i) {
            sum = sum * 31u + p[i];
        }
        return sum;
    }

} // namespace

int main() {
    using S = CUT_S;
    const std::uint32_t order = s_order;
    static_cast<void>(order);
#if CUT_FAMILY == 0
    // The spec's corner is a double by the library's own type: it is made here from an integer by a power of two.
    const auto design = catenae::butterworth_design<S, 8>::from_spec(
        catenae::butterworth_spec{}.with_cutoff(static_cast<double>(s_corner) / 65536.0)
#ifndef CUT_TODAY
            .with_order(order)
#endif
    );
#else
    using number = decltype(catenae::svf_spec<S>{}.frequency);
    const auto design = catenae::svf_design<S, 4>::from_spec(catenae::svf_spec<S>{}
                                                                  .with_response(catenae::svf_response::highpass)
                                                                  .with_frequency(static_cast<number>(s_corner) / number(65536))
#ifndef CUT_TODAY
                                                                  .with_order(order)
#endif
    );
#endif
    return design ? static_cast<int>(word_of(*design) & 0x7fu) : 0;
}
