// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir/together4): how fast designs pass and how soon one is
// heard, on one thread, over the fourth sketch's stage and the exchange, Hop 256.
//
//   turns4 1   1,000 designs, one ready ahead of every callback of 64 frames, 2 slots and 3: the
//              callbacks until the last has settled, the most turns in a row that found no slot,
//              how many designs a hop was made of, with take_into() before the run, and before and
//              after it. The draft counts to the eighth callback in which the last has settled,
//              seven more than here.
//   turns4 2   the same by the length of a callback, from 32 frames to two hops and a half: with
//              take_into() before the run, through two slots and three, and before and after it,
//              through two.
//   turns4 3   one design posted with nothing else going on, ahead of each of a hop's four
//              callbacks: the first output frame that is not the old design's, counted from the
//              frame the design was set at; the callback that writes it, 1 the one the design was
//              posted ahead of; and the callbacks until the old table's slot may be written.
//
// Every run of 1 and 2 is replayed (together4.h), and its values are compared by their bits.

#include "together4.h"

namespace {

    using namespace together4;

    int g_fails = 0;

    template <change Change, take_up When, std::size_t N, form Form>
    void rate(const char* rule, std::size_t call) {
        using rig       = bare<convolver<256, Change, When>>;
        const result r  = run_turns<rig, N, Form, false>(1000, call, When);
        const bool   ok = r.done && r.posted == 1000u && r.bits.unlike == 0u;
        g_fails += ok ? 0 : 1;
        std::printf(
            "%s  %-17s callbacks of %3zu, %zu slots, %-13s %6llu callbacks, %llu waited "
            "at most, %4llu set, %4llu heard, %llu values unlike\n",
            ok ? "PASS" : "FAIL", rule, call, N, Form == form::both ? "before, after" : "before",
            static_cast<unsigned long long>(r.callbacks), static_cast<unsigned long long>(r.waited),
            static_cast<unsigned long long>(r.taken), static_cast<unsigned long long>(r.heard),
            static_cast<unsigned long long>(r.bits.unlike));
        std::fflush(stdout);
    }

    template <change Change, take_up When>
    void rates(const char* rule) {
        rate<Change, When, 2, form::once>(rule, 64);
        rate<Change, When, 3, form::once>(rule, 64);
        rate<Change, When, 2, form::both>(rule, 64);
        rate<Change, When, 3, form::both>(rule, 64);
    }

    template <change Change, take_up When>
    void lengths(const char* rule) {
        for (const std::size_t call :
             {std::size_t{640}, std::size_t{512}, std::size_t{256}, std::size_t{192},
              std::size_t{128}, std::size_t{64}, std::size_t{32}}) {
            rate<Change, When, 2, form::once>(rule, call);
            rate<Change, When, 2, form::both>(rule, call);
            rate<Change, When, 3, form::once>(rule, call);
        }
    }

    template <change Change, take_up When>
    void one(const char* rule) {
        using stage                = convolver<256, Change, When>;
        using design               = typename stage::design_type;
        constexpr std::size_t call = 64;
        constexpr std::size_t from = 12 * 4; // callbacks before the post's hop
        for (std::size_t phase = 0; phase < 4; ++phase) {
            sketch4::exchange<design> through;
            control_side<design, 2>   control(through);
            bare<stage>               rig(control.first());
            taken_by_hand<design>     kept;
            run_log                   log;
            std::size_t               written_in = 0, first = 0, free_in = 0;
            for (std::size_t c = 0; c < from + 24; ++c) {
                const std::size_t since = c >= from + phase ? c - from - phase : 0;
                if (c == from + phase) {
                    control.post(16, false);
                }
                else if (c > from + phase && free_in == 0 && control.post(32, false)) {
                    free_in = since; // a slot found ahead of the callback after `since` of them
                    break;           // nothing more is asked of the run
                }
                callback<form::once>(rig, through, kept, call, log, [] {});
            }
            // Again, no slot asked for, until the first value that is not the old design's.
            sketch4::exchange<design> again, unused;
            control_side<design, 2>   second(again);
            bare<stage>               next(second.first());
            run_log                   heard, plain;
            bare<stage>               still(second.first());
            for (std::size_t c = 0; written_in == 0 && c < from + 24; ++c) {
                if (c == from + phase) {
                    second.post(16, false);
                }
                callback<form::once>(next, again, kept, call, heard, [] {});
                callback<form::once>(still, unused, kept, call, plain, [] {});
                for (std::size_t n = 0; written_in == 0 && n < heard.out.size(); ++n) {
                    if (std::memcmp(&heard.out[n], &plain.out[n], sizeof(float)) != 0) {
                        first      = n / k_ch;
                        written_in = c - from - phase + 1;
                    }
                }
            }
            const auto set_at = static_cast<long>((from + phase) * call);
            std::printf("  %-17s posted ahead of callback %zu of a hop: first heard at frame "
                        "%+4ld, written in callback %zu; the old slot free after %zu\n",
                        rule, phase + 1, static_cast<long>(first) - set_at, written_in, free_in);
        }
    }

} // namespace


int main(int argc, char** argv) {
    const int only = argc > 1 ? std::atoi(argv[1]) : 0;
    if (only == 0 || only == 1) {
        std::printf("1. 1,000 designs, Hop 256 in callbacks of 64\n");
        rates<change::step, take_up::next_hop>("next hop, step");
        rates<change::fade, take_up::next_hop>("next hop, fade");
        rates<change::step, take_up::first_frame>("first frame, step");
        rates<change::fade, take_up::first_frame>("first frame, fade");
    }
    if (only == 0 || only == 2) {
        std::printf("2. 1,000 designs by the length of a callback, Hop 256\n");
        lengths<change::step, take_up::next_hop>("next hop, step");
        lengths<change::fade, take_up::next_hop>("next hop, fade");
        lengths<change::step, take_up::first_frame>("first frame, step");
        lengths<change::fade, take_up::first_frame>("first frame, fade");
    }
    if (only == 0 || only == 3) {
        std::printf("3. One design, Hop 256 in callbacks of 64, two slots\n");
        one<change::step, take_up::next_hop>("next hop, step");
        one<change::fade, take_up::next_hop>("next hop, fade");
        one<change::step, take_up::first_frame>("first frame, step");
        one<change::fade, take_up::first_frame>("first frame, fade");
    }
    std::printf("%d FAIL\n", g_fails);
    return g_fails;
}
