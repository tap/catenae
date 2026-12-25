// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir/audit): the lead's checks of the audit's findings on
// one thread, over the third sketch's stage and exchange and the lead's own kernel
// (lead_kernel.cpp), taps, storage and reference. `lead NAME` runs one section; README.md says
// what each prints and which finding it stands behind.

#include <algorithm>
#include <cstdlib>
#include <string>

#include "lead.h"

namespace {

    using sketch3::change;

    template <std::size_t In, std::size_t Out, std::size_t Hop, std::size_t Spread = 0, change C = change::step>
    using stage_of = sketch3::partitioned_fir<float, In, Out, Hop, Spread, C>;

    using bin = catenae::complex<float>;

    template <typename V>
    catenae::span<const typename V::value_type> view(const V& v, std::size_t from, std::size_t n) {
        return catenae::span<const typename V::value_type>(v.data() + from, n);
    }

    template <typename V>
    catenae::span<typename V::value_type> view(V& v, std::size_t from, std::size_t n) {
        return catenae::span<typename V::value_type>(v.data() + from, n);
    }

    const char* word(change c) {
        return c == change::fade ? "fade" : "step";
    }


    // ---------------------------------------------------------------------------------------------
    // align: what a callback sums and completes when callbacks do not begin on a hop's first frame.
    // Ch by Ch paths of `partitions` partitions, callbacks of `Call` frames after one first call of
    // `phase` frames. A stage that fades is given another design before every hop begins.

    struct align_result {
        std::uint64_t worst_terms;          // the most terms a callback summed
        std::uint64_t worst_completing;     // the most terms a callback that completed a hop summed
        std::uint64_t worst_with_none;      // the most terms a callback that completed no hop summed
        std::uint64_t completing_and_older; // callbacks that completed a hop and summed older terms of the next
        std::uint64_t callbacks;
    };

    template <std::size_t Ch, std::size_t Hop, std::size_t Spread, change C, std::size_t Call>
    align_result align_run(std::size_t partitions, std::size_t phase, bool sets) {
        using stage_t  = stage_of<Ch, Ch, Hop, Spread, C>;
        using design_t = typename stage_t::design_type;
        const std::size_t               taps = partitions * Hop;
        std::vector<std::vector<float>> h;
        typename design_t::spec_type    spec[2]{};
        for (std::size_t d = 0; d < 2; ++d) {
            for (std::size_t p = 0; p < Ch * Ch; ++p) {
                h.push_back(lead::taps_of<float>(taps, 11 + 7 * d + p));
            }
        }
        std::array<std::size_t, Ch * Ch> lengths{};
        lengths.fill(taps);
        std::vector<bin> table[2];
        design_t*        design[2] = {nullptr, nullptr};
        std::vector<design_t> held;
        for (std::size_t d = 0; d < 2; ++d) {
            for (std::size_t i = 0; i < Ch; ++i) {
                for (std::size_t o = 0; o < Ch; ++o) {
                    spec[d] = spec[d].with_response(i, o, h[d * Ch * Ch + i * Ch + o]);
                }
            }
            spec[d] = spec[d].with_most_partitions(static_cast<std::uint32_t>(partitions));
            table[d].resize(design_t::table_size_for(lengths));
            held.push_back(lead::design_in<design_t>(spec[d], table[d]));
        }
        design[0] = &held[0];
        design[1] = &held[1];
        stage_t                                  stage(*design[0]);
        std::vector<bin>                         ring(stage.backing_size());
        std::vector<typename stage_t::state>     st(1);
        std::vector<typename stage_t::workspace> ws(1);
        stage.reset(st[0], ring);
        lead::noise        g(99);
        std::vector<float> in(Call * Ch);
        std::vector<float> out(stage_t::max_outputs_for(Call) * Ch + Hop * Ch);
        if (phase != 0) {
            for (std::size_t n = 0; n < phase * Ch; ++n) {
                in[n] = static_cast<float>(g.next() * 0.5);
            }
            static_cast<void>(stage.run(st[0], ws[0], view(in, 0, phase * Ch), out));
        }
        const std::size_t fill    = (partitions + 2) * Hop / Call + 1;
        const std::size_t counted = 64 * Hop / Call;
        std::size_t       which   = 0;
        align_result      r{0, 0, 0, 0, 0};
        for (std::size_t call = 0; call < fill + counted; ++call) {
            for (float& v : in) {
                v = static_cast<float>(g.next() * 0.5);
            }
            if (sets && (st[0].count == 0u || st[0].count + Call > Hop)) { // a hop begins in this callback
                which ^= 1u;
                stage.set_design(*design[which]);
            }
            const std::uint64_t before  = lead::terms();
            const std::uint32_t at      = st[0].count;
            const std::size_t   written = stage.run(st[0], ws[0], in, out);
            const std::uint64_t summed  = lead::terms() - before;
            if (call >= fill) {
                ++r.callbacks;
                r.worst_terms = std::max(r.worst_terms, summed);
                if (written != 0) {
                    r.worst_completing = std::max(r.worst_completing, summed);
                    r.completing_and_older += (at + Call > Hop && st[0].count != 0u) ? 1u : 0u;
                }
                else {
                    r.worst_with_none = std::max(r.worst_with_none, summed);
                }
            }
        }
        return r;
    }

    template <std::size_t Ch, std::size_t Spread, change C, std::size_t Call>
    void align_rows(const char* what, std::size_t partitions, bool sets, std::initializer_list<std::size_t> phases) {
        for (const std::size_t phase : phases) {
            const align_result r = align_run<Ch, 512, Spread, C, Call>(partitions, phase, sets);
            std::printf("%s, Hop 512, Spread %zu, %zu partitions a path, callbacks of %zu, the first %2zu frames into a "
                        "hop, %s%s: a callback sums %llu terms at most; one that completes a hop (%zu forward and %zu "
                        "inverse transforms%s) %llu at most; one that completes none %llu\n",
                        what, Spread, partitions, Call, phase, word(C), sets ? ", a design before every hop" : ", no design set",
                        static_cast<unsigned long long>(r.worst_terms), Ch, Ch, C == change::fade && sets ? ", twice the inverse" : "",
                        static_cast<unsigned long long>(r.worst_completing),
                        static_cast<unsigned long long>(r.worst_with_none));
        }
    }

    int align() {
        align_rows<1, 448, change::step, 64>("one path", 47, false, {0, 16, 32, 48, 63});
        align_rows<1, 448, change::fade, 64>("one path", 47, true, {0, 16, 32, 48, 63});
        align_rows<2, 448, change::step, 64>("true stereo", 47, false, {0, 32, 63});
        align_rows<2, 448, change::fade, 64>("true stereo", 47, true, {0, 32, 63});
        align_rows<1, 448, change::step, 64>("one path", 188, false, {0, 63});
        // A callback that does not divide the hop begins inside a hop of itself: 48 frames, 512 = 10 x 48 + 32.
        align_rows<1, 464, change::step, 48>("one path", 47, false, {0});
        align_rows<1, 464, change::fade, 48>("one path", 47, true, {0});
        return 0;
    }


    // ---------------------------------------------------------------------------------------------
    // states: section 7.4's callback (take_into, then the run), each side's calls in a legal order
    // on one thread, with four things a host can write that compile with no warning, and a sixth
    // row that is no mistake: the call of two states written out from the exchange's own release()
    // and take(), releasing only when both have settled. After every
    // callback the control side asks for a slot; the moment it is handed one, the program asks
    // whether the stage that runs, or a state that runs through it, still views that slot's table,
    // then writes that table not a number, as a designer about to write it would, and counts what
    // comes out.

    constexpr std::size_t k_hop  = 64;
    constexpr std::size_t k_call = 16;

    template <change C>
    struct rig {
        using stage_t  = stage_of<1, 1, k_hop, 0, C>;
        using design_t = typename stage_t::design_type;
        using state_t  = typename stage_t::state;

        std::vector<std::vector<float>>          taps;
        std::vector<bin>                         table[2];
        std::vector<bin>                         ring[2];
        std::vector<state_t>                     st;
        std::vector<typename stage_t::workspace> ws;
        sketch3::exchange<design_t>              designs;
        sketch3::exchange_slots<2>               slots;
        std::vector<float>                       in;
        std::vector<float>                       out;
        lead::noise                              g{5};

        rig()
        : st(2)
        , ws(1)
        , in(k_call)
        , out(2 * k_hop) {
            for (std::size_t d = 0; d < 3; ++d) {
                taps.push_back(lead::taps_of<float>(3 * k_hop, 40 + d, 0.2));
            }
            const std::array<std::size_t, 1> lengths{{3 * k_hop}};
            table[0].resize(design_t::table_size_for(lengths));
            table[1].resize(design_t::table_size_for(lengths));
        }

        design_t design(std::size_t which, std::size_t slot) {
            const auto spec = typename design_t::spec_type{}.with_response(0, 0, taps[which]).with_most_partitions(3);
            return lead::design_in<design_t>(spec, table[slot]);
        }

        bool reads(const state_t& s, std::size_t slot) const {
            // A stage that steps reads the design its hop began with until the hop is out; one that
            // fades reads it again as what the next fade is from, and the design a running fade is from.
            bool yes = s.to.table == table[slot].data();
            if constexpr (C == change::fade) {
                yes = yes || (s.fade.fading != 0u && s.fade.from.table == table[slot].data());
            }
            else {
                yes = yes && s.count != 0u;
            }
            return yes;
        }

        std::size_t not_numbers(const stage_t& stage, state_t& s, std::size_t frames) {
            std::size_t count = 0;
            for (std::size_t done = 0; done < frames; done += k_call) {
                for (float& v : in) {
                    v = static_cast<float>(g.next() * 0.5);
                }
                const std::size_t written = stage.run(s, ws[0], in, out);
                for (std::size_t n = 0; n < written; ++n) {
                    count += std::isnan(out[n]) ? 1u : 0u;
                }
            }
            return count;
        }

        void poison(std::size_t slot) {
            for (bin& b : table[slot]) {
                b = bin{std::nanf(""), std::nanf("")};
            }
        }
    };

    template <change C>
    void states_row(int mistake) {
        using rig_t    = rig<C>;
        using stage_t  = typename rig_t::stage_t;
        using design_t = typename rig_t::design_t;
        rig_t          r;
        const design_t a = r.design(0, 0); // the first design, in slot 0, which the helper believes at rest
        stage_t        stage(a);
        stage.reset(r.st[0], r.ring[0] = std::vector<bin>(stage.backing_size()));
        stage.reset(r.st[1], r.ring[1] = std::vector<bin>(stage.backing_size()));
        const bool two = mistake == 2 || mistake == 5;
        if (two) { // a second state through the one configuration, 24 frames ahead of the first
            std::vector<float> ahead(24, 0.25f);
            static_cast<void>(stage.run(r.st[1], r.ws[0], ahead, r.out));
        }
        const char* const what[6] = {
            "section 7.4's callback as written",
            "take_into on a copy of the stage ('auto stage = ...' where 'auto&' was meant)",
            "one configuration, two states 24 frames apart, take_into asked of the first state",
            "the caller's own take() whose callable looks and does not set, then take_into",
            "stage.set_design(first design) written directly once the second has settled, beside take_into",
            "one configuration, two states 24 frames apart, the call written out over both: release() only when both "
            "have settled, then take() into the stage",
        };
        bool        posted  = false;
        std::size_t handed  = r.slots.none;
        std::size_t at      = 0;
        bool        viewed  = false;
        const char* by      = "nothing";
        bool        direct   = false; // mistake 4: the direct set is made
        std::size_t back     = 0;     // and the callback it was made before
        std::size_t callback = 0;
        for (; callback < 64 && handed == r.slots.none; ++callback) {
            // The control side's turn: a slot, a design into it, a post.
            const std::size_t slot = r.slots.acquire(r.designs);
            if (slot != r.slots.none) {
                if (!posted) {
                    static_cast<void>(r.slots.post(r.designs, slot, r.design(1, slot)));
                    posted = true;
                }
                else if (mistake == 4 && !direct) { // slot 0 is free, rightly; now the host's audio thread sets A itself
                    stage.set_design(a);
                    direct = true;
                }
                else if (mistake != 4 || callback >= back + 8) {
                    handed = slot;
                    at     = callback;
                    break;
                }
                back = direct && back == 0 ? callback : back;
            }
            // The audio side's callback.
            if (mistake == 1) {
                auto copy = stage;
                static_cast<void>(r.designs.take_into(copy, r.st[0]));
            }
            else if (mistake == 3) {
                static_cast<void>(r.designs.take([](const design_t& arrived) noexcept { static_cast<void>(arrived.terms()); }));
                static_cast<void>(r.designs.take_into(stage, r.st[0]));
            }
            else if (mistake == 5) {
                if (stage.settled(r.st[0]) && stage.settled(r.st[1])) {
                    r.designs.release();
                }
                static_cast<void>(r.designs.take([&stage](const design_t& arrived) noexcept { stage.set_design(arrived); }));
            }
            else {
                static_cast<void>(r.designs.take_into(stage, r.st[0]));
            }
            for (float& v : r.in) {
                v = static_cast<float>(r.g.next() * 0.5);
            }
            static_cast<void>(stage.run(r.st[0], r.ws[0], r.in, r.out));
            if (two) {
                static_cast<void>(stage.run(r.st[1], r.ws[0], r.in, r.out));
            }
        }
        std::size_t spoiled = 0;
        if (handed != r.slots.none) {
            if (stage.design().data() == r.table[handed].data()) {
                viewed = true;
                by     = "the configuration";
            }
            if (r.reads(r.st[0], handed)) {
                viewed = true;
                by     = "the state asked";
            }
            if (two && r.reads(r.st[1], handed)) {
                viewed = true;
                by     = "the second state";
            }
            r.poison(handed);
            spoiled = r.not_numbers(stage, r.st[two ? 1 : 0], 3 * k_hop);
            if (mistake == 5) { // both states' outputs: the first's too
                spoiled += r.not_numbers(stage, r.st[0], 3 * k_hop);
            }
        }
        std::printf("%s, %s: ", word(C), what[mistake]);
        if (handed == r.slots.none) {
            std::printf("no slot handed out in 64 callbacks\n");
        }
        else {
            std::printf("before callback %zu the helper hands out slot %zu; still viewed by %s; written not a number there, "
                        "%zu of the next %zu values out are not numbers%s\n",
                        at, handed, by, spoiled, (mistake == 5 ? 6 : 3) * k_hop, viewed ? "" : " (sound)");
        }
    }

    int states() {
        for (int mistake = 0; mistake < 6; ++mistake) {
            states_row<change::step>(mistake);
            states_row<change::fade>(mistake);
        }
        return 0;
    }


    // ---------------------------------------------------------------------------------------------
    // repost: two responses held, A in slot 0 (the first) and B in slot 1; back to A by the
    // exchange's own post(), the call section 6.1 gives the control side, and by the helper's.

    int repost() {
        for (int by_helper = 0; by_helper < 2; ++by_helper) {
            using rig_t    = rig<change::fade>;
            using design_t = rig_t::design_t;
            rig_t          r;
            const design_t a = r.design(0, 0);
            rig_t::stage_t stage(a);
            stage.reset(r.st[0], r.ring[0] = std::vector<bin>(stage.backing_size()));
            const auto callbacks = [&](int n) {
                for (int k = 0; k < n; ++k) {
                    static_cast<void>(r.designs.take_into(stage, r.st[0]));
                    static_cast<void>(stage.run(r.st[0], r.ws[0], r.in, r.out));
                }
            };
            const std::size_t   first = r.slots.acquire(r.designs);
            const design_t      b     = r.design(1, first);
            const std::uint32_t gb    = r.slots.post(r.designs, first, b);
            callbacks(12);
            std::printf("B designed into slot %zu and posted by the helper as generation %u; 12 callbacks on, released %u\n",
                        first, static_cast<unsigned>(gb), static_cast<unsigned>(r.designs.released()));
            const std::uint32_t ga = by_helper != 0 ? r.slots.post(r.designs, 0, a) : r.designs.post(a);
            callbacks(12);
            const std::size_t handed = r.slots.acquire(r.designs);
            std::printf("A, held, posted again by %s as generation %u; 12 callbacks on, released %u, the stage settled %d on "
                        "the table of slot %d; acquire() gives slot %zu (2 is none): %s\n",
                        by_helper != 0 ? "the helper's post(exchange, 0, a), no acquire before it" : "the exchange's own post(a)",
                        static_cast<unsigned>(ga), static_cast<unsigned>(r.designs.released()),
                        static_cast<int>(stage.settled(r.st[0])), stage.design().data() == r.table[0].data() ? 0 : 1, handed,
                        handed != r.slots.none && stage.design().data() == r.table[handed].data()
                            ? "the table the stage reads"
                            : "not the table the stage reads");
        }
        return 0;
    }


    // ---------------------------------------------------------------------------------------------
    // v10: what the compare section 4.5 recommends would refuse and would let by.

    int v10() {
        using stage_t  = stage_of<1, 1, 64>;
        using design_t = stage_t::design_type;
        const std::size_t partitions[3] = {2, 6, 2};
        std::vector<std::vector<float>> h;
        std::vector<std::vector<bin>>   table(3);
        std::vector<design_t>           d;
        for (std::size_t k = 0; k < 3; ++k) {
            h.push_back(lead::taps_of<float>(partitions[k] * 64, 70 + k, 0.2));
            const std::array<std::size_t, 1> lengths{{h[k].size()}};
            table[k].resize(design_t::table_size_for(lengths));
            d.push_back(lead::design_in<design_t>(design_t::spec_type{}.with_response(0, 0, h[k]), table[k]));
            std::printf("a spec written by with_response() alone, %zu partitions: most_partitions %u, backing_size %zu bins\n",
                        partitions[k], static_cast<unsigned>(d[k].most_partitions()), stage_t(d[k]).backing_size());
        }
        // The same three with the bound written into each spec, as section 4.5 has the control
        // thread write it into every spec: no two differ, and the compare passes each.
        {
            std::vector<std::vector<bin>> bound_table(3);
            std::printf("the same three, each spec with_most_partitions(6) as section 4.5 has every spec carry the bound:");
            for (std::size_t k = 0; k < 3; ++k) {
                const std::array<std::size_t, 1> lengths{{h[k].size()}};
                bound_table[k].resize(design_t::table_size_for(lengths));
                const design_t made = lead::design_in<design_t>(
                    design_t::spec_type{}.with_response(0, 0, h[k]).with_most_partitions(6), bound_table[k]);
                std::printf(" most_partitions %u, backing_size %zu bins%s", static_cast<unsigned>(made.most_partitions()),
                            stage_t(made).backing_size(), k == 2 ? "" : ";");
            }
            std::vector<bin> no_table;
            const design_t   unloaded = lead::design_in<design_t>(design_t::spec_type{}.with_most_partitions(6), no_table);
            std::printf("; partitioned_fir_spec{}.with_most_partitions(6): most_partitions %u, backing_size %zu bins\n",
                        static_cast<unsigned>(unloaded.most_partitions()), stage_t(unloaded).backing_size());
        }
        std::vector<bin>  none;
        const design_t    empty = lead::design_in<design_t>(design_t::spec_type{}, none);
        std::vector<bin>  one_table(65);
        const auto        one_taps = lead::taps_of<float>(64, 77, 0.2);
        const design_t    one      = lead::design_in<design_t>(design_t::spec_type{}.with_response(0, 0, one_taps), one_table);
        std::printf("partitioned_fir_spec{}: most_partitions %u, backing_size %zu; a design of one partition: most_partitions "
                    "%u, backing_size %zu: the compare of most_partitions refuses the pair, the sizes are equal\n",
                    static_cast<unsigned>(empty.most_partitions()), stage_t(empty).backing_size(),
                    static_cast<unsigned>(one.most_partitions()), stage_t(one).backing_size());

        // A shorter response, its spec's bound left at 0, set on a stage bound for 6: the compare of
        // section 4.5 refuses it (2 is not 6); it runs as itself.
        const std::vector<float> x = lead::noise_of<float>(64 * 24, 3);
        const auto run_of = [&](const stage_t& made, const design_t* then, std::size_t bound_bins) {
            std::vector<bin>                ring(bound_bins);
            std::vector<stage_t::state>     st(1);
            std::vector<stage_t::workspace> ws(1);
            stage_t                         stage = made;
            stage.reset(st[0], ring);
            std::vector<float> y(x.size());
            std::size_t        wrote = stage.run(st[0], ws[0], view(x, 0, 64 * 8), y);
            if (then != nullptr) {
                stage.set_design(*then);
            }
            wrote += stage.run(st[0], ws[0], view(x, 64 * 8, 64 * 16), view(y, wrote, y.size() - wrote));
            y.resize(wrote);
            return y;
        };
        const auto count_unlike = [](const std::vector<float>& p, const std::vector<float>& q, std::size_t from) {
            std::size_t n = 0;
            for (std::size_t k = from; k < p.size(); ++k) {
                n += lead::same_bits(p[k], q[k]) ? 0u : 1u;
            }
            return n;
        };
        {
            const std::vector<float> got  = run_of(stage_t(d[1]), &d[0], stage_t(d[1]).backing_size());
            const std::vector<float> want = run_of(stage_t(d[0]), nullptr, stage_t(d[0]).backing_size());
            std::printf("bound for 6 partitions, then a design of 2 whose most_partitions is %u (the compare's %u != %u): from "
                        "its first hop on, %zu of %zu values differ from a stage that ran the 2 partitions alone, a ring of "
                        "its own\n",
                        static_cast<unsigned>(d[0].most_partitions()), static_cast<unsigned>(d[0].most_partitions()),
                        static_cast<unsigned>(d[1].most_partitions()), count_unlike(got, want, 64 * 8 + 64 * 2),
                        got.size() - (64 * 8 + 64 * 2));
        }
        // The other route to a design for another bound: a configuration assigned, no set_design().
        {
            std::vector<bin>                ring(stage_t(d[0]).backing_size()); // bound for 2
            std::vector<stage_t::state>     st(1);
            std::vector<stage_t::workspace> ws(1);
            stage_t                         stage(d[0]);
            stage.reset(st[0], ring);
            stage = stage_t(d[1]); // 6 partitions, a configuration made anew and assigned
            std::vector<float> y(x.size());
            const std::size_t  wrote = stage.run(st[0], ws[0], x, y);
            std::vector<float>               cut(h[1].begin(), h[1].begin() + 2 * 64);
            std::vector<bin>                 cut_table(2 * 65);
            const design_t                   cut_design =
                lead::design_in<design_t>(design_t::spec_type{}.with_response(0, 0, cut), cut_table);
            const std::vector<float> want = run_of(stage_t(cut_design), nullptr, stage_t(cut_design).backing_size());
            std::size_t unlike = 0;
            for (std::size_t k = 0; k < wrote; ++k) {
                unlike += lead::same_bits(y[k], want[k]) ? 0u : 1u;
            }
            std::printf("reset for 2 partitions, then 'stage = stage_t(design of 6)', no set_design(): no check at the "
                        "boundary level; %zu of %zu values differ from the response cut to 2 partitions\n",
                        unlike, wrote);
        }
        return 0;
    }


    // ---------------------------------------------------------------------------------------------
    // tail: the last frame that is not zero after the input's last, the bare stage fed zeros.

    template <change C>
    void tail_row(std::size_t old_partitions, std::size_t new_partitions, std::size_t set_after, std::size_t offset = 3) {
        using stage_t  = stage_of<1, 1, 64, 0, C>;
        using design_t = typename stage_t::design_type;
        const auto                       h_old = lead::taps_of<float>(old_partitions * 64, 81, 0.2);
        const auto                       h_new = lead::taps_of<float>(new_partitions * 64, 82, 0.2);
        std::vector<bin>                 t_old(old_partitions * 65);
        std::vector<bin>                 t_new(new_partitions * 65);
        const auto                       bound = static_cast<std::uint32_t>(std::max(old_partitions, new_partitions));
        const design_t d_old = lead::design_in<design_t>(
            typename design_t::spec_type{}.with_response(0, 0, h_old).with_most_partitions(bound), t_old);
        const design_t d_new = lead::design_in<design_t>(
            typename design_t::spec_type{}.with_response(0, 0, h_new).with_most_partitions(bound), t_new);
        stage_t                                  stage(d_old);
        std::vector<bin>                         ring(stage.backing_size());
        std::vector<typename stage_t::state>     st(1);
        std::vector<typename stage_t::workspace> ws(1);
        stage.reset(st[0], ring);
        const std::size_t  input = 64 * 10 + offset + 1; // the input's last frame is frame `offset` of a hop
        const std::size_t  total = input + 64 * 16;
        std::vector<float> x     = lead::noise_of<float>(total, 9);
        std::fill(x.begin() + static_cast<std::ptrdiff_t>(input), x.end(), 0.0f);
        std::vector<float> y(total, 0.0f);
        std::size_t        wrote = stage.run(st[0], ws[0], view(x, 0, input + set_after), y);
        stage.set_design(d_new);
        wrote += stage.run(st[0], ws[0], view(x, input + set_after, total - input - set_after), view(y, wrote, total - wrote));
        std::size_t last = 0;
        for (std::size_t n = 0; n < wrote; ++n) {
            if (y[n] != 0.0f) {
                last = n;
            }
        }
        const std::size_t p      = new_partitions;
        const std::size_t stated = C == change::fade ? (std::max<std::size_t>(p, 1) + 1) * 64 - 1 : (p + 1) * 64 - 1;
        std::printf("%s, Hop 64, the input's last frame frame %zu of its hop: %zu partitions, then %zu set %zu frames after it: the "
                    "last frame not zero is %zu after the input's last; section 3.5's tail of the new configuration is %zu, of "
                    "the old %zu\n",
                    word(C), offset, old_partitions, new_partitions, set_after, last - (input - 1), stated,
                    (old_partitions + 1) * 64 - 1);
    }

    int tail() {
        tail_row<change::step>(6, 1, 0);
        tail_row<change::fade>(6, 1, 0);
        tail_row<change::fade>(6, 0, 0);
        tail_row<change::fade>(1, 0, 0);
        tail_row<change::fade>(6, 0, 0, 0);
        tail_row<change::fade>(6, 2, 0, 0);
        tail_row<change::step>(6, 2, 0, 0);
        tail_row<change::step>(6, 0, 197);
        tail_row<change::step>(6, 1, 197);
        tail_row<change::fade>(6, 1, 197);
        return 0;
    }


    // ---------------------------------------------------------------------------------------------
    // zero: section 8's composition, by hand: the response's first Hop - 1 taps direct (here summed
    // in long double), the rest in the stage, whose output a hop's waiting places Hop - 1 frames
    // late, as steady places it; both given a new response between two calls, 37 frames into a hop.

    template <std::size_t Hop, change C>
    void zero_row() {
        using stage_t  = stage_of<1, 1, Hop, 0, C>;
        using design_t = typename stage_t::design_type;
        const std::size_t  length = 12 * Hop + 17;
        const auto         h_a    = lead::taps_of<float>(length, 91, 0.2);
        const auto         h_b    = lead::taps_of<float>(length, 92, 0.2);
        const std::size_t  frames = 40 * Hop;
        const std::size_t  set_at = 20 * Hop + 37;
        const auto         x      = lead::noise_of<float>(frames, 17);
        const std::vector<float> rest_a(h_a.begin() + static_cast<std::ptrdiff_t>(Hop - 1), h_a.end());
        const std::vector<float> rest_b(h_b.begin() + static_cast<std::ptrdiff_t>(Hop - 1), h_b.end());
        const std::array<std::size_t, 1> lengths{{rest_a.size()}};
        std::vector<bin>                 t_a(design_t::table_size_for(lengths));
        std::vector<bin>                 t_b(design_t::table_size_for(lengths));
        const design_t d_a = lead::design_in<design_t>(typename design_t::spec_type{}.with_response(0, 0, rest_a), t_a);
        const design_t d_b = lead::design_in<design_t>(typename design_t::spec_type{}.with_response(0, 0, rest_b), t_b);
        stage_t                                  stage(d_a);
        std::vector<bin>                         ring(stage.backing_size());
        std::vector<typename stage_t::state>     st(1);
        std::vector<typename stage_t::workspace> ws(1);
        stage.reset(st[0], ring);
        std::vector<float> late(frames, 0.0f);
        std::size_t        wrote = stage.run(st[0], ws[0], view(x, 0, set_at), late);
        stage.set_design(d_b);
        wrote += stage.run(st[0], ws[0], view(x, set_at, frames - set_at), view(late, wrote, frames - wrote));
        const std::vector<long double> whole_a = lead::direct(x, h_a);
        const std::vector<long double> whole_b = lead::direct(x, h_b);
        long double                    peak    = 0.0L;
        for (const long double v : whole_a) {
            peak = std::max(peak, std::fabs(v));
        }
        std::size_t neither = 0;
        std::size_t first   = 0;
        std::size_t last    = 0;
        std::size_t after   = 0;
        for (std::size_t n = Hop - 1; n < wrote; ++n) {
            long double head = 0.0L; // the head FIR takes its design at the call after the set: frame set_at on
            const std::vector<float>& h = n >= set_at ? h_b : h_a;
            for (std::size_t k = 0; k < Hop - 1 && k <= n; ++k) {
                head += static_cast<long double>(h[k]) * static_cast<long double>(x[n - k]);
            }
            const long double y     = head + static_cast<long double>(late[n - (Hop - 1)]);
            const bool        is_a  = std::fabs(y - whole_a[n]) <= 1e-5L * peak;
            const bool        is_b  = std::fabs(y - whole_b[n]) <= 1e-5L * peak;
            if (!is_a && !is_b) {
                first = neither == 0 ? n : first;
                last  = n;
                ++neither;
            }
            if (n > set_at + 4 * Hop && !is_b) {
                ++after;
            }
        }
        std::printf("Hop %3zu, %s, both designs set 37 frames into a hop (frame %zu): the sum is neither whole response's in "
                    "%zu frames, %zu to %zu (the set + %zu to + %zu), %.2f hops; %zu frames past them are not the new "
                    "response's\n",
                    Hop, word(C), set_at, neither, first, last, first - set_at, last - set_at,
                    static_cast<double>(neither) / static_cast<double>(Hop), after);
    }

    int zero() {
        zero_row<64, change::step>();
        zero_row<256, change::step>();
        zero_row<64, change::fade>();
        return 0;
    }


    // ---------------------------------------------------------------------------------------------
    // sizes: the configuration with no serial, D60's hops, and section 8's composition in double.

    template <typename S, std::size_t In, std::size_t Out, std::size_t Hop>
    using plain_of = sketch3::partitioned_fir<S, In, Out, Hop>;

    /// The members of the sketch's design, in its order, without a generation and with one after
    /// them.
    template <std::size_t Paths, bool Generation>
    struct design_mirror {
        const bin*                       table;
        std::array<std::uint32_t, Paths> counts;
        std::uint32_t                    most;
        std::uint32_t                    longest;
    };

    template <std::size_t Paths>
    struct design_mirror<Paths, true> {
        const bin*                       table;
        std::array<std::uint32_t, Paths> counts;
        std::uint32_t                    most;
        std::uint32_t                    longest;
        std::uint32_t                    generation;
    };

    int sizes() {
        std::printf("the configuration, no serial, a pointer of %zu bytes: 1 by 1 %zu, 2 by 2 %zu, 4 by 4 %zu, 11 by 11 %zu, "
                    "1 by 124 %zu, 1 by 125 %zu bytes\n",
                    sizeof(void*), sizeof(plain_of<float, 1, 1, 64>), sizeof(plain_of<float, 2, 2, 64>),
                    sizeof(plain_of<float, 4, 4, 64>), sizeof(plain_of<float, 11, 11, 64>),
                    sizeof(plain_of<float, 1, 124, 64>), sizeof(plain_of<float, 1, 125, 64>));
        std::printf("fft_accepts_constant<float>(2 Hop): Hop 480 %d, 7680 %d, 9600 %d, 15360 %d, 32768 %d, 65536 %d; "
                    "fft_accepts_constant<q31>(960) %d\n",
                    static_cast<int>(catenae::fft_accepts_constant<float>(960)),
                    static_cast<int>(catenae::fft_accepts_constant<float>(15360)),
                    static_cast<int>(catenae::fft_accepts_constant<float>(19200)),
                    static_cast<int>(catenae::fft_accepts_constant<float>(30720)),
                    static_cast<int>(catenae::fft_accepts_constant<float>(65536)),
                    static_cast<int>(catenae::fft_accepts_constant<float>(131072)),
                    static_cast<int>(catenae::fft_accepts_constant<catenae::q31>(960)));
        using fir_t = catenae::fir<double, 1, 63, catenae::fir_phase::any>;
        std::printf("section 8 in double at Hop 64: fir<double, 1, 63, any> %zu bytes; parallel<fir, steady<stage>, "
                    "by_caller> %zu, the stage with no serial\n",
                    sizeof(fir_t),
                    sizeof(catenae::parallel<fir_t, catenae::steady<plain_of<double, 1, 1, 64>>, catenae::align::by_caller>));
        using spec_t = plain_of<float, 2, 2, 64>::spec_type;
        std::printf("partitioned_fir_spec<float, 2, 2>: %zu bytes; holds_view %d; trivially copyable %d\n", sizeof(spec_t),
                    static_cast<int>(catenae::holds_view<spec_t>::value),
                    static_cast<int>(std::is_trivially_copyable<spec_t>::value));
        // What a fade adds to a state, like for like (section 3.11's four pairs).
        using step = sketch3::change;
        std::printf("the state, 2 by 2, float, Hop 64: a step not spread %zu, a fade not spread %zu, a step spread over 48 "
                    "%zu, a fade spread over 48 %zu bytes; Hop 512: %zu, %zu, spread over 448 %zu, %zu\n",
                    sizeof(sketch3::partitioned_fir<float, 2, 2, 64, 0, step::step>::state),
                    sizeof(sketch3::partitioned_fir<float, 2, 2, 64, 0, step::fade>::state),
                    sizeof(sketch3::partitioned_fir<float, 2, 2, 64, 48, step::step>::state),
                    sizeof(sketch3::partitioned_fir<float, 2, 2, 64, 48, step::fade>::state),
                    sizeof(sketch3::partitioned_fir<float, 2, 2, 512, 0, step::step>::state),
                    sizeof(sketch3::partitioned_fir<float, 2, 2, 512, 0, step::fade>::state),
                    sizeof(sketch3::partitioned_fir<float, 2, 2, 512, 448, step::step>::state),
                    sizeof(sketch3::partitioned_fir<float, 2, 2, 512, 448, step::fade>::state));
        // What a generation of 32 bits carried in the design would add: a mirror of the design's
        // members (a pointer, a count a path, the bound, the longest path), with and without it.
        std::printf("the design: 1 by 1 %zu, 2 by 2 %zu bytes; a mirror of its members %zu and %zu; the mirror with a "
                    "generation of 32 bits %zu and %zu\n",
                    sizeof(plain_of<float, 1, 1, 64>::design_type), sizeof(plain_of<float, 2, 2, 64>::design_type),
                    sizeof(design_mirror<1, false>), sizeof(design_mirror<4, false>), sizeof(design_mirror<1, true>),
                    sizeof(design_mirror<4, true>));
        return 0;
    }


    // ---------------------------------------------------------------------------------------------
    // steady: steady over a stage of one input and two outputs, run bare, against the bare stage.

    int steady() {
        using stage_t  = stage_of<1, 2, 64, 48, change::fade>;
        using design_t = stage_t::design_type;
        const auto                       h0 = lead::taps_of<float>(200, 21, 0.2);
        const auto                       h1 = lead::taps_of<float>(131, 22, 0.2);
        const std::array<std::size_t, 2> lengths{{h0.size(), h1.size()}};
        std::vector<bin>                 table(design_t::table_size_for(lengths));
        const design_t                   d =
            lead::design_in<design_t>(design_t::spec_type{}.with_response(0, 0, h0).with_response(0, 1, h1), table);
        const stage_t                   stage(d);
        const std::size_t               frames = 64 * 30 + 11;
        const auto                      x      = lead::noise_of<float>(frames, 23);
        std::vector<bin>                ring(stage.backing_size());
        std::vector<bin>                ring2(stage.backing_size());
        std::vector<stage_t::state>     st(1);
        std::vector<stage_t::workspace> ws(1);
        stage.reset(st[0], ring);
        std::vector<float> y(stage_t::max_outputs_for(frames) * 2);
        const std::size_t  wrote = stage.run(st[0], ws[0], x, y);
        using held_t = catenae::steady<stage_t>;
        const held_t                   held{stage};
        std::vector<held_t::state>     hst(1);
        std::vector<held_t::workspace> hws(1);
        held.reset_backings(hst[0], catenae::backing<stage_t>(ring2));
        std::vector<float> z(frames * 2);
        const std::size_t  calls[4] = {37, 1, 64, 129};
        std::size_t        at       = 0;
        for (std::size_t k = 0; at < frames; ++k) {
            const std::size_t n = std::min(calls[k % 4], frames - at);
            static_cast<void>(held.run(hst[0], hws[0], view(x, at, n), view(z, at * 2, n * 2)));
            at += n;
        }
        std::size_t differ   = 0;
        std::size_t compared = 0;
        for (std::size_t k = 0; k + 63 < frames && k < wrote; ++k) {
            for (std::size_t c = 0; c < 2; ++c) {
                ++compared;
                differ += lead::same_bits(z[(k + 63) * 2 + c], y[k * 2 + c]) ? 0u : 1u;
            }
        }
        std::printf("steady<stage of 1 by 2>, run bare in calls of 37, 1, 64 and 129 frames: %zu of %zu values differ from the "
                    "bare stage's 63 frames later; steady<...>::is_in_place is %d\n",
                    differ, compared, static_cast<int>(held_t::is_in_place));
        return 0;
    }

} // namespace


int main(int argc, char** argv) {
    const std::string name = argc > 1 ? argv[1] : "";
    if (name == "align") {
        return align();
    }
    if (name == "states") {
        return states();
    }
    if (name == "repost") {
        return repost();
    }
    if (name == "v10") {
        return v10();
    }
    if (name == "tail") {
        return tail();
    }
    if (name == "zero") {
        return zero();
    }
    if (name == "sizes") {
        return sizes();
    }
    if (name == "steady") {
        return steady();
    }
    std::printf("lead align|states|repost|v10|tail|zero|sizes|steady\n");
    return 2;
}
