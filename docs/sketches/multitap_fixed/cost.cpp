// cost: what the held step costs catenae::feedback_delay while it glides, counted by callgrind.
// Throwaway evidence for docs/design/taps.md section 5 (H17).
//
// Copyright 2026 Timothy Place
//
//   valgrind --tool=callgrind --toggle-collect=mtf_counted --callgrind-out-file=/dev/null cost_head q31 hermite long
//
// One source, built against the tree's headers and against a copy of them with held_step.patch
// applied (build.sh), with the ratchet's flags, -O3 -DNDEBUG. Two workloads, each 128,000 frames and
// every one of them gliding, which is what callgrind counts (mtf_counted): a feedback delay of one
// channel at its default chunk, feedback and mix, a longest time of 48,000 frames, at rest at 9,000
// frames, and then
//
//   long    a design at 1,000 and a quarter frames with a glide of 48,000 frames (sigma 11), and 2,000
//           calls of 64 frames;
//   short   16,000 calls of 8 frames, each with a new design, 1,000 and a quarter frames and 9,000 by
//           turns, at a glide of 7 frames (sigma -2, the step's other branch: a speed of fewer than 32
//           fraction bits), so that each call takes a design up at an equal sigma and glides throughout.
//
// It prints the output's FNV-1a checksum, the same from every build, and whether the stage still
// glides at the end.

#include <cinttypes>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "catenae/feedback_delay.h"

CATENAE_BEGIN_NAMESPACE

void check_failed(check code) noexcept {
    std::fprintf(stderr, "cost: check %u failed\n", static_cast<unsigned>(code));
    std::abort();
}

CATENAE_END_NAMESPACE

namespace {

namespace cat = catenae;

std::size_t k_calls  = 2000;
std::size_t k_frames = 64;
bool        k_short  = false;

template <typename S, cat::delay_read Read>
struct work {
    using stage_type = cat::feedback_delay<S, 1, Read>;
    using value_type = cat::storage_t<S>;

    static inline std::vector<value_type>         line;
    static inline std::vector<value_type>         in;
    static inline std::vector<value_type>         out;
    static inline typename stage_type::state      state{};
    static inline typename stage_type::workspace  ws{};
    static inline const stage_type*               stage  = nullptr;
    static inline const stage_type*               second = nullptr;

    static stage_type made(std::uint32_t frames, std::uint32_t fraction, std::uint32_t glide) {
        cat::feedback_delay_spec<S> spec{};
        spec.frames         = frames;
        spec.fraction       = Read == cat::delay_read::truncated ? 0u : fraction;
        spec.longest_frames = 48000;
        spec.glide_frames   = glide;
        const auto s        = stage_type::from_spec(spec);
        if (!s.has_value()) {
            std::fprintf(stderr, "cost: the designer refused the workload\n");
            std::exit(2);
        }
        return *s;
    }

    static void prepare() {
        static stage_type at_rest = made(9000, 0, 0);
        static stage_type gliding = made(1000, 0x40000000u, k_short ? 7 : 48000);
        static stage_type back    = made(9000, 0, k_short ? 7 : 48000);
        line.assign(at_rest.backing_size(), value_type{});
        in.resize(k_calls * k_frames);
        out.assign(k_calls * k_frames, value_type{});
        std::uint32_t lcg = 12345;
        for (value_type& v : in) {
            lcg = (lcg * 1664525u) + 1013904223u;
            v   = static_cast<value_type>(static_cast<std::int32_t>(lcg) >> (32 - (8 * static_cast<int>(sizeof(value_type))) + 2));
        }
        at_rest.reset(state, cat::span<value_type>(line));
        for (std::size_t c = 0; c < 200; ++c) { // fill some of the line at rest, not counted
            at_rest.run(state, ws, cat::span<const value_type>(in.data() + (c * k_frames), k_frames),
                        cat::span<value_type>(out.data() + (c * k_frames), k_frames));
        }
        stage  = &gliding;
        second = k_short ? &back : &gliding;
    }

    static void run() {
        for (std::size_t c = 0; c < k_calls; ++c) {
            ((c & 1u) != 0u ? second : stage)
                ->run(state, ws, cat::span<const value_type>(in.data() + (c * k_frames), k_frames),
                       cat::span<value_type>(out.data() + (c * k_frames), k_frames));
        }
    }

    static void report(const char* format, const char* read) {
        std::uint64_t h = 0xcbf29ce484222325u;
        for (const value_type v : out) {
            const auto u = static_cast<std::uint32_t>(std::int32_t{v});
            for (unsigned k = 0; k < 4u; ++k) {
                h ^= (u >> (8u * k)) & 0xFFu;
                h *= 0x100000001b3u;
            }
        }
        std::printf("%s %s %s: %zu frames, checksum %016" PRIx64 ", gliding at the end %u, the point %.3f frames\n", format,
                    read, k_short ? "short" : "long", k_calls * k_frames, h, state.gliding,
                    static_cast<double>(state.position) / 4294967296.0);
    }
};

} // namespace

extern "C" __attribute__((noinline)) void mtf_counted(void (*go)()) {
    go();
}

template <typename S>
int with_read(const char* format, const char* read) {
    using cat::delay_read;
    if (std::strcmp(read, "truncated") == 0) {
        work<S, delay_read::truncated>::prepare();
        mtf_counted(&work<S, delay_read::truncated>::run);
        work<S, delay_read::truncated>::report(format, read);
    }
    else if (std::strcmp(read, "linear") == 0) {
        work<S, delay_read::linear>::prepare();
        mtf_counted(&work<S, delay_read::linear>::run);
        work<S, delay_read::linear>::report(format, read);
    }
    else if (std::strcmp(read, "hermite") == 0) {
        work<S, delay_read::hermite>::prepare();
        mtf_counted(&work<S, delay_read::hermite>::run);
        work<S, delay_read::hermite>::report(format, read);
    }
    else {
        return 2;
    }
    return 0;
}

int main(int argc, char** argv) {
    const char* format = argc > 1 ? argv[1] : "q31";
    const char* read   = argc > 2 ? argv[2] : "hermite";
    if (argc > 3 && std::strcmp(argv[3], "short") == 0) {
        k_short  = true;
        k_calls  = 16000;
        k_frames = 8;
    }
    if (std::strcmp(format, "q31") == 0) {
        return with_read<cat::q31>(format, read);
    }
    if (std::strcmp(format, "q15") == 0) {
        return with_read<cat::q15>(format, read);
    }
    if (std::strcmp(format, "q4_27") == 0) {
        return with_read<cat::q4_27>(format, read);
    }
    std::fprintf(stderr, "cost q15|q31|q4_27 truncated|linear|hermite [long|short]\n");
    return 2;
}
