// Copyright 2026 Timothy Place
#include "grin/framing.h"

#include "grin/interface.h"
#define CHECK(test)                                                                                                    \
    do {                                                                                                               \
        if (!(test)) {                                                                                                 \
            return 1;                                                                                                  \
        }                                                                                                              \
    } while (false)
int main() {
    using namespace grin;
    constexpr byte values[] = {0, 192, 219, 1, 192, 2, 3, 219};
    const bytes    payload{values, 8};
    byte           encoded[40]{};
    byte           receive[8]{};
    for (auto mode : {framing::length, framing::slip}) {
        bytes b{};
        CHECK(frame(mode, payload, {encoded, 20}, b));
        const auto n = b.size;
        CHECK(frame(mode, payload, {encoded + n, 20}, b));
        for (std::size_t split = 0; split < n; ++split) {
            framer state{};
            state.mode   = mode;
            state.buffer = {receive, 8};
            auto a       = state.advance({encoded, split});
            CHECK(a.state == progress::more && a.consumed == split);
            a = state.advance({encoded + split, 2U * n - split});
            CHECK(a.state == progress::packet && a.consumed == n - split && equal(a.packet, payload));
            a = state.advance({encoded + n, n});
            CHECK(a.state == progress::packet && a.consumed == n && equal(a.packet, payload));
        }
        byte short_output[20]{};
        CHECK(frame(mode, payload, {short_output, n - 1U}, b).code == fault::no_space);
        CHECK(short_output[0] == 0 && short_output[4] == 0);
    }
    framer state{};
    state.mode           = framing::slip;
    state.buffer         = {receive, 8};
    constexpr byte bad[] = {1, 219, 55, 192, 1, 2, 3, 4, 192};
    CHECK(state.advance({bad, 9}).state == progress::discard);
    CHECK(state.advance({bad + 4, 5}).state == progress::packet);
    state.mode = framing::length;
    CHECK(state.advance({bad, 4}).state == progress::closed);
    CHECK(state.advance(payload).consumed == 0);
    transmission send{};
    CHECK(send.start(payload) && send.consume(0) && !send.start(payload));
    CHECK(send.consume(3) && send.pending.data == values + 3 && !send.consume(6));
    CHECK(send.consume(5) && !send.pending.size && send.start(payload));
    send.abort();
    CHECK(!send.pending.size);
    return 0;
}
