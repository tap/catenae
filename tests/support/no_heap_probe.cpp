/// @file no_heap_probe.cpp
/// @brief A link-test probe whose objects, with the compiled core and the handler it links, are
/// scanned for an allocator (tests/link/CMakeLists.txt).
//
// Copyright 2026 Timothy Place
//
// A design made at run time by its designer, a chain of three stages, a mailbox carrying the
// design and a buffer processed: the scan (scripts/link_gate.py --allocators) reads what this
// object, the core's archive and the handler's object leave undefined, and refuses malloc,
// calloc, realloc, free, aligned_alloc and every operator new and delete but the placement forms.
// It cites no requirement: none yet states that the library allocates nothing.

#include <array>

#include "catenae/chain.h"
#include "catenae/delay.h"
#include "catenae/gain.h"
#include "catenae/mailbox.h"
#include "catenae/svf.h"

namespace {

    using filter_t = catenae::svf<float, 2>;
    using design_t = filter_t::design_type;

    std::array<float, 64 * 2>  s_in{};
    std::array<float, 64 * 2>  s_out{};
    catenae::mailbox<design_t> s_next;

} // namespace


int main(int argc, char**) {
    const auto spec = catenae::svf_spec<float>{}
                          .with_response(catenae::svf_response::lowpass)
                          .with_frequency(0.01f * static_cast<float>(argc))
                          .with_resonance(0.7f);
    const auto made = design_t::from_spec(spec);
    if (!made) {
        return 1;
    }
    auto strip = catenae::chain(catenae::gain<float, 2>{0.5f, 32}) | catenae::delay<float, 2, 8>{} | filter_t{*made};
    catenae::memory_of<decltype(strip)> memory{};
    strip.reset(memory.state);
    s_next.post(*made);
    s_next.take([&strip](const design_t& posted) noexcept { strip.stage<filter_t>().set_design(posted); });
    strip.process(memory, s_in, s_out);
    return s_out[0] < 1.0f ? 0 : 1;
}
