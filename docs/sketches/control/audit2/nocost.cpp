// The contract reviewer's program, kept as it was run (audit2_checks.py nocost): the same source built against
// the library's headers and against the prototype's (prototype.patch), and the object code compared.
// 3.5, 11: "A chain with no control keeps today's entries ... cost a chain without a control no byte and
// no instruction". The same source built against the library's headers and against the prototype's.
#include <array>
#include "catenae/catenae.h"
using namespace catenae;

using strip_t = chain<gain<float, 2>, biquad<float, 2, 2>, gain<float, 2>>;
using nested_t = chain<gain<float, 2>, blocked_chain<16, biquad<float, 2, 1>, gain<float, 2>>, steady<chain<gain<float, 2>>>>;

extern const std::size_t sizes[6];
const std::size_t sizes[6] = {sizeof(strip_t),  sizeof(state_of<strip_t>),  sizeof(workspace_of<strip_t>),
                              sizeof(nested_t), sizeof(state_of<nested_t>), sizeof(workspace_of<nested_t>)};

std::size_t spans(const strip_t& c, memory_of<strip_t>& m, span<const float> in, span<float> out) noexcept;
std::size_t spans(const strip_t& c, memory_of<strip_t>& m, span<const float> in, span<float> out) noexcept {
    return c.process(m, in, out);
}
void fixed_block(const strip_t& c, memory_of<strip_t>& m, const std::array<float, 128>& in, std::array<float, 128>& out) noexcept;
void fixed_block(const strip_t& c, memory_of<strip_t>& m, const std::array<float, 128>& in, std::array<float, 128>& out) noexcept {
    c.process(m, in, out);
}
std::size_t flushed(const strip_t& c, memory_of<strip_t>& m, span<float> out) noexcept;
std::size_t flushed(const strip_t& c, memory_of<strip_t>& m, span<float> out) noexcept {
    return c.flush(m, out);
}
std::size_t nested(const nested_t& c, memory_of<nested_t>& m, span<const float> in, span<float> out) noexcept;
std::size_t nested(const nested_t& c, memory_of<nested_t>& m, span<const float> in, span<float> out) noexcept {
    return c.process(m, in, out);
}
std::size_t trusted(const nested_t& c, memory_of<nested_t>& m, span<const float> in, span<float> out) noexcept;
std::size_t trusted(const nested_t& c, memory_of<nested_t>& m, span<const float> in, span<float> out) noexcept {
    return c.run(m.state, m.workspace, in, out);
}
