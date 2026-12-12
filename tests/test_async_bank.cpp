/// @file test_async_bank.cpp
/// @brief The asynchronous converter's banks: from_spec() against the ROM banks, the rejections, the
/// checked table, the geometry (catenae/async_bank.h).
//
// Copyright 2026 Timothy Place

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/async_bank.h"
#include "catenae/check.h"
#include "catenae_test/check_trap.h"

namespace {

    /// How far a made value may be from the ROM's. The generator made the tables on the hosted
    /// Linux leg, with glibc's sin, cos, sqrt and pow: there, and wherever the libm is glibc,
    /// bit for bit. Another libm rounds the double design otherwise, and the image-zero designs'
    /// least-squares fit, weighted 1e8 in its passband, carries that into the last bits: a double
    /// within 2^-40, a float within an ulp of its own or 2^-33, a fixed coefficient within one LSB.
    /// Measured on the M55 with newlib, the largest 1.05e-13, 7.3e-12 and 0 (transparent's double,
    /// float and fixed tables): `ctest --test-dir build-m55 -R catenae_tests_async_emulated -V`.
    template <typename C>
    bool close_enough(C made, C rom) noexcept {
#ifdef __GLIBC__
        return std::memcmp(&made, &rom, sizeof made) == 0;
#else
        if constexpr (std::is_same<C, double>::value) {
            return std::fabs(made - rom) <= 0x1p-40;
        }
        else if constexpr (std::is_same<C, float>::value) {
            return (made >= std::nextafter(rom, -1.0f) && made <= std::nextafter(rom, 1.0f))
                   || std::fabs(static_cast<double>(made) - static_cast<double>(rom)) <= 0x1p-33;
        }
        else {
            return static_cast<long>(made) - static_cast<long>(rom) <= 1
                   && static_cast<long>(rom) - static_cast<long>(made) <= 1;
        }
#endif
    }

    /// from_spec() of `Bank`'s spec in S, compared with its ROM table.
    template <typename Bank, typename S>
    void expect_made_is_rom() {
        using design = catenae::async_bank_design<S, Bank::phases, Bank::taps>;
        using coeff  = typename design::coefficient_type;
        std::vector<coeff>  table(design::table_size);
        std::vector<double> work(design::workspace_size);
        const auto          made =
            design::from_spec(Bank::spec, catenae::span<coeff, design::table_size>(table.data(), design::table_size),
                              catenae::span<double, design::workspace_size>(work.data(), design::workspace_size));
        ASSERT_TRUE(made.has_value());
        const auto  rom    = Bank::template table<S>();
        std::size_t differ = 0;
        double      most   = 0.0;
        for (std::size_t i = 0; i < rom.size(); ++i) {
            differ += close_enough(made->table()[i], rom[i]) ? 0u : 1u;
            most = std::max(most, std::fabs(static_cast<double>(made->table()[i]) - static_cast<double>(rom[i])));
        }
        std::printf("[ measured ] %u coefficients of %u past their bound, the largest difference %g\n",
                    static_cast<unsigned>(differ), static_cast<unsigned>(rom.size()), most);
        EXPECT_EQ(differ, 0u);
        EXPECT_EQ(made->table().data(), table.data()); // it views the caller's table
    }

    template <typename Bank>
    void expect_made_is_rom_in_every_format() {
        expect_made_is_rom<Bank, double>();
        expect_made_is_rom<Bank, float>();
        expect_made_is_rom<Bank, catenae::q15>();
        expect_made_is_rom<Bank, catenae::q31>();
        expect_made_is_rom<Bank, catenae::q4_27>();
    }

    // @relation(CAT-ASYNC-BANK-003, scope=function)
    TEST(async_bank, MakeIsTheRomBank) {
        expect_made_is_rom_in_every_format<catenae::async_fast>();
        expect_made_is_rom_in_every_format<catenae::async_balanced>();
        expect_made_is_rom_in_every_format<catenae::async_program>();
        expect_made_is_rom_in_every_format<catenae::async_transparent>();
    }

    using small = catenae::async_bank_design<float, 4, 8>;

    catenae::status rejection(const catenae::async_bank_spec& spec) {
        static std::array<float, small::table_size>      table;
        static std::array<double, small::workspace_size> work;
        const auto made = small::from_spec(spec, catenae::span<float, small::table_size>(table.data(), table.size()),
                                           catenae::span<double, small::workspace_size>(work.data(), work.size()));
        return made.has_value() ? catenae::status{} : made.error();
    }

    // @relation(CAT-ASYNC-BANK-003, scope=function)
    TEST(async_bank, MakeRejectsWhatTheCardNames) {
        using catenae::ratio;
        using catenae::status;
        const double inf = std::numeric_limits<double>::infinity();
        const double nan = std::numeric_limits<double>::quiet_NaN();
        EXPECT_EQ(rejection({ratio{1, 0}, ratio{1, 2}, 96.0, false}), status::invalid_argument);
        EXPECT_EQ(rejection({ratio{1, 4}, ratio{1, 0}, 96.0, false}), status::invalid_argument);
        EXPECT_EQ(rejection({ratio{1, 4}, ratio{1, 2}, nan, false}), status::invalid_argument);
        EXPECT_EQ(rejection({ratio{1, 4}, ratio{1, 2}, inf, false}), status::invalid_argument);
        EXPECT_EQ(rejection({ratio{0, 1}, ratio{1, 2}, 96.0, false}), status::out_of_range);
        EXPECT_EQ(rejection({ratio{1, 2}, ratio{1, 2}, 96.0, false}), status::out_of_range);
        EXPECT_EQ(rejection({ratio{1, 2}, ratio{1, 4}, 96.0, false}), status::out_of_range);
        EXPECT_EQ(rejection({ratio{1, 8}, ratio{9, 8}, 96.0, false}), status::out_of_range);
        EXPECT_EQ(rejection({ratio{3, 8}, ratio{5, 8}, -1.0, false}), status::out_of_range);
        EXPECT_EQ(rejection({ratio{3, 8}, ratio{5, 8}, 200.5, false}), status::out_of_range);
        // The sum of the edges at most 1: 1/2 + 1/2 is made, 1/2 + 513/1024 is not.
        EXPECT_EQ(rejection({ratio{1, 4}, ratio{3, 4}, 96.0, false}), status{});
        EXPECT_EQ(rejection({ratio{1, 2}, ratio{513, 1024}, 96.0, false}), status::out_of_range);
        EXPECT_EQ(rejection({ratio{3, 8}, ratio{5, 8}, 0.0, false}), status{});
        EXPECT_EQ(rejection({ratio{3, 8}, ratio{5, 8}, 200.0, false}), status{});
        // Image zeros need 8 taps a branch: 8 is made, 7 is not.
        EXPECT_EQ(rejection({ratio{3, 8}, ratio{5, 8}, 96.0, true}), status{});
        using seven = catenae::async_bank_design<float, 4, 7>;
        std::array<float, seven::table_size>      t7{};
        std::array<double, seven::workspace_size> w7{};
        const auto                                made = seven::from_spec({ratio{3, 8}, ratio{5, 8}, 96.0, true},
                                                                          catenae::span<float, seven::table_size>(t7.data(), t7.size()),
                                                                          catenae::span<double, seven::workspace_size>(w7.data(), w7.size()));
        ASSERT_FALSE(made.has_value());
        EXPECT_EQ(made.error(), status::invalid_argument);
    }

    /// A 2 x 4 bank whose last row is row 0 one frame on.
    constexpr std::array<float, 12> k_wrapped    = {0.0f,   0.25f,  0.5f, 0.25f, 0.125f, 0.375f,
                                                    0.375f, 0.125f, 0.0f, 0.0f,  0.25f,  0.5f};
    constexpr auto                  k_from_table = catenae::async_bank_design<float, 2, 4>::from_table(k_wrapped);

    // A table that keeps the wrap initialises a constant; one that does not is refused at run
    // time.
    // @relation(CAT-ASYNC-BANK-004, scope=function)
    TEST(async_bank, FromTableChecksTheWrap) {
        EXPECT_EQ(k_from_table.table().data(), k_wrapped.data());
        using design              = catenae::async_bank_design<float, 2, 4>;
        std::array<float, 12> bad = k_wrapped;
        CATENAE_EXPECT_NO_CHECK(static_cast<void>(design::from_table(bad)));
        bad[8] = 0.0625f; // the last row's first value, which is 0
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected, static_cast<void>(design::from_table(bad)));
        bad    = k_wrapped;
        bad[9] = 0.0625f; // the last row is row 0 one frame on
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected, static_cast<void>(design::from_table(bad)));
        bad    = k_wrapped;
        bad[4] = std::numeric_limits<float>::quiet_NaN();
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected, static_cast<void>(design::from_table(bad)));
        // A made table is accepted.
        std::array<float, small::table_size>      made_table{};
        std::array<double, small::workspace_size> work{};
        const auto                                made =
            small::from_spec({catenae::ratio{3, 8}, catenae::ratio{5, 8}, 96.0, true},
                             catenae::span<float, small::table_size>(made_table.data(), made_table.size()),
                             catenae::span<double, small::workspace_size>(work.data(), work.size()));
        ASSERT_TRUE(made.has_value());
        CATENAE_EXPECT_NO_CHECK(static_cast<void>(small::from_table(made_table)));
    }

    // The geometry each bank states: phases, taps, the bits of the phase that pick a row, and the
    // group delay (L T - 1) / (2 L), reduced.
    // @relation(CAT-ASYNC-BANK-005, scope=function)
    TEST(async_bank, GeometryIsTheCards) {
        static_assert(catenae::async_fast::phases == 128 && catenae::async_fast::taps == 32, "");
        static_assert(catenae::async_balanced::phases == 256 && catenae::async_balanced::taps == 48, "");
        static_assert(catenae::async_program::phases == 512 && catenae::async_program::taps == 32, "");
        static_assert(catenae::async_transparent::phases == 512 && catenae::async_transparent::taps == 80, "");
        static_assert(catenae::async_fast::phase_bits == 7 && catenae::async_transparent::phase_bits == 9, "");
        static_assert(catenae::async_balanced::table_size == 257 * 48, "");
        EXPECT_EQ(catenae::async_fast::group_delay, (catenae::ratio{4095, 256}));
        EXPECT_EQ(catenae::async_balanced::group_delay, (catenae::ratio{12287, 512}));
        EXPECT_EQ(catenae::async_transparent::group_delay, (catenae::ratio{40959, 1024}));
        static_assert(!catenae::holds_view<catenae::async_balanced>::value, "a ROM bank holds nothing");
        static_assert(catenae::holds_view<small>::value, "a made bank views the caller's table");
        static_assert(std::is_trivially_copyable<small>::value && sizeof(small) == sizeof(void*), "");
    }

} // namespace
