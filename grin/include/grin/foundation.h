// Copyright 2026 Timothy Place
#ifndef GRIN_FOUNDATION_H
#define GRIN_FOUNDATION_H

#include <climits>
#include <cstddef>
#include <cstdint>
#include <type_traits>

#ifndef GRIN_AUDIT
#define GRIN_AUDIT 0
#endif
#if GRIN_AUDIT != 0 && GRIN_AUDIT != 1
#error "GRIN_AUDIT must be 0 or 1"
#endif

namespace grin {
#if GRIN_AUDIT
    inline namespace audit {
#else
    inline namespace boundary {
#endif

        using byte = unsigned char;
        using word = std::uint32_t; // Raw wire bits, including binary32 payloads.
        static_assert(CHAR_BIT == 8 && sizeof(word) == 4, "GRIN needs octets and 32-bit words");

        static_assert(sizeof(std::size_t) >= 4, "GRIN needs at least 32-bit extents");

        enum class status : byte { ok, invalid_storage, truncated, no_space };

        struct diagnostic {
            status             code;
            std::size_t        offset; // Start of the operation, in bytes from the supplied base.
            constexpr explicit operator bool() const noexcept {
                return code == status::ok;
            }
        };

        struct bytes {
            const byte* data;
            std::size_t size;
        };

        struct storage {
            byte*       data;
            std::size_t size;
        };

        // Non-owning descriptors. Storage remains live and stable until the last use.
        // A value-initialized cursor is ready on an empty extent.
        struct reader {
            bytes                    source;
            std::size_t              position;
            [[nodiscard]] diagnostic read(word& out) noexcept;
            template <std::size_t N>
            [[nodiscard]] diagnostic read_words(word* out) noexcept {
                static_assert(N > 0 && N <= 0x1fffffffU);
                const auto start = position;
                if (!out || start > source.size || (!source.data && source.size)) {
                    return {status::invalid_storage, start};
                }
                if (source.size - start < 4U * N) {
                    return {status::truncated, start};
                }
                for (std::size_t i = 0; i < N; ++i) {
                    const auto* p = source.data + start + 4U * i;
                    out[i]        = (word{p[0]} << 24U) | (word{p[1]} << 16U) | (word{p[2]} << 8U) | word{p[3]};
                }
                position += 4U * N;
                return {status::ok, start};
            }
        };

        struct writer {
            storage                  destination;
            std::size_t              position;
            [[nodiscard]] diagnostic write(word value) noexcept;
            template <std::size_t N>
            [[nodiscard]] diagnostic write_words(const word* in) noexcept {
                static_assert(N > 0 && N <= 0x1fffffffU);
                const auto start = position;
                if (!in || start > destination.size || (!destination.data && destination.size)) {
                    return {status::invalid_storage, start};
                }
                if (destination.size - start < 4U * N) {
                    return {status::no_space, start};
                }
                for (std::size_t i = 0; i < N; ++i) {
                    auto* p = destination.data + start + 4U * i;
                    p[0]    = static_cast<byte>(in[i] >> 24U);
                    p[1]    = static_cast<byte>(in[i] >> 16U);
                    p[2]    = static_cast<byte>(in[i] >> 8U);
                    p[3]    = static_cast<byte>(in[i]);
                }
                position += 4U * N;
                return {status::ok, start};
            }
            [[nodiscard]] diagnostic written(bytes& out) const noexcept;
        };

        // One aligned OSC payload field. Size excludes any length prefix or terminator.
        template <std::size_t N>
        struct field_extent {
            static_assert(N <= 0x7ffffffcU, "GRIN field exceeds aligned OSC packet limit");
            static constexpr std::size_t padded = (N + 3U) & ~std::size_t{3};
        };

        struct cursor_requirements {
            static constexpr std::size_t read_state_bytes  = sizeof(reader);
            static constexpr std::size_t write_state_bytes = sizeof(writer);
            static constexpr std::size_t read_alignment    = alignof(reader);
            static constexpr std::size_t write_alignment   = alignof(writer);
            static constexpr std::size_t workspace_bytes   = 0;
        };

        static_assert(std::is_trivial_v<reader> && std::is_trivial_v<writer>);
        static_assert(std::is_standard_layout_v<reader> && std::is_standard_layout_v<writer>);

    } // inline namespace
} // namespace grin
#endif // GRIN_FOUNDATION_H
