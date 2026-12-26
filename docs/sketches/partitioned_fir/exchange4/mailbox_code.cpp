// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir/exchange4): each call of catenae::mailbox<T> as a
// function of its own, for four sizes of T, so that mailbox_moves.sh can disassemble the same code
// over catenae/mailbox.h as it stands and as mailbox.patch leaves it.

#include <cstdint>

#include "catenae/mailbox.h"

namespace {

    template <int Words>
    struct value {
        std::uint32_t words[Words];
    };

    /// A design's shape: no default constructor, so only placement new begins its life.
    struct made {
        explicit constexpr made(float a) noexcept
        : cutoff(a) {}

        float cutoff;
    };

} // namespace


#define MAILBOX_OF(name, type)                                                                     \
    extern "C" void post_##name(catenae::mailbox<type>* box, const type* from) noexcept {          \
        box->post(*from);                                                                          \
    }                                                                                              \
    extern "C" bool take_##name(catenae::mailbox<type>* box, type* to) noexcept {                  \
        return box->take([to](const type& v) noexcept { *to = v; });                               \
    }                                                                                              \
    extern "C" void reset_##name(catenae::mailbox<type>* box) noexcept {                           \
        box->reset();                                                                              \
    }                                                                                              \
    extern "C" unsigned size_##name() noexcept {                                                   \
        return sizeof(catenae::mailbox<type>);                                                     \
    }

MAILBOX_OF(made, made)
MAILBOX_OF(4, value<1>)
MAILBOX_OF(16, value<4>)
MAILBOX_OF(64, value<16>)
MAILBOX_OF(256, value<64>)
