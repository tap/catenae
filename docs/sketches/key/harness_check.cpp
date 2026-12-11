// Throwaway (docs/sketches/key): the generic harness, as key.patch revises it, over the sketch's
// keyed stages: every check a stage runs, a key's every channel driven by its signal, and the held
// form against a run whose key is silent after its last frame (K23, K32).
//
//   build-key/harness_check          GoogleTest's summary
//
// Copyright 2026 Timothy Place

#include <cmath>
#include <cstdint>

#include <gtest/gtest.h>

#include "catenae_test/harness.h"
#include "key_sketch.h"

using namespace catenae;

namespace {

/// A detector's filter that is not in place: it writes its input, each channel halved.
template <typename S, std::size_t Ch>
struct halve : one_to_one_immediate {
    using input_port                    = port<S, Ch>;
    using output_port                   = port<S, Ch>;
    static constexpr bool is_in_place   = false;
    static constexpr bool rests_at_zero = true;
    struct state {
        int unused;
    };
    using workspace = no_workspace;
    std::size_t run(state&, workspace&, span<const storage_t<S>> in, span<storage_t<S>> out) const noexcept {
        for (std::size_t i = 0; i < in.size(); ++i) {
            out[i] = in[i] / 2;
        }
        return in.size() / Ch;
    }
};

/// The same, in place.
template <typename S, std::size_t Ch>
struct halve_in_place : halve<S, Ch> {
    static constexpr bool is_in_place = true;
};

const auto k_cd = compressor_design<float>::make(compressor_spec{-30.0, 4.0, 6.0, 48.0, 4800.0, 3.0}).value();
const auto k_ed = expander_design<float>::make(expander_spec{-40.0, 3.0, 4.0, 40.0, 24.0, 480u, 2400.0}).value();
const auto k_ad =
    agc_design<float, 1>::make(agc_spec{-20.0, 12.0, -12.0, -50.0, 9600.0, 480.0, 4800.0, 24000.0, 0.0}).value();
const auto k_cd15 = compressor_design<q15>::make(compressor_spec{-30.0, 4.0, 6.0, 48.0, 4800.0, 3.0}).value();

/// A key that moves: bursts of a tone, loud and quiet in turn.
const auto k_key = catenae_test::signals([](std::size_t i) {
    const float level = (i / 200) % 2 == 0 ? 0.8f : 0.01f;
    return level * static_cast<float>(std::sin(0.05 * static_cast<double>(i)));
});
const auto k_key15 = catenae_test::signals([](std::size_t i) {
    const int level = (i / 200) % 2 == 0 ? 26000 : 300;
    return static_cast<std::int16_t>(static_cast<double>(level) * std::sin(0.05 * static_cast<double>(i)));
});
const auto k_silent   = catenae_test::signals([](std::size_t) { return 0.0f; });
const auto k_silent15 = catenae_test::signals([](std::size_t) { return std::int16_t{0}; });

template <typename Stage, typename Signals, typename Rest>
void every_check(const Stage& stage, const Signals& key, const Rest& rest) {
    EXPECT_TRUE(catenae_test::reset_ignores_storage(stage, 1000, key));
    EXPECT_TRUE(catenae_test::counts_are_exact(stage, 2000, key));
    EXPECT_TRUE(catenae_test::chunking_is_bit_exact(stage, 1500, key));
    EXPECT_TRUE(catenae_test::held_is_run_repeating(stage, key, rest));
}

} // namespace

TEST(KeyHarness, CompressorKeyedMono) {
    every_check(sketch::compressor<float, 2, sketch::detect::key<1>>(k_cd), k_key, k_silent);
}

TEST(KeyHarness, CompressorKeyedStereo) {
    every_check(sketch::compressor<float, 2, sketch::detect::key<2>>(k_cd), k_key, k_silent);
}

TEST(KeyHarness, ExpanderKeyedMono) {
    every_check(sketch::expander<float, 2, sketch::detect::key<1>>(k_ed), k_key, k_silent);
}

TEST(KeyHarness, AgcKeyedMono) {
    every_check(sketch::agc<float, 2, sketch::detect::key<1>>(k_ad), k_key, k_silent);
}

TEST(KeyHarness, CompressorKeyedThroughAFilterNotInPlace) {
    using F = halve<float, 1>;
    every_check(sketch::compressor<float, 2, sketch::detect::key<1, F>, 16>(k_cd, F{}), k_key, k_silent);
}

TEST(KeyHarness, CompressorKeyedThroughAFilterInPlace) {
    using F = halve_in_place<float, 1>;
    every_check(sketch::compressor<float, 2, sketch::detect::key<1, F>, 16>(k_cd, F{}), k_key, k_silent);
}

TEST(KeyHarness, CompressorQ15KeyedMonoThroughAFilter) {
    using F = halve_in_place<q4_27, 1>;
    every_check(sketch::compressor<q15, 2, sketch::detect::key<1, F>, 16>(k_cd15, F{}), k_key15, k_silent15);
}

TEST(KeyHarness, UnkeyedThroughAFilterNotInPlace) {
    using F = halve<float, 2>;
    const sketch::compressor<float, 2, sketch::detect::input<F>, 16> stage(k_cd, F{});
    EXPECT_TRUE(catenae_test::reset_ignores_storage(stage));
    EXPECT_TRUE(catenae_test::counts_are_exact(stage));
    EXPECT_TRUE(catenae_test::chunking_is_bit_exact(stage));
}

// The check tells the two held forms apart: a key that repeats its last value is not silence.
TEST(KeyHarness, HeldIsNotTheKeyRepeating) {
    const sketch::compressor<float, 2, sketch::detect::key<1>> stage(k_cd);
    const auto loud = catenae_test::signals([](std::size_t) { return 0.9f; });
    EXPECT_TRUE(catenae_test::held_is_run_repeating(stage, loud, k_silent));
    using tr = stage_traits<decltype(stage)>;
    tr::state     held{};
    tr::state     repeated{};
    tr::workspace ws{};
    tr::reset(stage, held);
    tr::reset(stage, repeated);
    std::vector<float> in(2 * 4800, 0.5f);
    std::vector<float> a(in.size());
    std::vector<float> b(in.size());
    std::vector<float> key(4800, 0.9f);
    stage.run(held, ws, span<const float>(in.data(), 2 * 2400), span<float>(a.data(), 2 * 2400),
              span<const float>(key.data(), 2400));
    stage.run(repeated, ws, span<const float>(in.data(), 2 * 2400), span<float>(b.data(), 2 * 2400),
              span<const float>(key.data(), 2400));
    stage.run_held(held, ws, span<const float>(in.data() + 2 * 2400, 2 * 2400), span<float>(a.data() + 2 * 2400, 2 * 2400));
    stage.run(repeated, ws, span<const float>(in.data() + 2 * 2400, 2 * 2400), span<float>(b.data() + 2 * 2400, 2 * 2400),
              span<const float>(key.data() + 2400, 2400));
    EXPECT_NE(a.back(), b.back());
}
