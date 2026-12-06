/// @file wire.h
/// @brief The wire formats `unpack` reads and `pack` writes, and the compiled loops that move them.
///
/// Byte order and packing exist only at a chain's edges: `unpack` reads a wire format into its
/// native sample format, `pack` writes one back, and inside a chain every sample is native. A wire
/// format is signed two's complement, in either byte order: 16-bit; 24-bit packed in three bytes;
/// 24 bits in a 32-bit word, at its least or its most significant end; or 32-bit. 16-bit is
/// native in `q15`, and 24- and 32-bit in `q31`, 24 bits at its top. A sample is assembled from
/// its bytes, never read as a word, so the host's byte order does not matter. The one direction
/// that rounds is `q31` into 24 bits, which narrows as `convert` narrows (CAT-CONVERT-005). Each
/// format and direction is one loop, explicitly instantiated in `src/wire.cpp`, and a linked
/// image keeps only the ones it calls (`-ffunction-sections`, `--gc-sections`).
///
/// | Contract  |                                                                                              |
/// |-----------|----------------------------------------------------------------------------------------------|
/// | Formats   | 16-bit; 24-bit packed; 24 in a 32-bit word, at either end; 32-bit; each in either byte order |
/// | Native    | 16-bit is `q15`; 24- and 32-bit are `q31`, 24 bits at its top                                |
/// | Unused    | a 24-in-32 word's free byte: ignored when read; the sign's extension or zero when written    |
/// | Narrowing | `q31` to 24 bits once, half up (add 2^7, floor), saturated; every other direction is exact   |
/// | Compiled  | one loop per format and direction, in `src/wire.cpp`; an image keeps only those it calls     |
/// | Host      | any byte order: a sample is assembled from its bytes, never read as a word                   |
///
/// Its requirements, @reqref{CAT-WIRE-001} to @reqref{CAT-WIRE-005}, are in
/// `requirements/wire.sdoc`.
//
// Copyright 2026 Timothy Place

#ifndef CATENAE_WIRE_H
#define CATENAE_WIRE_H

#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "catenae/fwd.h"
#include "catenae/namespace.h"
#include "catenae/sample_format.h"

CATENAE_BEGIN_NAMESPACE


namespace wire {

    /// The order of a sample's bytes on the wire.
    enum class order : std::uint8_t {
        little, ///< least significant byte first
        big,    ///< most significant byte first
    };

    /// Where a sample narrower than its word sits in it.
    enum class justify : std::uint8_t {
        lsb, ///< at the least significant end; the bytes above it are the sign's extension
        msb, ///< at the most significant end; the bytes below it are zero
    };

    /// A wire format: `Bits` of signed two's complement in `Bytes` bytes, in `Order`.
    template <std::size_t Bytes, std::size_t Bits, order Order, justify Justify = justify::lsb>
    struct format {
        static_assert((Bytes == 2 && Bits == 16) || (Bytes == 3 && Bits == 24) || (Bytes == 4 && Bits == 24)
                          || (Bytes == 4 && Bits == 32),
                      "catenae: a wire format is 16-bit, 24-bit packed, 24 bits in 32, or 32-bit (D8)");
        static_assert(Justify == justify::lsb || Bytes * 8 > Bits,
                      "catenae: only a sample narrower than its word is justified");

        static constexpr std::size_t bytes_per_sample = Bytes;   ///< bytes a sample takes
        static constexpr std::size_t bits             = Bits;    ///< bits of the sample
        static constexpr order       byte_order       = Order;   ///< the order of its bytes
        static constexpr justify     justification    = Justify; ///< where a narrow sample sits

        /// The format it unpacks to and packs from.
        using native = std::conditional_t<Bits == 16, q15, q31>;
    };

    using s16le = format<2, 16, order::little>; ///< 16-bit, little-endian
    using s16be = format<2, 16, order::big>;    ///< 16-bit, big-endian

    /// 24-bit in three bytes, little-endian.
    using s24le_packed = format<3, 24, order::little>;

    /// 24-bit in three bytes, big-endian.
    using s24be_packed = format<3, 24, order::big>;

    /// 24 bits at the least significant end of a 32-bit word, little-endian (ALSA's S24_LE).
    using s24le_in32_lsb = format<4, 24, order::little, justify::lsb>;

    /// 24 bits at the least significant end of a 32-bit word, big-endian.
    using s24be_in32_lsb = format<4, 24, order::big, justify::lsb>;

    /// 24 bits at the most significant end of a 32-bit word, little-endian.
    using s24le_in32_msb = format<4, 24, order::little, justify::msb>;

    /// 24 bits at the most significant end of a 32-bit word, big-endian.
    using s24be_in32_msb = format<4, 24, order::big, justify::msb>;
    using s32le          = format<4, 32, order::little>; ///< 32-bit, little-endian
    using s32be          = format<4, 32, order::big>;    ///< 32-bit, big-endian

    /// Whether a type is a wire format.
    template <typename T>
    struct is_format : std::false_type {};

    template <std::size_t Bytes, std::size_t Bits, order Order, justify Justify>
    struct is_format<format<Bytes, Bits, Order, Justify>> : std::true_type {};

} // namespace wire


namespace detail {

    /// The native value of a wire format's samples, as raw storage.
    template <typename Format>
    using wire_native_t = storage_t<typename Format::native>;

    /// `count` samples read from the wire into their native format. Compiled: one
    /// definition per format, in src/wire.cpp.
    template <typename Format>
    void wire_unpack(const std::byte* in, wire_native_t<Format>* out, std::size_t count) noexcept;

    /// `count` native samples written to the wire.
    template <typename Format>
    void wire_pack(const wire_native_t<Format>* in, std::byte* out, std::size_t count) noexcept;

    // The formats compiled in src/wire.cpp; nothing else is.
    extern template void wire_unpack<wire::s16le>(const std::byte*, std::int16_t*, std::size_t) noexcept;
    extern template void wire_unpack<wire::s16be>(const std::byte*, std::int16_t*, std::size_t) noexcept;
    extern template void wire_unpack<wire::s24le_packed>(const std::byte*, std::int32_t*, std::size_t) noexcept;
    extern template void wire_unpack<wire::s24be_packed>(const std::byte*, std::int32_t*, std::size_t) noexcept;
    extern template void wire_unpack<wire::s24le_in32_lsb>(const std::byte*, std::int32_t*, std::size_t) noexcept;
    extern template void wire_unpack<wire::s24be_in32_lsb>(const std::byte*, std::int32_t*, std::size_t) noexcept;
    extern template void wire_unpack<wire::s24le_in32_msb>(const std::byte*, std::int32_t*, std::size_t) noexcept;
    extern template void wire_unpack<wire::s24be_in32_msb>(const std::byte*, std::int32_t*, std::size_t) noexcept;
    extern template void wire_unpack<wire::s32le>(const std::byte*, std::int32_t*, std::size_t) noexcept;
    extern template void wire_unpack<wire::s32be>(const std::byte*, std::int32_t*, std::size_t) noexcept;
    extern template void wire_pack<wire::s16le>(const std::int16_t*, std::byte*, std::size_t) noexcept;
    extern template void wire_pack<wire::s16be>(const std::int16_t*, std::byte*, std::size_t) noexcept;
    extern template void wire_pack<wire::s24le_packed>(const std::int32_t*, std::byte*, std::size_t) noexcept;
    extern template void wire_pack<wire::s24be_packed>(const std::int32_t*, std::byte*, std::size_t) noexcept;
    extern template void wire_pack<wire::s24le_in32_lsb>(const std::int32_t*, std::byte*, std::size_t) noexcept;
    extern template void wire_pack<wire::s24be_in32_lsb>(const std::int32_t*, std::byte*, std::size_t) noexcept;
    extern template void wire_pack<wire::s24le_in32_msb>(const std::int32_t*, std::byte*, std::size_t) noexcept;
    extern template void wire_pack<wire::s24be_in32_msb>(const std::int32_t*, std::byte*, std::size_t) noexcept;
    extern template void wire_pack<wire::s32le>(const std::int32_t*, std::byte*, std::size_t) noexcept;
    extern template void wire_pack<wire::s32be>(const std::int32_t*, std::byte*, std::size_t) noexcept;

} // namespace detail


CATENAE_END_NAMESPACE

#endif // CATENAE_WIRE_H
