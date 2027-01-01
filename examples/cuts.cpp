/// @file cuts.cpp
/// @brief The cuts of cuts.h at 48 kHz in callbacks of 64 frames, in each family in turn: every slope
/// of the menu, what comes out at five frequencies beside what the designs read and what the
/// Butterworth's formula gives; and the slope changed under a low tone and under a constant (guide: Low
/// cuts and high cuts).
//
// Copyright 2026 Timothy Place

#include "cuts.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>

#include "catenae/chain.h"
#include "catenae/config.h"
#include "flush_to_zero.h"

namespace {

    using example::cut_setting;
    using example::high_cut;
    using example::low_cut;
    using example::slope;

    constexpr double k_pi   = 3.14159265358979323846;
    constexpr float  k_rate = 48000.0f;

    // ANCHOR: callback
    /// A channel's memory, static, and its callback of 64 frames, whichever the family.
    template <typename Family>
    catenae::memory_of<example::channel_cuts<Family>> s_memory{};

    template <typename Family>
    void callback(const example::channel_cuts<Family>& cuts, const std::array<float, 64>& in,
                  std::array<float, 64>& out) noexcept {
        cuts.process(s_memory<Family>, in, out);
    }
    // ANCHOR_END: callback

    /// Where the cuts are read: an octave below the low cut's corner, the corner, the middle, the high
    /// cut's corner and half an octave above it.
    constexpr std::array<double, 5> k_hertz = {{50.0, 100.0, 1000.0, 8000.0, 12000.0}};

    /// What comes out at each, in dB, from the response to an impulse of 1, 8,192 frames of it.
    template <typename Family>
    std::array<double, 5> measured_db(const example::channel_cuts<Family>& cuts) {
        std::array<double, 5> re{};
        std::array<double, 5> im{};
        std::array<double, 5> turn_re{};
        std::array<double, 5> turn_im{};
        std::array<double, 5> at_re{};
        std::array<double, 5> at_im{};
        for (std::size_t k = 0; k < k_hertz.size(); ++k) {
            turn_re[k] = std::cos(2.0 * k_pi * k_hertz[k] / 48000.0);
            turn_im[k] = -std::sin(2.0 * k_pi * k_hertz[k] / 48000.0);
            at_re[k]   = 1.0;
        }
        cuts.reset(s_memory<Family>.state);
        std::array<float, 64> in{};
        std::array<float, 64> out{};
        for (int call = 0; call < 128; ++call) {
            in[0] = call == 0 ? 1.0f : 0.0f;
            callback<Family>(cuts, in, out);
            for (const float v : out) {
                for (std::size_t k = 0; k < k_hertz.size(); ++k) {
                    re[k] += static_cast<double>(v) * at_re[k];
                    im[k] += static_cast<double>(v) * at_im[k];
                    const double next = at_re[k] * turn_re[k] - at_im[k] * turn_im[k];
                    at_im[k]          = at_re[k] * turn_im[k] + at_im[k] * turn_re[k];
                    at_re[k]          = next;
                }
            }
        }
        std::array<double, 5> db{};
        for (std::size_t k = 0; k < db.size(); ++k) {
            db[k] = 10.0 * std::log10(re[k] * re[k] + im[k] * im[k]);
        }
        return db;
    }

    /// The Butterworth's formula for the two cuts together, in dB: a high-pass and a low-pass of order
    /// `order` by the bilinear transform, their corners at `low` and `high`.
    double formula_db(double low, double high, int order, double hertz) {
        const auto warped = [](double f) { return std::tan(k_pi * f / 48000.0); };
        return -10.0 * std::log10(1.0 + std::pow(warped(low) / warped(hertz), 2 * order))
               - 10.0 * std::log10(1.0 + std::pow(warped(hertz) / warped(high), 2 * order));
    }

    /// The largest magnitude over `calls` callbacks of the low cut's input: a sine of 50 Hz, or a
    /// constant, each at half scale.
    template <typename Family>
    double largest(const example::channel_cuts<Family>& cuts, bool tone, int calls, std::uint32_t& frame) {
        std::array<float, 64> in{};
        std::array<float, 64> out{};
        double                most = 0.0;
        for (int call = 0; call < calls; ++call) {
            for (float& v : in) {
                const double cycles = static_cast<double>(frame++ % 960u) / 960.0;
                v                   = tone ? static_cast<float>(0.5 * std::sin(2.0 * k_pi * cycles)) : 0.5f;
            }
            callback<Family>(cuts, in, out);
            for (const float v : out) {
                most = std::fmax(most, std::fabs(static_cast<double>(v)));
            }
        }
        return most;
    }

    // ANCHOR: change
    /// How far what comes out passes the larger of its two settled levels while the low cut's slope
    /// goes from one to another at 100 Hz under a running signal.
    template <typename Family>
    double passes_by(slope from, slope to, bool tone) {
        auto made = example::make_cuts<Family>({100.0f, from}, {8000.0f, slope::db_12}, k_rate);
        if (!made) {
            return 1e9;
        }
        auto&         cuts  = *made;
        std::uint32_t frame = 0;
        cuts.reset(s_memory<Family>.state);
        largest<Family>(cuts, tone, 75, frame); // 100 ms to settle
        const double before = largest<Family>(cuts, tone, 15, frame);
        if (!example::set_cut<Family, low_cut>(cuts, {100.0f, to}, k_rate)) {
            return 1e9;
        }
        const double during = largest<Family>(cuts, tone, 150, frame); // the ramp, and 100 ms after it
        const double after  = largest<Family>(cuts, tone, 15, frame);
        return during - std::fmax(before, after);
    }
    // ANCHOR_END: change

    template <typename Family>
    bool prove(const char* name) {
        bool ok = true;
        std::printf("%s, a low cut at 100 Hz and a high cut at 8 kHz, of each slope, in dB:\n", name);
        std::printf("  %-10s", "");
        for (const double hertz : k_hertz) {
            std::printf("%9.0f Hz", hertz);
        }
        std::printf("\n");
        for (int order = 1; order <= 8; ++order) {
            // ANCHOR: make
            const auto steep = static_cast<slope>(order);
            const auto cuts  = example::make_cuts<Family>({100.0f, steep}, {8000.0f, steep}, k_rate);
            // ANCHOR_END: make
            if (!cuts) {
                return false;
            }
            const std::array<double, 5> out = measured_db<Family>(*cuts);
            std::printf("  %2d dB/oct ", 6 * order);
            for (std::size_t k = 0; k < out.size(); ++k) {
                const double read =
                    static_cast<double>(example::response_db(*cuts, static_cast<float>(k_hertz[k]), k_rate));
                const double want = formula_db(100.0, 8000.0, order, k_hertz[k]);
                // The designs read as the formula; the stage in float is further from it an octave down.
                ok = ok && std::fabs(read - want) < 0.02 && std::fabs(out[k] - want) < (k == 0 ? 0.6 : 0.02);
                std::printf("%12.2f", out[k]);
            }
            std::printf("\n");
        }

        // A corner no family makes is refused, and the cut runs on as it was.
        auto       cuts = example::make_cuts<Family>({100.0f, slope::db_24}, {8000.0f, slope::db_12}, k_rate);
        const bool kept = cuts && !example::set_cut<Family, high_cut>(*cuts, {24000.0f, slope::db_12}, k_rate)
                          && std::fabs(example::response_db(*cuts, 8000.0f, k_rate) + 3.01f) < 0.01f;
        ok = ok && kept;

        std::printf("  a change of slope passes the larger of its two settled levels, in full scales, by:\n");
        constexpr std::array<std::array<slope, 2>, 3> changes = {
            {{{slope::db_24, slope::db_48}}, {{slope::db_12, slope::db_18}}, {{slope::db_18, slope::db_12}}}};
        for (const auto& c : changes) {
            const double tone     = passes_by<Family>(c[0], c[1], true);
            const double constant = passes_by<Family>(c[0], c[1], false);
            std::printf("    %2u to %2u dB/oct: %.3f on a 50 Hz tone of half scale, %.5f on a constant\n",
                        6u * static_cast<unsigned>(c[0]), 6u * static_cast<unsigned>(c[1]), std::fmax(tone, 0.0),
                        std::fmax(constant, 0.0));
            ok = ok && tone < 0.25 && constant < 0.001;
        }
        return ok;
    }

} // namespace


int main() {
#if CATENAE_FLUSH_TO_ZERO
    example::flush_subnormals_on_this_thread(); // the audio thread's, before its first callback (AOU-008)
#endif
    const bool in_biquad = prove<example::in_biquad>("biquad");
    const bool in_svf    = prove<example::in_svf>("svf");
    const bool ok        = in_biquad && in_svf;
    std::printf("CATENAE_EXAMPLE_DONE ok=%d\n", ok ? 1 : 0);
    return ok ? 0 : 1;
}
