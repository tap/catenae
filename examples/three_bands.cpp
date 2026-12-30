/// @file three_bands.cpp
/// @brief The bus of three_bands.h at 48 kHz in callbacks of 64 frames: each band's level read in its
/// middle; the bands at unity, whose sum is flat; half the input beside the bus, which nulls, and
/// inside each band, which does not, whatever the bands' levels; and the crossovers moved under a tone,
/// ramped and jumped to (guide: Splitting into bands).
//
// Copyright 2026 Timothy Place

#include "three_bands.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>

#include "catenae/chain.h"
#include "catenae/compiler.h"
#include "catenae/config.h"
#include "flush_to_zero.h"

namespace {

    // ANCHOR: memory
    /// The bus, which a host changes between calls, and its memory: static, both built by constant
    /// initialisation.
    CATENAE_CONSTINIT example::three_bands_t s_bus = example::three_bands;
    CATENAE_CONSTINIT catenae::memory_of<example::three_bands_t> s_memory{};
    // ANCHOR_END: memory

    // ANCHOR: callback
    /// A callback of 64 frames.
    void callback(const std::array<float, 64 * 2>& in, std::array<float, 64 * 2>& out) noexcept {
        s_bus.process(s_memory, in, out);
    }
    // ANCHOR_END: callback

    /// What of a tone comes through, in dB, at each of `hertz`, with `beside` of the input added to
    /// the bus's output at 1 - `beside`: from one channel's response, the left's unless `channel` is 1,
    /// to an impulse in that channel, 4,096 frames of it, after which nothing is left to hear. The bus
    /// is reset, so it starts at the designs it has, no ramp running.
    template <std::size_t N>
    std::array<double, N> levels(const std::array<double, N>& hertz, double beside = 0.0, std::size_t channel = 0) {
        s_bus.reset(s_memory.state);
        std::array<double, N> turn_re{};
        std::array<double, N> turn_im{};
        std::array<double, N> at_re{};
        std::array<double, N> at_im{};
        std::array<double, N> sum_re{};
        std::array<double, N> sum_im{};
        for (std::size_t k = 0; k < N; ++k) {
            const double w = 2.0 * 3.14159265358979323846 * hertz[k] / 48000.0;
            turn_re[k]     = std::cos(w);
            turn_im[k]     = -std::sin(w);
            at_re[k]       = 1.0;
        }
        std::array<float, 64 * 2> in{};
        std::array<float, 64 * 2> out{};
        for (std::size_t call = 0; call < 64; ++call) {
            in[channel] = call == 0 ? 1.0f : 0.0f;
            callback(in, out);
            for (std::size_t f = 0; f < 64; ++f) {
                const double y = (1.0 - beside) * static_cast<double>(out[2 * f + channel])
                                 + beside * static_cast<double>(in[2 * f + channel]);
                for (std::size_t k = 0; k < N; ++k) {
                    sum_re[k] += y * at_re[k];
                    sum_im[k] += y * at_im[k];
                    const double re = at_re[k] * turn_re[k] - at_im[k] * turn_im[k];
                    at_im[k]        = at_re[k] * turn_im[k] + at_im[k] * turn_re[k];
                    at_re[k]        = re;
                }
            }
        }
        std::array<double, N> out_db{};
        for (std::size_t k = 0; k < N; ++k) {
            out_db[k] = 10.0 * std::log10(sum_re[k] * sum_re[k] + sum_im[k] * sum_im[k]);
        }
        return out_db;
    }

    template <std::size_t N>
    void print(const char* what, const std::array<double, N>& hertz, const std::array<double, N>& db) {
        std::printf("%s:\n ", what);
        for (std::size_t k = 0; k < N; ++k) {
            std::printf(" %+.4f dB at %.0f Hz%s", db[k], hertz[k], k + 1 < N ? "," : "\n");
        }
    }

    /// Whether each of `db` is within `tolerance` of its `want`.
    template <std::size_t N>
    bool all_near(const std::array<double, N>& db, const std::array<double, N>& want, double tolerance) {
        bool ok = true;
        for (std::size_t k = 0; k < N; ++k) {
            ok = ok && std::fabs(db[k] - want[k]) < tolerance;
        }
        return ok;
    }

    /// A sine of 1 kHz at full scale through the bus: its next frame, and the last one out.
    struct tone {
        std::size_t next = 0;
        float       last = 0.0f;
    };

    /// The largest change from one frame out to the next over `calls` callbacks of `t`.
    double largest_step(tone& t, std::size_t calls) {
        std::array<float, 64 * 2> in{};
        std::array<float, 64 * 2> out{};
        double                    most = 0.0;
        for (std::size_t call = 0; call < calls; ++call) {
            for (std::size_t f = 0; f < 64; ++f) {
                const double cycles = static_cast<double>(t.next++ % 48) / 48.0;
                in[2 * f]           = static_cast<float>(std::sin(2.0 * 3.14159265358979323846 * cycles));
                in[2 * f + 1]       = in[2 * f];
            }
            callback(in, out);
            for (std::size_t f = 0; f < 64; ++f) {
                most   = std::fmax(most, std::fabs(static_cast<double>(out[2 * f]) - static_cast<double>(t.last)));
                t.last = out[2 * f];
            }
        }
        return most;
    }

} // namespace


int main() {
#if CATENAE_FLUSH_TO_ZERO
    example::flush_subnormals_on_this_thread(); // the audio thread's, before its first callback (AOU-008)
#endif
    using example::band;
    using example::high;
    using example::low;
    using example::mid;
    using example::set_dry;
    using example::set_level;
    bool ok = true;

    // Each band's level, read well inside it, and the same in the right channel.
    constexpr std::array<double, 3> middles = {{30.0, 1000.0, 16000.0}};
    const std::array<double, 3>     shipped = levels(middles);
    print("three bands at half, one and twice their level", middles, shipped);
    constexpr std::array<double, 3> leveled = {{-6.02, 0.0, 6.02}};
    ok = all_near(shipped, leveled, 0.02) && all_near(levels(middles, 0.0, 1), leveled, 0.02) && ok;

    // ANCHOR: unity
    // Every band at unity: they sum to the input through an all-pass, flat at every frequency.
    set_level(band<low>(s_bus), 1.0f);
    set_level(band<high>(s_bus), 1.0f);
    constexpr std::array<double, 5> hertz = {{30.0, 236.0, 1000.0, 4226.0, 16000.0}};
    const std::array<double, 5>     unity = levels(hertz);
    // ANCHOR_END: unity
    print("every band at unity", hertz, unity);
    ok = all_near(unity, {}, 0.001) && ok;

    // ANCHOR: dry
    // Half the input beside the whole bus; then half of it inside each band; then that with the bands
    // at levels of a half, a half and two, each of which now stands halfway between its level and one.
    const std::array<double, 5> beside = levels(hertz, 0.5);
    set_dry(band<low>(s_bus), 0.5f);
    set_dry(band<mid>(s_bus), 0.5f);
    set_dry(band<high>(s_bus), 0.5f);
    const std::array<double, 5> inside = levels(hertz);
    set_level(band<low>(s_bus), 0.5f);
    set_level(band<mid>(s_bus), 0.5f);
    set_level(band<high>(s_bus), 2.0f);
    const std::array<double, 3> halfway = levels(middles);
    // ANCHOR_END: dry
    print("half the input beside the bus", hertz, beside);
    print("half of it inside each band", hertz, inside);
    print("half inside, the bands at a half, a half and two", middles, halfway);
    ok = beside[1] < -60.0 && beside[3] < -60.0 && beside[2] > -0.01 && all_near(inside, {}, 0.001) && ok;
    // 0.75, 0.75 and 1.5, in both channels; at 1 kHz the bands beside leak 0.03 dB in.
    constexpr std::array<double, 3> blended = {{-2.50, -2.50, 3.52}};
    ok = all_near(halfway, blended, 0.05) && all_near(levels(middles, 0.0, 1), blended, 0.05) && ok;
    set_level(band<low>(s_bus), 1.0f);
    set_level(band<mid>(s_bus), 1.0f);
    set_level(band<high>(s_bus), 1.0f);

    // ANCHOR: move
    // The crossovers moved between two callbacks of a tone: ramped to over 480 frames; then moved
    // back, and jumped to.
    s_bus.reset(s_memory.state);
    tone t;
    static_cast<void>(largest_step(t, 100));
    const double rest   = largest_step(t, 3);
    ok                  = example::set_crossovers(s_bus, 1500.0f, 8000.0f) && ok;
    const double ramped = largest_step(t, 100);
    ok                  = example::set_crossovers(s_bus, 250.0f, 4000.0f) && ok;
    static_cast<void>(largest_step(t, 100));
    ok                  = example::set_crossovers(s_bus, 1500.0f, 8000.0f, 0) && ok;
    const double jumped = largest_step(t, 100);
    // ANCHOR_END: move
    std::printf("a 1 kHz sine's largest step from a frame to the next: %.4f at rest, %.4f as the crossovers\n"
                "  ramp from 250 Hz and 4 kHz to 1.5 and 8, %.4f as they jump there\n",
                rest, ramped, jumped);
    ok = rest < 0.132 && ramped < 0.15 && jumped > 0.2 && ok;

    std::printf("CATENAE_EXAMPLE_DONE ok=%d\n", ok ? 1 : 0);
    return ok ? 0 : 1;
}
