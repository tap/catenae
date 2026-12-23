// Copyright 2026 Timothy Place
#include "grin/framing.h"

#include "harness.h"

namespace {
    using namespace trial;
    // Compare every completed packet and discard boundary, including the trailing partial frame.
    void segment(framing mode, bytes input, std::size_t cap) {
        byte   left[maximum]{}, right[maximum]{};
        framer a{}, b{};
        a.mode = b.mode = mode;
        a.buffer        = {left, cap};
        b.buffer        = {right, cap};
        for (std::size_t i = 0; i < input.size;) {
            const auto step_a = a.advance({input.data + i, input.size - i});
            check(step_a.consumed && step_a.consumed <= input.size - i);
            step step_b{};
            for (std::size_t k = 0; k < step_a.consumed; ++k) {
                step_b = b.advance({input.data + i, 1});
                check(step_b.consumed == 1);
                if (k + 1 < step_a.consumed) {
                    check(step_b.state == progress::more);
                }
                ++i;
            }
            check(step_a.state == step_b.state && same(step_a.packet, step_b.packet));
            check(a.used == b.used && a.used <= cap && a.expected == b.expected && a.escape == b.escape
                  && a.dropping == b.dropping);
            if (step_a.state == progress::closed) {
                check(!a.advance(input).consumed);
                break;
            }
        }
    }
    void roundtrip(framing mode, bytes input) {
        byte       encoded[2 * maximum + 2]{}, scratch[maximum]{};
        bytes      wire{};
        const auto r = frame(mode, input, {encoded, sizeof encoded}, wire);
        if (!input.size || input.size % 4) {
            check(!r);
            return;
        }
        check(static_cast<bool>(r));
        framer f{};
        f.mode            = mode;
        f.buffer          = {scratch, sizeof scratch};
        const auto result = f.advance(wire);
        check(result.state == progress::packet && result.consumed == wire.size && same(result.packet, input));
    }
} // namespace
extern "C" int grin_fuzz_input(const std::uint8_t* data, std::size_t n) {
    using namespace trial;
    if (n > maximum) {
        return 0;
    }
    const bytes input{data, n};
    const auto  cap = n ? 1U + data[n - 1] : 1U;
    segment(framing::length, input, cap);
    segment(framing::slip, input, cap);
    roundtrip(framing::length, input);
    roundtrip(framing::slip, input);
    roundtrip(framing::datagram, input);
    return 0;
}
