// Copyright 2026 Timothy Place
//
// An independent checker's two threads over the real exchange (exchange_sketch.h) and the real
// revised stage (partitioned_fir_sketch2.h, mono, Hop 16, fade, spread or not). The control
// thread asks the helper for a slot, fills that slot's table with NaN, designs a response into
// it and posts it; the audio thread takes, sets, runs a call of 1 to Hop + 1 frames and, by the
// form, releases. The audio thread checks every output value against a convolver of its own
// (myconv.h), bit for bit: a table read after the control thread wrote it again, or while it
// writes, is NaN or another response's values. Built with the thread sanitizer it reports a race.
//
//   xthreads POSTS SLOTS FORM SPREAD FIRST   FORM 0 take, run, release if settled; 1 take, release, run (a mistake)
//                                            FIRST: the first generation (0, or near 2^32 so the count wraps)

#include <atomic>
#include <cinttypes>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <thread>
#include <vector>

#include "exchange_sketch.h"
#include "myconv.h"
#include "partitioned_fir_sketch2.h"

namespace {

    constexpr std::size_t k_hop  = 16;
    constexpr std::size_t k_most = 3;

    using bin_t = mine::bin<float>;

    template <std::size_t Spread>
    using stage_of = sketch2::partitioned_fir<float, 1, 1, k_hop, Spread, sketch2::exchange::fade>;

    template <std::size_t Spread>
    struct posted {
        typename stage_of<Spread>::design_type design;
        std::uint32_t                          id;
    };

} // namespace

namespace catenae {

    template <std::size_t Spread>
    struct holds_view<posted<Spread>> : std::true_type {};

} // namespace catenae

namespace {

    // Response `id`: 1 to 3 partitions, by the id.
    std::vector<float> taps_of(std::uint32_t id) {
        mine::numbers      from(id * 2654435761ull + 17);
        std::vector<float> t(1 + from.below(k_most * k_hop));
        for (float& v : t) {
            v = static_cast<float>(from.sample() * 0.2);
        }
        return t;
    }

    template <std::size_t Spread, std::size_t Slots>
    int run(std::uint32_t posts, int form, std::uint32_t first) {
        using stage_t  = stage_of<Spread>;
        using design_t = typename stage_t::design_type;
        static std::array<std::array<bin_t, k_most * (k_hop + 1)>, Slots> tables; // the slots' tables
        static std::array<bin_t, k_most * (k_hop + 1)>                    table0; // the first design's, where it is in no slot
        static sketch::exchange<posted<Spread>>                           x;
        sketch::exchange_slots<Slots>                                     slots;

        auto design_into = [](bin_t* table, std::uint32_t id) {
            const std::vector<float> taps = taps_of(id);
            const auto spec = typename stage_t::spec_type{}.with_most_partitions(k_most).with_response(0, 0, taps);
            return *design_t::from_spec(spec, catenae::span<bin_t>(table, k_most * (k_hop + 1)),
                                        catenae::span<typename design_t::scratch_type, design_t::scratch_size>(nullptr, std::size_t{0}));
        };
        const bool elsewhere = form >= 10; // FORM + 10: the first design views no slot
        form %= 10;
        x.reset_at(first);
        const design_t first_design = design_into(elsewhere ? table0.data() : tables[0].data(), 0u);
        if (elsewhere) {
            slots.first_is_elsewhere();
        }
        else {
            slots.first_is(0, first);
        }

        std::atomic<bool>          done{false};
        std::atomic<std::uint32_t> last_posted{0};
        std::uint64_t              waits = 0;

        std::thread control([&]() {
            mine::numbers from(99);
            const float   nan = std::numeric_limits<float>::quiet_NaN();
            for (std::uint32_t id = 1; id <= posts; ++id) {
                std::size_t slot = slots.acquire(x);
                while (slot == slots.none) {
                    ++waits;
                    std::this_thread::yield();
                    slot = slots.acquire(x);
                }
                for (bin_t& b : tables[slot]) { // what a stale read would see
                    b = bin_t{nan, nan};
                }
                posted<Spread> p{design_into(tables[slot].data(), id), id};
                static_cast<void>(slots.post(x, slot, p));
                last_posted.store(id, std::memory_order_release);
                for (std::size_t n = from.below(4); n > 0; --n) {
                    std::this_thread::yield();
                }
            }
            done.store(true, std::memory_order_release);
        });

        // The audio thread: this one.
        stage_t            stage(first_design);
        std::vector<bin_t> ring(stage_t::backing_size_for(k_most));
        auto               st = std::make_unique<typename stage_t::state>();
        auto               ws = std::make_unique<typename stage_t::workspace>();
        stage.reset(*st, catenae::span<bin_t>(ring.data(), ring.size()));
        mine::convolver<float, 1, 1, k_hop> conv(k_most);
        mine::design<float, 1, 1, k_hop>    ref_cur  = mine::design_of<float, 1, 1, k_hop>({taps_of(0u)}, false);
        mine::design<float, 1, 1, k_hop>    ref_last = ref_cur;
        std::uint32_t                       cur = 0, last = 0;
        mine::numbers                       from(7);
        std::vector<float>                  gather(k_hop);
        std::size_t                         gathered = 0;
        std::uint64_t takes = 0, releases = 0, hops = 0, faded = 0, values = 0, differ = 0, not_a_number = 0, calls = 0, out_of_order = 0;
        bool          finishing = false;
        std::uint32_t settle    = 0;
        while (true) {
            std::uint32_t taken_id = cur;
            const bool    took     = x.take([&](const posted<Spread>& p) noexcept {
                stage.set_design(p.design);
                taken_id = p.id;
            });
            if (took) {
                ++takes;
                out_of_order += taken_id > cur ? 0u : 1u;
                cur     = taken_id;
                ref_cur = mine::design_of<float, 1, 1, k_hop>({taps_of(cur)}, false);
            }
            if (form == 1) { // the mistake: released before the faded hop is out
                x.release();
                ++releases;
            }
            const std::size_t n = 1 + from.below(k_hop + 1);
            float             in[k_hop + 1];
            float             out[2 * k_hop];
            for (std::size_t k = 0; k < n; ++k) {
                in[k] = static_cast<float>(from.sample() * 0.5);
            }
            const std::size_t room    = stage_t::outputs_for(*st, n);
            const std::size_t written = stage.run(*st, *ws, catenae::span<const float>(in, n), catenae::span<float>(out, room));
            ++calls;
            std::size_t at = 0;
            for (std::size_t k = 0; k < n; ++k) {
                gather[gathered] = in[k];
                if (++gathered == k_hop) {
                    gathered = 0;
                    conv.push(gather.data());
                    float want[k_hop];
                    if (last != cur) {
                        float now[k_hop];
                        conv.sum(ref_last, want);
                        conv.sum(ref_cur, now);
                        mine::fade(want, now, k_hop, 1);
                        ++faded;
                        last     = cur;
                        ref_last = ref_cur;
                    }
                    else {
                        conv.sum(ref_cur, want);
                    }
                    ++hops;
                    for (std::size_t j = 0; j < k_hop; ++j) {
                        const float got = at + j < written ? out[at + j] : 0.0f;
                        differ += mine::same_bits(got, want[j]) ? 0u : 1u;
                        not_a_number += got == got ? 0u : 1u;
                        ++values;
                    }
                    at += k_hop;
                }
            }
            differ += at == written ? 0u : 1u;
            if (form == 0 && stage.settled(*st)) {
                x.release();
                ++releases;
            }
            if (finishing) {
                if (++settle > 8) {
                    break;
                }
            }
            else if (done.load(std::memory_order_acquire) && cur == last_posted.load(std::memory_order_acquire)) {
                finishing = true;
            }
        }
        control.join();
        std::printf("%zu slots, Spread %zu, form %d, first table %s, first generation %u: %u posts, %" PRIu64 " takes, %" PRIu64
                    " calls, %" PRIu64 " hops (%" PRIu64 " faded), the control thread waited %" PRIu64 " times; posted() %u, "
                    "released() %u; %" PRIu64 " of %" PRIu64 " values differ, %" PRIu64 " not a number, %" PRIu64 " takes out of order\n",
                    Slots, Spread, form, elsewhere ? "elsewhere" : "slot 0", first, posts, takes, calls, hops, faded, waits, x.posted(),
                    x.released(), differ, values, not_a_number, out_of_order);
        const bool ok = differ == 0 && not_a_number == 0 && out_of_order == 0;
        std::printf("%s\n", ok ? "PASS" : "FAIL");
        return ok ? 0 : 1;
    }

} // namespace

int main(int argc, char** argv) {
    const std::uint32_t posts  = argc > 1 ? static_cast<std::uint32_t>(std::strtoul(argv[1], nullptr, 10)) : 20000u;
    const int           slots  = argc > 2 ? std::atoi(argv[2]) : 2;
    const int           form   = argc > 3 ? std::atoi(argv[3]) : 0;
    const int           spread = argc > 4 ? std::atoi(argv[4]) : 0;
    const std::uint32_t first  = argc > 5 ? static_cast<std::uint32_t>(std::strtoul(argv[5], nullptr, 10)) : 0u;
    if (slots == 2 && spread == 0) {
        return run<0, 2>(posts, form, first);
    }
    if (slots == 2 && spread == 7) {
        return run<7, 2>(posts, form, first);
    }
    if (slots == 3 && spread == 0) {
        return run<0, 3>(posts, form, first);
    }
    if (slots == 3 && spread == 7) {
        return run<7, 3>(posts, form, first);
    }
    if (slots == 4 && spread == 16) {
        return run<16, 4>(posts, form, first);
    }
    std::printf("no such configuration\n");
    return 2;
}
