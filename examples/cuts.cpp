/// @file cuts.cpp
/// @brief The cuts of cuts.h at 48 kHz in callbacks of 64 frames, in each family in turn: every slope
/// of the menu, what comes out at five frequencies beside what the designs read and what the
/// Butterworth's formula gives; and the low cut's slope changed under two tones and a constant (guide: Low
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

    /// One turn of a cosine in 960 frames, 50 Hz at 48 kHz, which every frequency above is a whole multiple of.
    std::array<double, 960> s_turn{};

    void make_turn() {
        for (std::size_t n = 0; n < s_turn.size(); ++n) {
            s_turn[n] = std::cos(2.0 * k_pi * static_cast<double>(n) / 960.0);
        }
    }

    /// What comes out at each, in dB, of five tones of 0.1 played together: settled for 9,600 frames, then
    /// 960 of them, in which each tone turns a whole number of times and so reads alone.
    template <typename Family>
    std::array<double, 5> measured_db(const example::channel_cuts<Family>& cuts) {
        std::array<double, 5> re{};
        std::array<double, 5> im{};
        cuts.reset(s_memory<Family>.state);
        std::array<float, 64> in{};
        std::array<float, 64> out{};
        for (std::size_t call = 0; call < 165; ++call) {
            for (std::size_t n = 0; n < in.size(); ++n) {
                double sum = 0.0;
                for (const double hertz : k_hertz) {
                    sum += 0.1 * s_turn[(64 * call + n) * static_cast<std::size_t>(hertz / 50.0) % 960];
                }
                in[n] = static_cast<float>(sum);
            }
            callback<Family>(cuts, in, out);
            for (std::size_t n = 0; n < out.size() && call >= 150; ++n) {
                for (std::size_t k = 0; k < k_hertz.size(); ++k) {
                    const std::size_t at = (64 * call + n) * static_cast<std::size_t>(k_hertz[k] / 50.0);
                    re[k] += static_cast<double>(out[n]) * s_turn[at % 960];
                    im[k] += static_cast<double>(out[n]) * s_turn[(at + 240) % 960]; // a quarter turn on
                }
            }
        }
        std::array<double, 5> db{};
        for (std::size_t k = 0; k < db.size(); ++k) {
            db[k] = 20.0 * std::log10(std::hypot(re[k], im[k]) / 48.0); // 48 is a tone of 0.1 over 960 frames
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

    /// A cosine at half scale, a whole count of cycles in 960 frames: 0 is a constant, 1 is 50 Hz at
    /// 48 kHz and 20 is 1 kHz.
    enum input : std::uint32_t { constant = 0, low_tone = 1, middle_tone = 20 };

    /// The largest magnitude that comes out over `calls` callbacks of it.
    template <typename Family>
    double loudest(const example::channel_cuts<Family>& cuts, input what, int calls, std::uint32_t& frame) {
        std::array<float, 64> in{};
        std::array<float, 64> out{};
        double                most = 0.0;
        for (int call = 0; call < calls; ++call) {
            for (float& v : in) {
                v = static_cast<float>(0.5 * s_turn[frame++ * static_cast<std::uint32_t>(what) % 960u]);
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
    double passes_by(slope from, slope to, input what) {
        auto made = example::make_cuts<Family>({100.0f, from}, {8000.0f, slope::db_12}, k_rate);
        if (!made) {
            return 1e9;
        }
        auto&         cuts  = *made;
        std::uint32_t frame = 0;
        cuts.reset(s_memory<Family>.state);
        loudest<Family>(cuts, what, 75, frame); // 100 ms to settle
        const double before = loudest<Family>(cuts, what, 15, frame);
        if (!example::set_cut<Family, low_cut>(cuts, {100.0f, to}, k_rate)) {
            return 1e9;
        }
        const double during = loudest<Family>(cuts, what, 150, frame); // the ramp, and 100 ms after it
        const double after  = loudest<Family>(cuts, what, 15, frame);
        return std::fmax(during - std::fmax(before, after), 0.0);
    }
    // ANCHOR_END: change

    /// The most a change of slope may pass its settled levels by, on the low tone and on the middle one.
    struct passes_at_most {
        double low;
        double middle;
    };

    template <typename Family>
    bool prove(const char* name, passes_at_most most) {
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
                // The designs read as the formula, and the stage puts out what they read; an octave under the
                // low cut's corner the four louder tones' rounding is beside the fifth.
                ok = ok && std::fabs(read - want) < 0.02 && std::fabs(out[k] - read) < (k == 0 ? 0.2 : 0.02);
                std::printf("%12.2f", out[k]);
            }
            std::printf("\n");
        }

        // A corner no family makes is refused, and the cut runs on as it was.
        auto       cuts = example::make_cuts<Family>({100.0f, slope::db_24}, {8000.0f, slope::db_12}, k_rate);
        const bool kept = cuts && !example::set_cut<Family, high_cut>(*cuts, {24000.0f, slope::db_12}, k_rate)
                          && std::fabs(example::response_db(*cuts, 8000.0f, k_rate) + 3.01f) < 0.01f;
        ok = ok && kept;

        // The lowest and the highest corner each family makes, 1e-4 and 0.4999 of a rate of 40 kHz: a float
        // holds both in hertz, and the quotient of the two floats is past each end.
        for (const float corner : {4.0f, 19996.0f}) {
            const auto ends = example::make_cuts<Family>({corner, slope::db_18}, {corner, slope::db_18}, 40000.0f);
            ok              = ok && ends.has_value();
        }

        std::printf(
            "  a change of the low cut's slope, over 100 ms, passes the larger of its two settled levels by, of a"
            " half-scale input:\n");
        constexpr std::array<std::array<slope, 2>, 3> changes = {
            {{{slope::db_24, slope::db_48}}, {{slope::db_12, slope::db_18}}, {{slope::db_18, slope::db_12}}}};
        for (const auto& c : changes) {
            const double low    = passes_by<Family>(c[0], c[1], low_tone);
            const double middle = passes_by<Family>(c[0], c[1], middle_tone);
            const double steady = passes_by<Family>(c[0], c[1], constant);
            std::printf("    %2u to %2u dB/oct: %.3f on a tone of 50 Hz, %.3f on one of 1 kHz, %.3f on a constant\n",
                        6u * static_cast<unsigned>(c[0]), 6u * static_cast<unsigned>(c[1]), low, middle, steady);
            ok = ok && low < most.low && middle < most.middle && steady < 0.001;
        }
        return ok;
    }

} // namespace


int main() {
#if CATENAE_FLUSH_TO_ZERO
    example::flush_subnormals_on_this_thread(); // the audio thread's, before its first callback (AOU-008)
#endif
    make_turn();
    const bool in_biquad = prove<example::in_biquad>("biquad", {0.15, 0.3});
    const bool in_svf    = prove<example::in_svf>("svf", {0.005, 0.005});
    const bool ok        = in_biquad && in_svf;
    std::printf("CATENAE_EXAMPLE_DONE ok=%d\n", ok ? 1 : 0);
    return ok ? 0 : 1;
}
