// Throwaway (docs/sketches/caller_storage/audit): the lead's checks of the stage findings of the
// audit of 2026-12-16 (docs/audits/2026-12-16-caller-storage-design.md), over the sketch's stage
// as audited, delay_line_sketch_as_audited.h beside it (no patch). On the host, from the repository's root:
//
//   g++ -std=c++17 -O2 -ffp-contract=off -fno-exceptions -fno-rtti
//       -I docs/sketches/caller_storage -I include -I $BUILD/catenae/generated/include
//       docs/sketches/caller_storage/audit/lead_stage.cpp -o lead_stage
//
// where $BUILD is the sketch's host build (its README); and for the M33, the section `wrap`
// alone, as docs/sketches/caller_storage/audit/wrap_m33.sh builds and runs it.
//
// Sections: wrap (backing_size() on this target's size_t), smaller (a design of a smaller longest
// and the exact tail), waiting (the practical tail while M15's fourth design waits), split (where
// M15's waiting design is taken, by the caller's split), clamp (latency() under the boundary
// level's clamp), keys (Hermite's weights against Keys' cubic convolution at a = -1/2).
//
// Copyright 2026 Timothy Place

#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

#include "delay_line_sketch_as_audited.h"

CATENAE_BEGIN_NAMESPACE

void check_failed(check c) noexcept {
    std::printf("check failed: code %d\n", static_cast<int>(c));
    for (;;) {
    }
}

CATENAE_END_NAMESPACE

namespace {

    using sketch::delay_read;
    using H2   = sketch::delay_line<float, 2, delay_read::hermite>;
    using spec = sketch::delay_line_spec<float>;
    using ws_t = catenae::no_workspace;

    H2::design_type design_of(const spec& s) {
        auto d = H2::design_type::from_spec(s);
        if (!d.has_value()) {
            std::printf("from_spec refused\n");
            std::exit(1);
        }
        return d.value();
    }

    void run(const H2& h, H2::state& st, const float* in, float* out, std::size_t frames) {
        ws_t ws{};
        h.run(st, ws, catenae::span<const float>(in, frames * 2), catenae::span<float>(out, frames * 2));
    }

    /// Frames of `frames` zeros after which the output is never again non-zero over `look` more.
    void after_zeros(const H2& h, H2::state& st, std::size_t frames, std::size_t look) {
        std::vector<float> zin(2 * (frames + look), 0.0f), out(2 * (frames + look));
        run(h, st, zin.data(), out.data(), frames + look);
        float       last    = 0.0f;
        std::size_t nonzero = 0;
        std::size_t last_nz = 0;
        float       largest = 0.0f;
        for (std::size_t f = frames; f < frames + look; ++f) {
            const float v = std::fabs(out[2 * f]);
            if (v != 0.0f) {
                ++nonzero;
                last_nz = f;
                largest = v > largest ? v : largest;
            }
        }
        last = out[2 * (frames - 1)];
        std::printf(
            "  the tail's last frame %.5f; after it, %zu frames not zero, the largest %.5f, the last %zu frames after the tail began\n",
            last, nonzero, largest, last_nz);
    }

    void wrap() {
        std::printf("wrap: sizeof(size_t) %u\n", static_cast<unsigned>(sizeof(std::size_t)));
        for (std::uint32_t ch : {2u, 8u}) {
            // the smallest longest whose (longest + reach) * Ch passes SIZE_MAX, where it can
            const std::uint64_t limit = static_cast<std::uint64_t>(SIZE_MAX);
            const std::uint64_t least = (limit + 1) / ch - 3;
            if (least <= 0xFFFFFFFFull - 3) {
                std::printf("  %u channels: the least longest that wraps %llu frames, %.2f hours at 48 kHz\n", ch,
                            static_cast<unsigned long long>(least), static_cast<double>(least) / 48000.0 / 3600.0);
            }
            else {
                std::printf("  %u channels: no longest the designer accepts wraps\n", ch);
            }
        }
        const H2 h(design_of(spec{100u, 0.37f, 0x80000000u, 64u}));
        std::printf("  longest 2^31, stereo, Hermite: from_spec accepted, backing_size() %llu\n",
                    static_cast<unsigned long long>(h.backing_size()));
        if (sizeof(std::size_t) == 4) {
            struct {
                float line[6];
                float guard[16];
            } static m;
            for (float& g : m.guard) {
                g = 7.0f;
            }
            std::printf("  the chain's check, size >= backing_size(), over 6 values: %s\n",
                        6u >= h.backing_size() ? "passes" : "refuses");
            H2::state st{};
            h.reset(st, catenae::span<float>(m.line, 6));
            std::printf("  the state's line %u frames, over a backing of 3\n", static_cast<unsigned>(st.length));
            float in[8] = {1, 1, 1, 1, 1, 1, 1, 1};
            float out[8];
            for (int f = 0; f < 4; ++f) {
                run(h, st, in + 2 * f, out + 2 * f, 1);
            }
            std::size_t hit = 0;
            for (float g : m.guard) {
                hit += g != 7.0f ? 1u : 0u;
            }
            std::printf("  after 4 frames, values past the backing written: %lu\n", static_cast<unsigned long>(hit));
        }
    }

    void smaller() {
        std::printf(
            "smaller: bound at longest 1000, time 900; ones for 2000 frames; then longest 10, time 5, fade 4096\n");
        const H2           a(design_of(spec{900u, 0.0f, 1000u, 0u}));
        std::vector<float> backing(a.backing_size());
        H2::state          st{};
        a.reset(st, catenae::span<float>(backing));
        std::vector<float> ones(2 * 2000, 1.0f), out(2 * 2000);
        run(a, st, ones.data(), out.data(), 2000);
        H2 b = a;
        b.set_design(design_of(spec{5u, 0.0f, 10u, 4096u}));
        std::printf("  tail_frames() %zu, practical_tail_frames() %zu, flush_residue() %g\n", b.tail_frames(),
                    b.practical_tail_frames(), static_cast<double>(H2::flush_residue()));
        after_zeros(b, st, b.tail_frames(), 8192);
    }

    void waiting() {
        std::printf("waiting: bound at 4000, time 3000; ones for 4000 frames; time 1000 fade 6000 (10 frames), "
                    "time 500 fade 6000 (10 frames), then time 10 fade 0, which waits\n");
        H2                 h(design_of(spec{3000u, 0.0f, 4000u, 0u}));
        std::vector<float> backing(h.backing_size());
        H2::state          st{};
        h.reset(st, catenae::span<float>(backing));
        std::vector<float> ones(2 * 4000, 1.0f), out(2 * 4000);
        run(h, st, ones.data(), out.data(), 4000);
        h.set_design(design_of(spec{1000u, 0.0f, 4000u, 6000u}));
        run(h, st, ones.data(), out.data(), 10);
        h.set_design(design_of(spec{500u, 0.0f, 4000u, 6000u}));
        run(h, st, ones.data(), out.data(), 10);
        h.set_design(design_of(spec{10u, 0.0f, 4000u, 0u}));
        std::printf("  phase %u (2: three reads); practical_tail_frames() %zu, tail_frames() %zu\n", st.phase,
                    h.practical_tail_frames(), h.tail_frames());
        after_zeros(h, st, h.practical_tail_frames(), 12000);
    }

    /// One run of 2048 frames of noise with the designs set at frames 256, 512 and 528, the caller's
    /// calls given by `calls`; returns the output and the frame where the fourth design is taken.
    std::vector<float> split_run(const std::vector<std::size_t>& calls, std::size_t& taken) {
        const H2::design_type d_a = design_of(spec{30u, 0.25f, 100u, 0u});
        const H2::design_type d_b = design_of(spec{60u, 0.5f, 100u, 1000u});
        const H2::design_type d_c = design_of(spec{80u, 0.75f, 100u, 100u});
        const H2::design_type d_d = design_of(spec{20u, 0.125f, 100u, 50u});
        H2                    h(d_a);
        std::vector<float>    backing(h.backing_size());
        H2::state             st{};
        h.reset(st, catenae::span<float>(backing));
        std::uint32_t      seed = 11u;
        std::vector<float> in(2 * 2048), out(2 * 2048);
        for (float& v : in) {
            seed = seed * 1664525u + 1013904223u;
            v    = static_cast<float>(static_cast<double>(seed >> 8) / 8388608.0 - 1.0) * 0.5f;
        }
        std::size_t at = 0;
        taken          = 0;
        for (std::size_t n : calls) {
            if (at == 256) {
                h.set_design(d_b);
            }
            if (at == 512) {
                h.set_design(d_c);
            }
            if (at == 528) {
                h.set_design(d_d);
            }
            const bool was_waiting = at >= 528 && taken == 0;
            run(h, st, in.data() + 2 * at, out.data() + 2 * at, n);
            if (was_waiting && (st.reads[0].frames == 20u || st.reads[1].frames == 20u) && taken == 0) {
                taken = at; // the call's top, where take_design ran
            }
            at += n;
        }
        return out;
    }

    void split() {
        std::printf("split: designs set at frames 256 (two reads, fade 1000), 512 (a third, fade 100) and 528 "
                    "(a fourth, fade 50, which waits); the third fade ends at frame 612\n");
        std::vector<std::size_t> by16(2048 / 16, 16);
        std::vector<std::size_t> coarse = {256, 256, 16, 1024, 496};
        std::size_t              t16    = 0;
        std::size_t              tc     = 0;
        const auto               a      = split_run(by16, t16);
        const auto               b      = split_run(coarse, tc);
        std::size_t              differ = 0;
        std::size_t              first  = 0;
        for (std::size_t f = 0; f < 2048; ++f) {
            if (std::memcmp(&a[2 * f], &b[2 * f], 2 * sizeof(float)) != 0) {
                first = differ == 0 ? f : first;
                ++differ;
            }
        }
        std::printf("  calls of 16: the fourth taken at frame %zu; calls of 256, 256, 16, 1024, 496: at frame %zu\n",
                    t16, tc);
        std::printf("  %zu of 2048 frames differ between the two splits, the first at frame %zu\n", differ, first);
    }

    void clamp() {
        std::printf("clamp: bound at longest 1000; then a design of longest 2000, time 2000, fade 0; an impulse\n");
        H2                 h(design_of(spec{10u, 0.0f, 1000u, 0u}));
        std::vector<float> backing(h.backing_size());
        H2::state          st{};
        h.reset(st, catenae::span<float>(backing));
        h.set_design(design_of(spec{2000u, 0.0f, 2000u, 0u}));
        std::vector<float> in(2 * 4000, 0.0f), out(2 * 4000);
        in[0] = 1.0f;
        run(h, st, in.data(), out.data(), 4000);
        std::size_t at = 0;
        for (std::size_t f = 0; f < 4000; ++f) {
            if (out[2 * f] != 0.0f) {
                at = f;
                break;
            }
        }
        std::printf("  latency() %.1f frames; the impulse leaves %zu frames late; tail_frames() %zu\n",
                    static_cast<double>(h.latency().nominal), at, h.tail_frames());
    }

    double keys(double x, double a) {
        x = std::fabs(x);
        if (x <= 1.0) {
            return (a + 2.0) * x * x * x - (a + 3.0) * x * x + 1.0;
        }
        if (x < 2.0) {
            return a * x * x * x - 5.0 * a * x * x + 8.0 * a * x - 4.0 * a;
        }
        return 0.0;
    }

    void keys() {
        // The read at d + f takes x[n-d-2], x[n-d-1], x[n-d], x[n-d+1], at distances 2 - f, 1 - f, f
        // and 1 + f from the point read.
        double worst = 0.0;
        for (int i = 0; i < 1000; ++i) {
            const double f    = i / 1000.0;
            const auto   w    = sketch::weights_of<double, delay_read::hermite>(0u, f).w;
            const double k[4] = {keys(2.0 - f, -0.5), keys(1.0 - f, -0.5), keys(f, -0.5), keys(1.0 + f, -0.5)};
            for (int j = 0; j < 4; ++j) {
                worst = std::fmax(worst, std::fabs(w[static_cast<std::size_t>(j)] - k[j]));
            }
        }
        std::printf("keys: the sketch's Hermite weights against Keys' kernel at a = -1/2, 1000 fractions in double: "
                    "largest difference %.3g\n",
                    worst);
    }

} // namespace

int main(int argc, char** argv) {
    const char* which = argc > 1 ? argv[1] : "all";
    const bool  all   = std::strcmp(which, "all") == 0;
    if (all || std::strcmp(which, "wrap") == 0) {
        wrap();
    }
    if (sizeof(std::size_t) == 4) {
        return 0;
    }
    if (all || std::strcmp(which, "smaller") == 0) {
        smaller();
    }
    if (all || std::strcmp(which, "waiting") == 0) {
        waiting();
    }
    if (all || std::strcmp(which, "split") == 0) {
        split();
    }
    if (all || std::strcmp(which, "clamp") == 0) {
        clamp();
    }
    if (all || std::strcmp(which, "keys") == 0) {
        keys();
    }
    return 0;
}
