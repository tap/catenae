//
// Copyright 2026 Timothy Place

// E4, step 2 of the third-band exploration (README.md beside this file): what the library's own
// fixed-point half-bands and their section arithmetic write, for fixed_model.py to reproduce bit
// for bit with its model at two guard bits. Throwaway evidence: it reaches into catenae::detail on
// purpose, to print the sections past their word, where no stage can be driven.
//
// It prints, one value a line:
//   - `iir_down2` and `iir_up2` in q15 and q31, one channel, at economy and transparent (design
//     divisor 1) and at economy, divisor 2: every output and then every joint of the final state,
//     for 6000 input frames (2000 of full-range noise, 2000 of rail noise, 2000 of rails held for
//     random lengths);
//   - `allpass_arithmetic<int16_t>` and `<int32_t>`: `allpass1`, `output` and `output_mean2` on
//     20000 random words each, the whole word's range, so every wrap and saturation is exercised.
//
// Build and run, from the repository's root (S is a scratch directory; the build tree is a
// private one, and only the library and the handler are built):
//
//   S=/tmp/claude-0/s/355431293838/scratchpad/e4
//   cmake -S . -B $S/build -DCMAKE_BUILD_TYPE=Release
//   cmake --build $S/build --target catenae catenae_trap_handler -j4
//   c++ -std=c++17 -O2 -fno-exceptions -fno-rtti -ffp-contract=off -I include -I $S/build/generated/include
//       docs/sketches/third-band/fixed_model_check.cpp
//       $S/build/CMakeFiles/catenae_trap_handler.dir/src/handler/trap.cpp.o $S/build/libcatenae.a
//       -o $S/fixed_model_check                                   (one command, on one line)
//   $S/fixed_model_check > $S/library.txt
//
// Compare: fixed_model.py draws the same inputs from the same generator (lcg below), runs its
// model at G = 2 with the coefficients of include/catenae/iir_tables.h, and compares every line:
//
//   python3 docs/sketches/third-band/fixed_model.py --library $S/library.txt
//
// It prints the count of lines compared and of lines that differ, and exits 1 if any differs.

#include <cinttypes>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <vector>

#include "catenae/detail/iir_allpass.h"
#include "catenae/iir_halfband.h"
#include "catenae/profile.h"
#include "catenae/span.h"
#include "catenae/stage_traits.h"

namespace {

    /// Knuth's MMIX generator, its high word: fixed_model.py's `lcg` is the same.
    struct lcg {
        std::uint64_t s;

        std::uint32_t next() noexcept {
            s = s * 6364136223846793005u + 1442695040888963407u;
            return static_cast<std::uint32_t>(s >> 32u);
        }

        std::uint64_t next64() noexcept {
            const std::uint64_t hi = next();
            return (hi << 32u) | next();
        }
    };

    /// The word's bits as its signed type.
    template <typename T, typename U>
    T as_signed(U u) noexcept {
        return catenae::detail::twos_complement<T>(u);
    }

    /// A random word of V's width, the top bits of one draw.
    template <typename V>
    V word(lcg& g) noexcept {
        const std::uint32_t r = g.next();
        if (sizeof(V) == 2) {
            return static_cast<V>(as_signed<std::int16_t>(static_cast<std::uint16_t>(r >> 16u)));
        }
        return static_cast<V>(as_signed<std::int32_t>(r));
    }

    /// 6000 frames: noise, rail noise, rails held for 1 to 16 frames.
    template <typename V>
    std::vector<V> drive(std::uint64_t seed) {
        constexpr V    top    = std::numeric_limits<V>::max();
        constexpr V    bottom = std::numeric_limits<V>::min();
        lcg            g{seed};
        std::vector<V> x;
        for (int i = 0; i < 2000; ++i) {
            x.push_back(word<V>(g));
        }
        for (int i = 0; i < 2000; ++i) {
            x.push_back((g.next() >> 31u) != 0u ? bottom : top);
        }
        while (x.size() < 6000) {
            const std::uint32_t r     = g.next();
            const V             level = (r >> 31u) != 0u ? bottom : top;
            const std::size_t   run   = 1 + ((r >> 8u) & 15u);
            for (std::size_t i = 0; i < run && x.size() < 6000; ++i) {
                x.push_back(level);
            }
        }
        return x;
    }

    template <typename Stage>
    void run_stage(const char* name, std::uint64_t seed) {
        using v = typename Stage::input_port::value_type;
        const std::vector<v>      x = drive<v>(seed);
        const Stage               stage{};
        typename Stage::state     st{};
        typename Stage::workspace ws{};
        catenae::stage_traits<Stage>::reset(stage, st);
        std::vector<v>    y(Stage::outputs_from_rest(x.size()));
        std::size_t       made = 0;
        std::size_t       done = 0;
        const std::size_t step = 37; // a chunk no machine's period divides
        while (done < x.size()) {
            const std::size_t n    = x.size() - done < step ? x.size() - done : step;
            const std::size_t outs = Stage::outputs_for(st, n);
            made += stage.run(st, ws, catenae::span<const v>(x.data() + done, n),
                              catenae::span<v>(y.data() + made, outs));
            done += n;
        }
        std::printf("stage %s outputs %zu joints %zu\n", name, made, st.joints.size());
        for (std::size_t i = 0; i < made; ++i) {
            std::printf("%" PRId64 "\n", static_cast<std::int64_t>(y[i]));
        }
        for (const auto j : st.joints) {
            std::printf("%" PRId64 "\n", static_cast<std::int64_t>(j));
        }
    }

    template <typename S>
    void run_format(const char* format, std::uint64_t seed) {
        char name[64];
        std::snprintf(name, sizeof name, "down2 %s economy 1", format);
        run_stage<catenae::iir_down2<S, 1, catenae::economy, 1>>(name, seed + 1);
        std::snprintf(name, sizeof name, "up2 %s economy 1", format);
        run_stage<catenae::iir_up2<S, 1, catenae::economy, 1>>(name, seed + 2);
        std::snprintf(name, sizeof name, "down2 %s transparent 1", format);
        run_stage<catenae::iir_down2<S, 1, catenae::transparent, 1>>(name, seed + 3);
        std::snprintf(name, sizeof name, "up2 %s transparent 1", format);
        run_stage<catenae::iir_up2<S, 1, catenae::transparent, 1>>(name, seed + 4);
        std::snprintf(name, sizeof name, "down2 %s economy 2", format);
        run_stage<catenae::iir_down2<S, 1, catenae::economy, 2>>(name, seed + 5);
        std::snprintf(name, sizeof name, "up2 %s economy 2", format);
        run_stage<catenae::iir_up2<S, 1, catenae::economy, 2>>(name, seed + 6);
    }

    /// The sections on the whole word: allpass1(x, x1, y1, a), output(x) and output_mean2(x, x1)
    /// for random words, a coefficient in [0, 2^31).
    void run_sections() {
        using a15 = catenae::detail::allpass_arithmetic<std::int16_t>;
        using a31 = catenae::detail::allpass_arithmetic<std::int32_t>;
        constexpr int n = 20000;
        lcg           g{0x5eedu};
        std::printf("sections q15 %d\n", n);
        for (int i = 0; i < n; ++i) {
            const std::int32_t x  = as_signed<std::int32_t>(g.next());
            const std::int32_t x1 = as_signed<std::int32_t>(g.next());
            const std::int32_t y1 = as_signed<std::int32_t>(g.next());
            const std::int32_t a  = as_signed<std::int32_t>(g.next() >> 1u);
            std::printf("%" PRId64 " %" PRId64 " %" PRId64 "\n", static_cast<std::int64_t>(a15::allpass1(x, x1, y1, a)),
                        static_cast<std::int64_t>(a15::output(x)), static_cast<std::int64_t>(a15::output_mean2(x, x1)));
        }
        std::printf("sections q31 %d\n", n);
        for (int i = 0; i < n; ++i) {
            // Half the draws are whole words; the rest are below 2^62 in magnitude, where
            // output_mean2's sums fit, and that column is compared for those alone.
            const int          down = (i % 2 == 0) ? 0 : 1;
            const std::int64_t x    = catenae::detail::shift_right(as_signed<std::int64_t>(g.next64()), down);
            const std::int64_t x1   = catenae::detail::shift_right(as_signed<std::int64_t>(g.next64()), down);
            const std::int64_t y1   = catenae::detail::shift_right(as_signed<std::int64_t>(g.next64()), down);
            const std::int32_t a    = as_signed<std::int32_t>(g.next() >> 1u);
            std::printf("%" PRId64 " %" PRId64 " %" PRId64 "\n", a31::allpass1(x, x1, y1, a),
                        static_cast<std::int64_t>(a31::output(x)),
                        down != 0 ? static_cast<std::int64_t>(a31::output_mean2(x, x1)) : std::int64_t{0});
        }
    }

} // namespace

int main() {
    run_format<catenae::q15>("q15", 0x1500u);
    run_format<catenae::q31>("q31", 0x3100u);
    run_sections();
    return 0;
}
