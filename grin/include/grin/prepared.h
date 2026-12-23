// Copyright 2026 Timothy Place
#ifndef GRIN_PREPARED_H
#define GRIN_PREPARED_H
#include "grin/literal.h"
#include "grin/osc.h"
namespace grin {
#if GRIN_AUDIT
    inline namespace audit {
#else
    inline namespace boundary {
#endif
        // Literal address, one raw word. Only the caller-supplied payload varies.
        template <auto& Path, char Tag>
        struct prepared {
          private:
            // Keep the raw boundary even when callers take &prepared::write.
            // An unsigned 32-bit literal can have a different type from uint32_t.
            struct raw_word {
                word value;
                template <class T, std::enable_if_t<std::is_unsigned_v<T> && sizeof(T) == sizeof(word), int> = 0>
                constexpr raw_word(T bits) noexcept
                : value(static_cast<word>(bits)) {}
            };

          public:
            static_assert(std::is_array_v<std::remove_reference_t<decltype(Path)>>,
                          "GRIN prepared path requires an array");
            static_assert(Tag == 'f' || Tag == 'i', "GRIN prepared word requires f or i");
            static_assert(Path[sizeof(Path) - 1U] == 0 && detail::literal_text({Path, sizeof(Path) - 1U}),
                          "GRIN prepared path must be literal");
            static constexpr std::size_t address = field_extent<sizeof(Path)>::padded;
            static constexpr std::size_t size    = address + 8U;
            struct fields {
                byte data[address + 4U]{};
                constexpr fields() noexcept {
                    for (std::size_t i = 0; i < sizeof(Path) - 1U; ++i) {
                        data[i] = Path[i];
                    }
                    data[address]      = ',';
                    data[address + 1U] = static_cast<byte>(Tag);
                }
            };
            static constexpr fields     prefix{};
            [[nodiscard]] static result write(storage dest, raw_word bits, bytes& out) noexcept {
                if (!dest.data && dest.size) {
                    return {fault::invalid_storage, 0};
                }
                if (dest.size < size) {
                    return {fault::no_space, size};
                }
                for (std::size_t i = 0; i < sizeof(prefix.data); ++i) {
                    dest.data[i] = prefix.data[i];
                }
                // The preflight covers the entire packet. A second generic cursor
                // check here retains an out-of-line call on AArch64 at -Os.
                for (unsigned i = 0; i < 4; ++i) {
                    dest.data[sizeof(prefix.data) + i] = static_cast<byte>(bits.value >> (24U - 8U * i));
                }
                out = {dest.data, size};
                return {};
            }
        };
    }
} // namespace grin
#endif
