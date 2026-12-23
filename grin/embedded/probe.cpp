// Copyright 2026 Timothy Place
// No target startup. The harness calls probe directly with an unaligned pointer.
#include "links.h"
#if defined(GRIN_PREPARED) || defined(GRIN_CURSOR)
#include "grin/prepared.h"
namespace {
    constexpr grin::byte gain_path[] = "/gain";
}
#endif

extern "C" bool probe(grin::byte* data, std::size_t n, grin::word value) noexcept;
extern "C" bool probe(grin::byte* data, std::size_t n, grin::word value) noexcept {
    using namespace grin;
#if defined(GRIN_DIRECT)
    if (!data || n < 16) {
        return false;
    }
    constexpr byte prefix[12] = {'/', 'g', 'a', 'i', 'n', 0, 0, 0, ',', 'f', 0, 0};
    for (std::size_t i = 0; i < sizeof prefix; ++i) {
        data[i] = prefix[i];
    }
    for (unsigned i = 0; i < 4; ++i) {
        data[i + 12] = static_cast<byte>(value >> (24U - i * 8U));
    }
    return true;
#elif defined(GRIN_CURSOR)
    using plan = prepared<gain_path, 'f'>;
    if (!data || n < plan::size) {
        return false;
    }
    for (std::size_t i = 0; i < sizeof(plan::prefix.data); ++i) {
        data[i] = plan::prefix.data[i];
    }
    writer payload{{data, n}, sizeof(plan::prefix.data)};
    return static_cast<bool>(payload.write_words<1>(&value));
#elif defined(GRIN_PREPARED)
    bytes out{};
    return prepared<gain_path, 'f'>::write({data, n}, value, out) && out.size == 16;
#elif defined(GRIN_PACKET)
    constexpr byte path[] = "/gain";
    const argument gain{'f', value, {}};
    bytes          out{};
    return encode({data, n}, {path, 5}, &gain, 1, out) && out.size == 16;
#elif defined(GRIN_BUNDLE)
    (void)value;
    level stack[2]{};
    return static_cast<bool>(validate({data, n}, {stack, 2}));
#elif defined(GRIN_SPI)
    return embedded::spi({value, 1}, 1, {data, n}).part.state == progress::packet;
#else
    using namespace grin::embedded;
    const binding link{value, 1};
    byte          scratch[16]{};
    stream        input{link, framing::slip, {scratch, 16}};
    const auto    result = input.advance(link, 1, {data, n}, 36);
    return result.part.state == progress::packet && result.part.packet.size == 16;
#endif
}
