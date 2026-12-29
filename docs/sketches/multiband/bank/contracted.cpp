// Copyright 2026 Timothy Place

/// @file contracted.cpp
/// @brief A band against `catenae::svf` of the same words where the compiler may fuse a multiply and
/// an add: how many values then differ.
///
/// Throwaway (docs/sketches/multiband). The bank's tests are built with contraction off, as
/// catenae's battery is, and there a band is `svf` of its words, to the sign of a zero. This is the one
/// target of the part built with `-ffp-contract=fast -mfma` (x86-64 alone, and run where the
/// processor has the instruction): the bank's frame and svf's are written differently, so the
/// compiler fuses different products in each, and their outputs part. The designs are the compiled
/// designer's, built with contraction off, so the words are the same either way.

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#include "catenae/svf.h"
#include "catenae/svf_design.h"
#include "host_thread.h"
#include "sketch/bands.h"
#include "sketch/filter_bank.h"

namespace {

    template <typename S>
    std::uint64_t bits_of(S value) {
        std::uint64_t bits = 0;
        std::memcpy(&bits, &value, sizeof(S));
        return bits;
    }

    template <typename S, std::size_t Sections>
    void compare(const char* name) {
        constexpr std::size_t frames = 4096;
        using bank_t                 = sketch::filter_bank<S, 1, 31, Sections>;
        using table_t                = sketch::filter_bank_table<S, 31, Sections>;
        static table_t table{};
        const auto     list = sketch::at_rate<S>(*sketch::standard_bands<31>(S(20), S(20000)), S(48000));
        const auto     made = table_t::from_spec({*list, sketch::band_fit::edges});
        if (!made.has_value()) {
            std::printf("[ bank ] contracted: %s: the design was refused\n", name);
            return;
        }
        table = *made;
        const bank_t   bank{bank_t::design_type::from_table(table.sections, table.numbers)};
        std::vector<S> x(frames, S{0});
        std::uint32_t  seed = 5;
        for (S& v : x) {
            seed = seed * 1664525u + 1013904223u;
            v    = static_cast<S>(static_cast<double>(seed / 256u) / 16777216.0 - 0.5);
        }
        std::vector<S>         out(frames * 31, S{0});
        typename bank_t::state st{};
        catenae::no_workspace  ws{};
        static_cast<void>(bank.run(st, ws, x, out));

        std::size_t differ = 0;
        double      worst  = 0.0;
        for (std::size_t b = 0; b < 31; ++b) {
            using stage_t = catenae::svf<S, 1, Sections>;
            typename catenae::svf_design<S, Sections>::table_type rows{};
            for (std::size_t s = 0; s < Sections; ++s) {
                const sketch::band_section<S>& words = bank.design().section(b, s);
                rows[s]                              = {words.g, words.k, S{0}, words.m1, S{0}};
            }
            const stage_t stage(catenae::svf_design<S, Sections>::from_table(rows, {0.0f, 0.0f, 0, 0, 0.0f}, 0));
            typename stage_t::state state{};
            stage.reset(state);
            std::vector<S> y(frames, S{0});
            static_cast<void>(stage.run(state, ws, x, y));
            for (std::size_t f = 0; f < frames; ++f) {
                const S got  = out[f * 31 + b];
                const S want = y[f];
                // A zero of either sign is the same value.
                if (bits_of(got) != bits_of(want) && (std::fabs(got) > S{0} || std::fabs(want) > S{0})) {
                    ++differ;
                    const double apart = std::fabs(static_cast<double>(got) - static_cast<double>(want));
                    worst              = apart > worst ? apart : worst;
                }
            }
        }
        std::printf("[ bank ] contracted: %s, the 31 third-octave bands at %lu section(s) under noise, the compiler "
                    "free to fuse a multiply and an add: of %lu values %lu are not svf's, the furthest %.3g apart\n",
                    name, static_cast<unsigned long>(Sections), static_cast<unsigned long>(frames * 31),
                    static_cast<unsigned long>(differ), worst);
    }

} // namespace


int main() {
    bank_host::flush_subnormals_on_this_thread();
#if defined(__x86_64__) && defined(__FMA__)
    if (__builtin_cpu_supports("fma") == 0) {
        std::printf("[ bank ] contracted: not run: this processor has no fused multiply and add\n");
        return 0;
    }
    compare<float, 1>("float");
    compare<float, 2>("float");
    compare<double, 1>("double");
    compare<double, 2>("double");
#else
    std::printf("[ bank ] contracted: not run: built without a fused multiply and add\n");
#endif
    return 0;
}
