/// @file limit_check.cpp
/// Throwaway (docs/sketches/midi): where a packet lands in a stage behind others that are not of
/// ratio 1 or that hold frames back, the Limit S72 asked this design to state (M26). Each chain
/// ends in an `offset` whose design the handler sets from 0 to 1, its input silence, so its output
/// is 0 until the frame the packet lands on and 1 from it. For every frame f of the buffer and for
/// three lengths of buffer, one packet is played at f after a buffer that fills the stages, and the
/// first output frame equal to 1, counted from the call's first output, is compared with f R, R the
/// rate ahead of the offset. Prints a line a chain, its input group, shortfall and quantum and the
/// largest distance seen, and exits 1 if any packet lands off f R.
//
// Copyright 2026 Timothy Place

#include <cstdio>
#include <cstdlib>
#include <vector>

#include "catenae/offset.h"
#include "catenae/resample.h"
#include "catenae/steady.h"
#include "midi_sketch.h"
#include "segmented_region.h"

namespace {

constexpr std::size_t k_cap = 8;

/// One chain's case: every buffer length, every frame of it. `R` the rate ahead of the offset, an
/// integer, and `I` the offset's index in the chain.
template <std::size_t I, std::size_t R, typename Chain>
int measure(const char* name, Chain proto) {
    using chain_t = Chain;
    std::size_t worst  = 0;
    std::size_t played = 0;
    bool        ok     = true;
    for (const std::size_t frames : {std::size_t{64}, std::size_t{37}, std::size_t{1}}) {
        for (std::size_t f = 0; f < frames; ++f) {
            chain_t                                 chain = proto;
            static catenae::memory_of<chain_t>      m{};
            m = catenae::memory_of<chain_t>{};
            chain.reset(m.state);
            const sketch::frame_clock clock{sketch::frame_clock::from_spec({2u, 1u, static_cast<std::uint32_t>(frames)}).value()};
            sketch::frame_clock_state        cst{};
            sketch::midi_queue<k_cap>::state qs{};
            const sketch::midi_queue<k_cap>  q{};
            sketch::sources<k_cap>           src{&clock, &cst, {&qs}, 0u};
            const std::vector<float> in(frames, 0.0f);
            std::vector<float>       out(chain_t::max_outputs_for(frames));
            // A first buffer with no packet, so that whatever the stages prime with is behind.
            for (int fill = 0; fill < 4; ++fill) {
                static_cast<void>(sketch::play(chain, m.state, m.workspace, in, out, src,
                                               static_cast<std::uint32_t>(2 * frames * static_cast<std::size_t>(fill)),
                                               [](const sketch::packet&, std::size_t) {}));
            }
            // The packet: read at the fourth buffer's start plus f frames, so it falls due at the
            // fifth buffer's frame f.
            const std::uint32_t ticks4 = static_cast<std::uint32_t>(2 * frames * 3);
            q.push(qs, sketch::stamped{sketch::packet{{0x40B00000u, 0u, 0u, 0u}},
                                       clock.stamp(cst, ticks4 + static_cast<std::uint32_t>(2 * f))});
            std::size_t at = frames;
            const std::size_t written =
                sketch::play(chain, m.state, m.workspace, in, out, src, static_cast<std::uint32_t>(2 * frames * 4),
                             [&](const sketch::packet&, std::size_t frame) {
                                 at = frame;
                                 catenae::apply_design<I>(chain, catenae::offset_design<float>{1.0f});
                             });
            std::size_t landed = written;
            for (std::size_t k = 0; k < written; ++k) {
                if (out[k] == 1.0f) {
                    landed = k;
                    break;
                }
            }
            ++played;
            if (at != f || src.late != 0u) {
                std::printf("FAIL %s: the packet for frame %zu was handled at %zu, %u late\n", name, f, at, src.late);
                ok = false;
                continue;
            }
            const std::size_t want = f * R;
            const std::size_t dist = landed > want ? landed - want : want - landed;
            worst = dist > worst ? dist : worst;
            if (dist != 0u) {
                std::printf("FAIL %s, buffers of %zu: frame %zu landed at %zu of %zu, not %zu\n", name, frames, f,
                            landed, written, want);
                ok = false;
            }
        }
    }
    std::printf("%-44s group %zu, shortfall %u/%u, quantum %zu: %zu packets, the largest distance from f R %zu frames\n",
                name, chain_t::input_group, chain_t::max_shortfall.up, chain_t::max_shortfall.down, chain_t::output_quantum,
                played, worst);
    return ok ? 0 : 1;
}

using off = catenae::offset<float, 1>;

} // namespace

int main() {
    const off zero{catenae::offset_design<float>{0.0f}};
    int       failed = 0;
    failed += measure<1, 2>("up2 | offset", catenae::up2<float, 1>{} | zero);
    failed += measure<1, 3>("up3 | offset", catenae::up3<float, 1>{} | zero);
    failed += measure<2, 1>("up2 | down2 | offset", catenae::up2<float, 1>{} | catenae::down2<float, 1>{} | zero);
    failed += measure<1, 1>("steady<segmented_region<16>> | offset",
                            catenae::steady<example::segmented_region<16>>{example::segmented_region<16>{}} | zero);
    failed += measure<2, 2>("up2 | segmented_region<2> | offset",
                            catenae::up2<float, 1>{} | example::segmented_region<2>{} | zero);
    failed += measure<2, 2>("up2 | steady<segmented_region<8>> | offset",
                            catenae::up2<float, 1>{} | catenae::steady<example::segmented_region<8>>{example::segmented_region<8>{}} | zero);
    std::printf("limit_check: %s\n", failed == 0 ? "every packet landed at f R" : "a packet landed elsewhere");
    return failed == 0 ? 0 : 1;
}
