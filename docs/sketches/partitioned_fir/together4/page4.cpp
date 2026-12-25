// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir/together4): a host's two sides as the guide's page would
// show them, over the library of today: a stereo convolver in a chain, its response replaced while
// the stream runs. The lines between the marks are the page's; README.md counts them. main() runs
// the two on two threads, then checks that what comes out last is the last response's own output.

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>
#include <vector>

#include "catenae/chain.h"
#include "catenae/gain.h"
#include "catenae/steady.h"
#include "exchange4.h"
#include "partitioned_fir_sketch4.h"

using sketch4::partitioned_fir;

// [setup]
using convolver = partitioned_fir<float, 2, 2, 256>; // a new response steps; change::fade fades
using held      = catenae::steady<convolver>;
using design    = convolver::design_type;

constexpr std::size_t longest_response = 24000; // taps a path: half a second at 48 kHz
constexpr design      silence          = *design::silence(longest_response);

static auto s_chain = catenae::gain<float, 2>(0.5f, 0u) | catenae::steady{convolver(silence)};
static catenae::memory_of<decltype(s_chain)>                                    s_memory;
static std::array<design::bin_type, design::backing_size_for(longest_response)> s_ring;
static std::array<design::bin_type, design::table_size_for({longest_response, longest_response,
                                                            longest_response, longest_response})>
                                  s_tables[2];
static sketch4::exchange<design>  s_designs; // between the two threads
static sketch4::exchange_slots<2> s_slots;   // the control thread's

void start() {
    s_chain.reset(s_memory.state, catenae::backing<convolver>(s_ring));
    s_slots.reset(s_designs, s_slots.elsewhere); // the first design views neither table
}
// [setup end]

// [audio]
std::size_t audio(catenae::span<const float> in, catenae::span<float> out) noexcept {
    convolver&  stage = catenae::stage<held>(s_chain).inner();
    const auto& state = held::inner_state(s_chain.stage_state<held>(s_memory.state));
    s_designs.take_into(stage, state);
    return s_chain.process(s_memory, in, out);
}
// [audio end]

// [control]
bool can_load() noexcept { // where not, both tables are in use: ask again later
    return s_slots.writable_slot(s_designs) != s_slots.none;
}

catenae::expected<design, catenae::status> load(const design::spec_type& responses) noexcept {
    const std::size_t slot = s_slots.writable_slot(s_designs); // one, since can_load() said so
    const auto        made =
        design::from_spec(responses.with_longest_taps(longest_response), s_tables[slot]);
    if (made) {
        s_slots.post(s_designs, slot, *made);
    }
    return made;
}

void unload() noexcept {
    s_slots.post(s_designs, s_slots.elsewhere, silence);
}
// [control end]


int main() {
    constexpr std::size_t           frames = 64;
    std::vector<std::vector<float>> taps(5);
    for (std::size_t r = 0; r < taps.size(); ++r) {
        taps[r].resize(1000 + 5000 * r);
        float v = 0.5f;
        for (std::size_t n = 0; n < taps[r].size(); ++n) {
            taps[r][n] = n % (r + 2) == 0 ? v : -0.3f * v;
            v *= 0.999f;
        }
    }
    const auto spec = [&](std::size_t r) {
        return design::spec_type{}.with_response(0, 0, taps[r]).with_response(1, 1, taps[r]);
    };
    const auto input = [](std::size_t call, std::vector<float>& in) {
        for (std::size_t n = 0; n < in.size(); ++n) {
            in[n] = static_cast<float>((call * 131 + n * 37) % 101) / 101.0f - 0.5f;
        }
    };
    constexpr std::size_t after = 200; // calls after the last design is posted
    start();
    std::atomic<bool>  loaded{false};
    std::vector<float> last;
    std::size_t        calls = 0;
    std::thread        stream([&] {
        std::vector<float> in(2 * frames), out(2 * frames);
        std::size_t        left = after;
        while (left != 0) {
            left -= loaded.load(std::memory_order_relaxed) ? 1u : 0u;
            input(calls++, in);
            audio(in, out);
        }
        last = out;
    });
    std::size_t        refused = 0;
    for (std::size_t n = 0; n < 1000; ++n) {
        if (n % 9 == 8) {
            unload();
        }
        while (!can_load()) {
            ++refused;
            std::this_thread::yield();
        }
        if (!load(spec(n % taps.size()))) {
            std::printf("a response was refused\n");
            std::exit(1);
        }
    }
    loaded.store(true, std::memory_order_relaxed);
    stream.join();

    // The last response alone, over the same input.
    static std::array<design::bin_type, sizeof s_tables[0] / sizeof(design::bin_type)> table;
    const auto                                                                         made =
        design::from_spec(spec(999 % taps.size()).with_longest_taps(longest_response), table);
    auto alone = catenae::gain<float, 2>(0.5f, 0u) | catenae::steady{convolver(*made)};
    static catenae::memory_of<decltype(alone)> memory;
    std::vector<design::bin_type>              ring(design::backing_size_for(longest_response));
    alone.reset(memory.state, catenae::backing<convolver>(ring));
    std::vector<float> in(2 * frames), out(2 * frames);
    for (std::size_t c = 0; c < calls; ++c) {
        input(c, in);
        static_cast<void>(alone.process(memory, in, out));
    }
    const bool same = std::memcmp(out.data(), last.data(), out.size() * sizeof(float)) == 0;
    std::printf("%s  1,000 responses loaded, no table free %zu times, %zu callbacks; the last "
                "callback is the last response's own output\n",
                same ? "PASS" : "FAIL", refused, calls);
    return same ? 0 : 1;
}
