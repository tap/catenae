// Copyright 2026 Timothy Place
// Inspect one dynamically supplied gain value. No other code uses the rack.
#include "grin/space.h"

namespace {
#if defined(GRIN_DERIVED)
    constexpr auto control = grin::leaf("gain", "f", grin::operation::parameter, grin::access::write);
    constexpr auto rack    = grin::indexed<GRIN_SLOTS>("channel", 1, control);
    using selected         = grin::writer_for<rack, 0>;
#else
    constexpr grin::byte path[] = "/channel/1/gain";
    using selected              = grin::method<path, float>;
#endif
} // namespace

extern "C" bool probe(grin::storage dest, grin::bytes& out, float value) noexcept;
extern "C" bool probe(grin::storage dest, grin::bytes& out, float value) noexcept {
    return static_cast<bool>(selected::write(dest, out, value));
}
