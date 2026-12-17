// Throwaway (docs/sketches/caller_storage): the patched harness's generic checks over the
// sketch's delay, each read, mono and stereo, a line short enough that every call wraps it, and
// the design's longest time (GoogleTest from the patched checkout's build). The driver gives the
// stage a backing of its own, filled as the state is, and a holder each of its members' (the
// audit's finding 13, M22): a chain, steady<> and parallel<>. The harness drives one design, so a
// fade is host_check's and chain_check's.
//
// Copyright 2026 Timothy Place

#include <gtest/gtest.h>

#include "catenae/gain.h"
#include "catenae/named.h"
#include "catenae/parallel.h"
#include "catenae/steady.h"
#include "catenae_test/harness.h"
#include "delay_line_sketch.h"

namespace {

using sketch::delay_line;
using sketch::delay_read;

template <typename Stage>
void generic(const Stage& d) {
    EXPECT_TRUE(catenae_test::reset_ignores_storage(d));
    EXPECT_TRUE(catenae_test::counts_are_exact(d));
    EXPECT_TRUE(catenae_test::arrival_numbers_hold(d, true));
    EXPECT_TRUE(catenae_test::splitting_is_bit_exact(d));
}

template <delay_read Read, std::size_t Ch>
void each(std::uint32_t frames, float fraction, std::uint32_t longest, std::uint32_t fade) {
    const auto d = sketch::delay_line_design<float, Read>::from_spec({frames, fraction, longest, fade}).value();
    generic(delay_line<float, Ch, Read>(d));
}

TEST(caller_storage, TruncatedPassesTheGenericChecks) {
    each<delay_read::truncated, 2>(37, 0.0f, 50, 0);
    each<delay_read::truncated, 1>(0, 0.0f, 7, 0);
}

TEST(caller_storage, LinearPassesTheGenericChecks) {
    each<delay_read::linear, 2>(37, 0.25f, 50, 0);
    each<delay_read::linear, 1>(0, 0.5f, 7, 0);
}

TEST(caller_storage, HermitePassesTheGenericChecks) {
    each<delay_read::hermite, 2>(37, 0.37f, 50, 0);
    each<delay_read::hermite, 1>(1, 0.5f, 7, 0);
    each<delay_read::hermite, 2>(50, 0.99f, 50, 0); // the longest time the design holds
}

struct left {};
struct right {};

TEST(caller_storage, HoldersPassTheGenericChecks) {
    using H2 = delay_line<float, 2, delay_read::hermite>;
    using H1 = delay_line<float, 1, delay_read::hermite>;
    const auto d = sketch::delay_line_design<float, delay_read::hermite>::from_spec({37, 0.37f, 50, 0}).value();
    const auto e = sketch::delay_line_design<float, delay_read::hermite>::from_spec({5, 0.5f, 9, 0}).value();
    generic(catenae::gain<float, 2>(0.5f, 0) | H2(d));
    generic(catenae::steady<H2>(H2(d)));
    generic(catenae::parallel<catenae::named<left, H1>, catenae::named<right, H1>, catenae::align::by_caller>(
        catenae::name<left>(H1(d)), catenae::name<right>(H1(e))));
}

} // namespace
