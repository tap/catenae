/// @file three_bands.cpp
/// @brief The bus of three_bands.h at 48 kHz in callbacks of 64 frames: each band's level read in its
/// middle; the bands at unity, whose sum is flat; half the input beside the bus, which nulls, and
/// inside each band, which does not, whatever the bands' levels; the crossovers moved under a tone,
/// ramped and jumped to; and the bus of a q31 programme, its levels and its sum read the same way, its
/// words hashed and its silence exact (guide: Splitting into bands).
//
// Copyright 2026 Timothy Place

#include "three_bands.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>

#include "catenae/chain.h"
#include "catenae/compiler.h"
#include "catenae/config.h"
#include "catenae/log_domain.h"
#include "catenae/narrow.h"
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

    // ANCHOR: fixed_memory
    /// The bus of a q31 programme and its memory.
    CATENAE_CONSTINIT example::three_bands_q31_t s_bus_q31 = example::three_bands_q31;
    CATENAE_CONSTINIT catenae::memory_of<example::three_bands_q31_t> s_memory_q31{};
    // ANCHOR_END: fixed_memory

    // ANCHOR: fixed_callback
    /// A callback of 64 frames of q31.
    void callback(const std::array<std::int32_t, 64 * 2>& in, std::array<std::int32_t, 64 * 2>& out) noexcept {
        s_bus_q31.process(s_memory_q31, in, out);
    }
    // ANCHOR_END: fixed_callback

    /// What of a tone comes through at each of N frequencies, from a response handed over a frame at a
    /// time.
    template <std::size_t N>
    class tones {
      public:
        explicit tones(const std::array<double, N>& hertz) {
            for (std::size_t k = 0; k < N; ++k) {
                const double w = 2.0 * 3.14159265358979323846 * hertz[k] / 48000.0;
                m_turn_re[k]   = std::cos(w);
                m_turn_im[k]   = -std::sin(w);
                m_at_re[k]     = 1.0;
            }
        }

        /// The response's next frame.
        void add(double y) {
            for (std::size_t k = 0; k < N; ++k) {
                m_sum_re[k] += y * m_at_re[k];
                m_sum_im[k] += y * m_at_im[k];
                const double re = m_at_re[k] * m_turn_re[k] - m_at_im[k] * m_turn_im[k];
                m_at_im[k]      = m_at_re[k] * m_turn_im[k] + m_at_im[k] * m_turn_re[k];
                m_at_re[k]      = re;
            }
        }

        /// The magnitude at each, in dB.
        std::array<double, N> db() const {
            std::array<double, N> out{};
            for (std::size_t k = 0; k < N; ++k) {
                out[k] = 10.0 * std::log10(m_sum_re[k] * m_sum_re[k] + m_sum_im[k] * m_sum_im[k]);
            }
            return out;
        }

      private:
        std::array<double, N> m_turn_re{};
        std::array<double, N> m_turn_im{};
        std::array<double, N> m_at_re{};
        std::array<double, N> m_at_im{};
        std::array<double, N> m_sum_re{};
        std::array<double, N> m_sum_im{};
    };

    /// What of a tone comes through, in dB, at each of `hertz`, with `beside` of the input added to
    /// the bus's output at 1 - `beside`: from one channel's response, the left's unless `channel` is 1,
    /// to an impulse in that channel, 4,096 frames of it, after which nothing is left to hear. The bus
    /// is reset, so it starts at the designs it has, no ramp running.
    template <std::size_t N>
    std::array<double, N> levels(const std::array<double, N>& hertz, double beside = 0.0, std::size_t channel = 0) {
        s_bus.reset(s_memory.state);
        tones<N>                  read(hertz);
        std::array<float, 64 * 2> in{};
        std::array<float, 64 * 2> out{};
        for (std::size_t call = 0; call < 64; ++call) {
            in[channel] = call == 0 ? 1.0f : 0.0f;
            callback(in, out);
            for (std::size_t f = 0; f < 64; ++f) {
                read.add((1.0 - beside) * static_cast<double>(out[2 * f + channel])
                         + beside * static_cast<double>(in[2 * f + channel]));
            }
        }
        return read.db();
    }

    /// The same of the q31 bus, its impulse a quarter of full scale, so that no band's level clips it.
    template <std::size_t N>
    std::array<double, N> levels_q31(const std::array<double, N>& hertz, std::size_t channel = 0) {
        constexpr std::int32_t quarter = 536870912; // 2^29
        s_bus_q31.reset(s_memory_q31.state);
        tones<N>                         read(hertz);
        std::array<std::int32_t, 64 * 2> in{};
        std::array<std::int32_t, 64 * 2> out{};
        for (std::size_t call = 0; call < 64; ++call) {
            in[channel] = call == 0 ? quarter : 0;
            callback(in, out);
            for (std::size_t f = 0; f < 64; ++f) {
                read.add(static_cast<double>(out[2 * f + channel]) / static_cast<double>(quarter));
            }
        }
        return read.db();
    }

    /// What the q31 bus made of a programme of integers, and of the silence after it.
    struct words {
        std::uint64_t hash = 14695981039346656037ull; ///< every word of the programme's output, FNV-1a
        std::size_t   last = 0;                       ///< the last frame of silence with a word that is not 0
    };

    /// Half a second of noise at a quarter of full scale, half as loud on the right, then the bus's exact
    /// tail of silence and 64 callbacks more.
    words programme() {
        s_bus_q31.reset(s_memory_q31.state);
        words                            w;
        std::uint32_t                    seed = 0x9E3779B9u;
        std::array<std::int32_t, 64 * 2> in{};
        std::array<std::int32_t, 64 * 2> out{};
        for (std::size_t call = 0; call < 375; ++call) {
            for (std::size_t f = 0; f < 64; ++f) {
                seed ^= seed << 13u;
                seed ^= seed >> 17u;
                seed ^= seed << 5u;
                in[2 * f]     = static_cast<std::int32_t>(seed >> 2u) - 536870912; // [-2^29, 2^29)
                in[2 * f + 1] = in[2 * f] / 2;
            }
            callback(in, out);
            for (const std::int32_t v : out) {
                w.hash = (w.hash ^ static_cast<std::uint32_t>(v)) * 1099511628211ull;
            }
        }
        in                        = {};
        const std::size_t silence = s_bus_q31.tail_frames() + std::size_t{64} * 64;
        for (std::size_t at = 0; at < silence; at += 64) {
            callback(in, out);
            for (std::size_t k = 0; k < out.size(); ++k) {
                w.last = out[k] != 0 ? at + k / 2 + 1 : w.last;
            }
        }
        return w;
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

    // The bus of a q31 programme: the same levels, in both channels, and every band at unity as flat.
    const std::array<double, 3> shipped_q31 = levels_q31(middles);
    print("in fixed point, at half, one and twice their level", middles, shipped_q31);
    ok = all_near(shipped_q31, shipped, 0.001) && all_near(levels_q31(middles, 1), shipped, 0.001) && ok;

    // Integers from end to end, from a table: the same bits on every target, so one constant.
    const words made      = programme();
    const bool  same_bits = made.hash == 0x8114258c1eaa1115ull;
    std::printf("in fixed point, half a second of noise: checksum %016llx%s\n"
                "  the last word that is not 0 comes %u frames into the silence, of an exact tail of %u\n",
                static_cast<unsigned long long>(made.hash), same_bits ? ", every target's" : "",
                catenae::narrow<unsigned>(made.last), catenae::narrow<unsigned>(s_bus_q31.tail_frames()));
    ok = same_bits && made.last <= s_bus_q31.tail_frames() && ok;

    // ANCHOR: fixed_unity
    example::set_level<low>(s_bus_q31, catenae::one_q4_27);
    example::set_level<high>(s_bus_q31, catenae::one_q4_27);
    const std::array<double, 5> unity_q31 = levels_q31(hertz);
    // ANCHOR_END: fixed_unity
    print("in fixed point, every band at unity", hertz, unity_q31);
    ok = all_near(unity_q31, {}, 0.001) && ok;
    // And as flat at another pair of crossovers.
    ok = example::set_crossovers(s_bus_q31, 1500.0f, 8000.0f) && all_near(levels_q31(hertz), {}, 0.001) && ok;

    std::printf("CATENAE_EXAMPLE_DONE ok=%d\n", ok ? 1 : 0);
    return ok ? 0 : 1;
}
