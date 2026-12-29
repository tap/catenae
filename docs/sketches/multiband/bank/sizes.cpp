// Copyright 2026 Timothy Place

/// @file sizes.cpp
/// @brief Prints the bytes of a filter bank's design under each way of holding it, and the bytes of
/// the bank's, its ramping form's and the band meter's configuration, state and workspace as built.
///
/// Throwaway (docs/sketches/multiband). Every figure is `sizeof` of a type on the target it runs
/// on; bank/README.md quotes its output.

#include <array>
#include <cstddef>
#include <cstdio>

#include "catenae/stage_traits.h"
#include "sketch/band_meter.h"
#include "sketch/filter_bank.h"

namespace {

    unsigned long count(std::size_t n) {
        return static_cast<unsigned long>(n);
    }

    /// A design held by value under one option: `Words` words a row, `Rows` rows, and the numbers.
    template <typename T, std::size_t Words, std::size_t Rows>
    struct held {
        std::array<std::array<T, Words>, Rows> rows;
        sketch::filter_bank_numbers            numbers;
    };

    template <typename T, std::size_t Bands, std::size_t Sections>
    void options_row() {
        const std::size_t five  = sizeof(held<T, 5, Bands * Sections>);
        const std::size_t four  = sizeof(held<T, 4, Bands * Sections>);
        const std::size_t three = sizeof(held<T, 3, Bands * Sections>);
        const std::size_t two   = sizeof(held<T, 2, Bands>);
        const std::size_t limit = catenae::max_configuration_bytes;
        std::printf("[ bank ] options: %-6s %2lu bands x %lu section(s): five words a section %5lu%s  four %5lu%s  "
                    "three %5lu%s  two a band %4lu%s\n",
                    sizeof(T) == 4 ? "float" : "double", count(Bands), count(Sections), count(five),
                    five <= limit ? " " : "*", count(four), four <= limit ? " " : "*", count(three),
                    three <= limit ? " " : "*", count(two), two <= limit ? " " : "*");
    }

    template <typename T>
    void options() {
        options_row<T, 10, 1>();
        options_row<T, 10, 2>();
        options_row<T, 10, 3>();
        options_row<T, 24, 1>();
        options_row<T, 24, 2>();
        options_row<T, 24, 3>();
        options_row<T, 31, 1>();
        options_row<T, 31, 2>();
        options_row<T, 31, 3>();
    }

    template <typename S, std::size_t Ch, std::size_t Bands, std::size_t Sections>
    void built_row() {
        using bank_t  = sketch::filter_bank<S, Ch, Bands, Sections>;
        using meter_t = sketch::band_meter<S, Ch, Bands, Sections>;
        using table_t = sketch::filter_bank_table<S, Bands, Sections>;
        std::printf("[ bank ] built: %-6s %lu ch %2lu bands x %lu section(s): bank configuration %3lu (%s), table "
                    "%4lu, state %5lu, workspace none; meter configuration %3lu, state %5lu; %3lu sections a "
                    "frame\n",
                    sizeof(S) == 4 ? "float" : "double", count(Ch), count(Bands), count(Sections),
                    count(sizeof(bank_t)), bank_t::design_type::holds_by_value ? "by value" : "a view",
                    count(sizeof(table_t)), count(sizeof(typename bank_t::state)), count(sizeof(meter_t)),
                    count(sizeof(typename meter_t::state)), count(Bands * Sections * Ch));
        static_assert(std::is_empty<typename bank_t::workspace>::value, "the bank has no workspace");
    }

    /// The ramping form's: a state is the static form's, eight words a section and a count.
    template <typename S, std::size_t Ch, std::size_t Bands, std::size_t Sections>
    void ramps_row() {
        using still_t = sketch::filter_bank<S, Ch, Bands, Sections>;
        using bank_t  = sketch::filter_bank<S, Ch, Bands, Sections, sketch::redesign::ramps>;
        std::printf("[ bank ] ramps: %-6s %lu ch %2lu bands x %lu section(s): configuration %3lu (%s) over the static "
                    "form's %3lu, state %5lu over its %5lu, workspace none\n",
                    sizeof(S) == 4 ? "float" : "double", count(Ch), count(Bands), count(Sections),
                    count(sizeof(bank_t)), bank_t::design_type::holds_by_value ? "by value" : "a view",
                    count(sizeof(still_t)), count(sizeof(typename bank_t::state)),
                    count(sizeof(typename still_t::state)));
        static_assert(std::is_empty<typename bank_t::workspace>::value, "the bank has no workspace");
    }

    template <typename S, std::size_t Ch>
    void ramps() {
        ramps_row<S, Ch, 10, 1>();
        ramps_row<S, Ch, 10, 3>();
        ramps_row<S, Ch, 24, 1>();
        ramps_row<S, Ch, 24, 3>();
        ramps_row<S, Ch, 31, 1>();
        ramps_row<S, Ch, 31, 3>();
    }

    template <typename S, std::size_t Ch>
    void built() {
        built_row<S, Ch, 10, 1>();
        built_row<S, Ch, 10, 2>();
        built_row<S, Ch, 10, 3>();
        built_row<S, Ch, 24, 1>();
        built_row<S, Ch, 24, 2>();
        built_row<S, Ch, 24, 3>();
        built_row<S, Ch, 31, 1>();
        built_row<S, Ch, 31, 2>();
        built_row<S, Ch, 31, 3>();
    }

} // namespace


int main() {
    std::printf("[ bank ] options: bytes of a design held by value, with its numbers (%lu bytes); * is past the %lu "
                "bytes a stage's configuration may be\n",
                count(sizeof(sketch::filter_bank_numbers)), count(catenae::max_configuration_bytes));
    options<float>();
    options<double>();
    std::printf("[ bank ] built: bytes as built, five words a section, by value to %lu bytes and a view beyond; "
                "a pointer here is %lu bytes\n",
                count(catenae::max_configuration_bytes), count(sizeof(void*)));
    built<float, 1>();
    built<float, 2>();
    built<double, 1>();
    built<double, 2>();
    std::printf("[ bank ] ramps: the ramping form, `filter_bank<S, Ch, Bands, Sections, redesign::ramps>`\n");
    ramps<float, 1>();
    ramps<float, 2>();
    ramps<double, 1>();
    ramps<double, 2>();
    return 0;
}
