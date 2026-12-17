/// @file wrap_check.cpp
/// Throwaway (docs/sketches/caller_storage): the audit's finding 1 against the revised stage. On a
/// 32-bit target a design whose backing passes std::size_t asks for SIZE_MAX values, which no
/// memory holds, so the chain's boundary check (size >= backing_size()) refuses every backing.
/// Built for the M33 and run under qemu-arm by audit/wrap_m33.sh, this file its third argument.
//
// Copyright 2026 Timothy Place

#include <cstdio>

#include "delay_line_sketch.h"

CATENAE_BEGIN_NAMESPACE


void check_failed(check c) noexcept {
    std::printf("check failed: code %d\n", static_cast<int>(c));
    for (;;) {
    }
}


CATENAE_END_NAMESPACE

int main() {
    using H2 = sketch::delay_line<float, 2, sketch::delay_read::hermite>;
    using H8 = sketch::delay_line<float, 8, sketch::delay_read::hermite>;
    const auto d2 = H2::design_type::from_spec({100u, 0.37f, 0x80000000u, 64u}).value();
    const auto d8 = H8::design_type::from_spec({100u, 0.37f, 536870909u, 64u}).value();
    const H2   h2(d2);
    const H8   h8(d8);
    std::printf("wrap_check: sizeof(size_t) %u\n", static_cast<unsigned>(sizeof(std::size_t)));
    std::printf("  stereo, longest 2^31: backing_size() %lu, SIZE_MAX %s\n", static_cast<unsigned long>(h2.backing_size()),
                h2.backing_size() == SIZE_MAX ? "yes" : "no");
    std::printf("  8 channels, longest 536870909: backing_size() %lu, SIZE_MAX %s\n",
                static_cast<unsigned long>(h8.backing_size()), h8.backing_size() == SIZE_MAX ? "yes" : "no");
    std::printf("  the chain's check over 6 values: %s\n", 6u >= h2.backing_size() ? "passes" : "refuses");
    return 0;
}
