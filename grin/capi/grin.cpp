// Copyright 2026 Timothy Place
#include "grin.h"

#include <array>

#include "grin/osc.h"
namespace {
    grin::bytes view(grin_bytes_v1 v) noexcept {
        return {v.data, v.size};
    }
    grin_bytes_v1 borrow(grin::bytes b) noexcept {
        return {b.data, b.size};
    }
    uint32_t code(grin::result r) noexcept {
        switch (r.code) {
        case grin::fault::none:
            return GRIN_OK;
        case grin::fault::limit:
            return GRIN_LIMIT;
        case grin::fault::unsupported:
            return GRIN_UNSUPPORTED;
        case grin::fault::no_space:
            return GRIN_SPACE;
        case grin::fault::earlier_child:
        case grin::fault::invalid_storage:
        case grin::fault::malformed:
        case grin::fault::truncated:
            return GRIN_INVALID;
        }
        return GRIN_INVALID;
    }
} // namespace

extern "C" uint32_t grin_encode_v1(grin_bytes_v1 path, const grin_argument_v1* args, size_t count,
                                   unsigned char* destination, size_t capacity, size_t* written) {
    if (!written || (!args && count)) {
        return GRIN_INVALID;
    }
    std::array<grin::argument, 8> input{};
    if (count > input.size()) {
        return GRIN_LIMIT;
    }
    for (size_t i = 0; i < count; ++i) {
        input[i] = {args[i].tag, args[i].bits, view(args[i].data)};
    }
    grin::bytes out{};
    const auto  r = grin::encode({destination, capacity}, view(path), input.data(), count, out);
    if (r) {
        *written = out.size;
    }
    return code(r);
}
extern "C" uint32_t grin_decode_v1(grin_bytes_v1 packet, grin_message_v1* out) {
    if (!out) {
        return GRIN_INVALID;
    }
    grin::message m{};
    const auto    r = grin::decode(view(packet), m);
    if (r) {
        *out = {borrow(m.path), borrow(m.tags), borrow(m.payload)};
    }
    return code(r);
}
extern "C" uint32_t grin_next_v1(grin_message_v1* remaining, grin_argument_v1* out) {
    if (!remaining || !out) {
        return GRIN_INVALID;
    }
    grin::arguments cursor{{view(remaining->path), view(remaining->tags), view(remaining->payload)}};
    grin::argument  a{};
    const auto      r = cursor.next(a);
    if (r) {
        *out               = {a.bits, borrow(a.data), a.tag};
        remaining->tags    = borrow(cursor.remaining.tags);
        remaining->payload = borrow(cursor.remaining.payload);
    }
    return code(r);
}
extern "C" uint32_t grin_validate_v1(grin_bytes_v1 packet) {
    grin::level scratch[4]{};
    return code(grin::validate(view(packet), {scratch, 4}));
}
