// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir/together): the control side's storage when the designs
// differ in length, and what a response longer than the state was bound for asks of a host.
//
//   lengths       sections 1 to 3, which end by themselves at either check level
//   lengths 4     a chain given a design made for another most_partitions (a shorter response's own)
//   lengths 5     a chain given a response longer than its state was bound for
//   lengths 6     the stage inside a chain bound again behind the chain's back
//
// 1  Slots sized for the longest response, four partitions a path; shorter responses' tables in
//    them, each design made for the state's bound and passed through the exchange on one thread.
//    Once the stage has settled on a design its output must have the bits of a stage that ran
//    that design alone, made for its own longest path in a table of its own size over a ring of
//    its own size.
// 2  The bare stage and the bound: what the designer says of a response of six partitions when it
//    is told the bound, and what the stage writes when it is told six.
// 3  A new binding, which is a reset: what is heard, over 64 resets at hop boundaries, beside the
//    stage's own fade at the same places; a reset inside a hop; the chain's reset.
// 4 to 6 end in the program's handler at the audit level, which prints the failed check's code.

#include <cmath>

#include "callbacks.h"

void catenae::check_failed(catenae::check code) noexcept {
    std::printf("check %d failed (catenae/check.h: check::backing_changed is %d, check::backing_length %d)\n",
                static_cast<int>(code), static_cast<int>(catenae::check::backing_changed),
                static_cast<int>(catenae::check::backing_length));
    std::fflush(stdout);
    std::_Exit(0);
}

namespace {

    using namespace together;

    constexpr std::size_t k_spread = k_hop - k_call;
    using stage_type               = convolver<k_spread>;
    using held_type                = catenae::steady<stage_type>;
    using counts                   = std::array<std::uint32_t, k_in * k_out>;
    constexpr bool        k_audit  = CATENAE_CHECKS == CATENAE_CHECKS_AUDIT;
    constexpr std::size_t k_longer = 6; // partitions a path of the response the state was not bound for

    int g_failed = 0;

    void verdict(bool ok, const char* what) {
        std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
        std::fflush(stdout);
        g_failed += ok ? 0 : 1;
    }

    /// The bins a packed table of this response holds.
    std::size_t table_bins(const response& r) {
        std::size_t bins = 0;
        for (const std::vector<float>& taps : r.taps) {
            bins += design_type::partitions_for(taps.size()) * design_type::bins;
        }
        return bins;
    }

    /// A bare stage with its state, its workspace and its ring, run a callback at a time.
    class bare {
      public:
        bare(const design_type& first, std::size_t ring_bins)
        : stage(first)
        , state(1)
        , workspace(1)
        , ring(ring_bins)
        , m_burst(k_hop * k_out) {
            stage.reset(state[0], ring);
        }

        explicit bare(const design_type& first)
        : bare(first, stage_type(first).backing_size()) {}

        /// Callback `call` over together.h's noise; its output joins `out`.
        void run(std::uint64_t call) {
            std::array<float, k_call * k_in> in{};
            input_of(call, in.data());
            run(in.data());
        }

        /// A callback over these frames; its output joins `out`.
        void run(const float* frames) {
            const std::size_t wrote =
                stage.run(state[0], workspace[0], catenae::span<const float>(frames, k_call * k_in), m_burst);
            out.insert(out.end(), m_burst.begin(), m_burst.begin() + static_cast<std::ptrdiff_t>(wrote * k_out));
        }

        stage_type                         stage;
        std::vector<stage_type::state>     state;
        std::vector<stage_type::workspace> workspace;
        std::vector<bin_type>              ring;
        std::vector<float>                 out;

      private:
        std::vector<float> m_burst;
    };

    /// The response cut to its first `partitions` partitions a path.
    response cut_to(const response& r, std::size_t partitions) {
        response c = r;
        for (std::vector<float>& taps : c.taps) {
            if (taps.size() > partitions * k_hop) {
                taps.resize(partitions * k_hop);
            }
        }
        return c;
    }

    /// 10 log10 of a ratio of two sums of squares; -inf where the first is 0.
    double db(double num, double den) {
        return num > 0.0 && den > 0.0 ? 10.0 * std::log10(num / den) : -INFINITY;
    }

    // 1. Slots for the longest, shorter responses in them.
    void section_1() {
        std::printf("1. slots sized for the longest response (%zu partitions a path, %zu bytes a slot), a state bound "
                    "for %zu (a ring of %zu bytes)\n",
                    k_most, k_slot_bins * sizeof(bin_type), k_most,
                    stage_type::backing_size_for(k_most) * sizeof(bin_type));
        const std::array<counts, 9> lengths{{{4, 4, 4, 4},
                                             {1, 0, 2, 1},
                                             {0, 0, 0, 0},
                                             {3, 3, 0, 0},
                                             {4, 1, 1, 4},
                                             {2, 2, 2, 2},
                                             {1, 1, 1, 1},
                                             {0, 4, 0, 0},
                                             {4, 4, 4, 4}}};
        constexpr std::size_t k_gap = 48; // callbacks between designs: twelve hops
        std::vector<bin_type> tables(2 * k_slot_bins);
        const auto            slot = [&tables](std::size_t s) {
            return catenae::span<bin_type>(tables.data() + s * k_slot_bins, k_slot_bins);
        };
        bare                      main(design_into(slot(0), response_of(0, lengths[0])));
        exchange_type             through;
        sketch::exchange_slots<2> slots;
        std::vector<std::size_t>  applied(lengths.size(), 0);
        bool                      posted_all = true;
        std::array<float, k_call * k_in>  in{};
        std::vector<float>                burst(k_hop * k_out);
        const std::size_t                 calls = lengths.size() * k_gap;
        for (std::size_t call = 0; call < calls; ++call) {
            const std::size_t index = call / k_gap;
            if (call % k_gap == 0 && index >= 1) { // the control side's turn
                const std::size_t s = slots.acquire(through);
                if (s == sketch::exchange_slots<2>::none) {
                    posted_all = false;
                }
                else {
                    static_cast<void>(slots.post(
                        through, s, design_into(slot(s), response_of(static_cast<std::uint32_t>(index), lengths[index]))));
                }
            }
            const std::uint32_t before = through.taken();
            input_of(call, in.data());
            const std::size_t wrote = callback(main.stage, main.state[0], main.workspace[0], through, in, burst);
            main.out.insert(main.out.end(), burst.begin(), burst.begin() + static_cast<std::ptrdiff_t>(wrote * k_out));
            if (through.taken() != before) {
                applied[through.taken()] = call;
            }
        }
        bool        all = posted_all;
        std::size_t differ_in_all = 0;
        for (std::size_t index = 1; index < lengths.size(); ++index) {
            // The stage that ran this design alone: its own longest path, its own table, its own ring.
            const response        r = response_of(static_cast<std::uint32_t>(index), lengths[index]);
            std::vector<bin_type> own(table_bins(r));
            bare                  alone(design_into(own, r, 0));
            for (std::size_t call = 0; call < calls; ++call) {
                alone.run(call);
            }
            const std::size_t faded = applied[index] * k_call / k_hop; // the hop that fades to it
            const std::size_t from  = (faded + 1) * k_hop * k_out;
            const std::size_t to    = (index + 1 < lengths.size() ? applied[index + 1] * k_call / k_hop : calls * k_call / k_hop)
                                      * k_hop * k_out;
            const std::size_t differ = differing(&main.out[from], &alone.out[from], to - from);
            differ_in_all += differ;
            all = all && applied[index] == index * k_gap && to > from;
            std::printf("      design %zu, partitions %u %u %u %u: its table %6zu of the slot's %zu bytes, its own "
                        "ring %5zu of the bound ring's %zu; applied before call %3zu; values compared %zu, differ %zu\n",
                        index, static_cast<unsigned>(lengths[index][0]), static_cast<unsigned>(lengths[index][1]),
                        static_cast<unsigned>(lengths[index][2]), static_cast<unsigned>(lengths[index][3]),
                        own.size() * sizeof(bin_type), k_slot_bins * sizeof(bin_type),
                        alone.ring.size() * sizeof(bin_type), main.ring.size() * sizeof(bin_type), applied[index],
                        to - from, differ);
        }
        verdict(all && differ_in_all == 0,
                "each response in a slot for the longest, made for the state's bound, has the bits of a stage that "
                "ran it alone from its own table over its own ring");
    }

    // 2. The bare stage and the bound.
    void section_2() {
        std::printf("2. the bare stage, its state bound for %zu partitions a path, and a response of %zu\n", k_most,
                    k_longer);
        const counts          six{k_longer, k_longer, k_longer, k_longer};
        const response        longer = response_of(77, six);
        const response        first  = response_of(0);
        std::vector<bin_type> table(table_bins(longer));
        std::vector<bin_type> first_table(k_slot_bins);

        // The designer told the state's bound.
        spec_type spec = spec_type{}.with_most_partitions(k_most);
        for (std::size_t i = 0; i < k_in; ++i) {
            for (std::size_t o = 0; o < k_out; ++o) {
                spec = spec.with_response(i, o, longer.taps[i * k_out + o]);
            }
        }
        const auto told = design_type::from_spec(spec, table, no_scratch());
        std::printf("      the designer told most_partitions %zu: %s (status %d; out_of_range is %d); the table it "
                    "would write is %zu bytes, a slot %zu\n",
                    k_most, told ? "made" : "refused", told ? 0 : static_cast<int>(told.error()),
                    static_cast<int>(catenae::status::out_of_range), table.size() * sizeof(bin_type),
                    k_slot_bins * sizeof(bin_type));

        // The designer told six, the design set on the state bound for four.
        const design_type     six_design = design_into(table, longer, k_longer);
        bare                  main(design_into(first_table, first));
        std::vector<bin_type> cut_table(k_slot_bins);
        bare                  cut(design_into(first_table, first));
        const design_type     cut_design = design_into(cut_table, cut_to(longer, k_most));
        constexpr std::size_t calls = 200;
        for (std::size_t call = 0; call < calls; ++call) {
            if (call == 50) {
                main.stage.set_design(six_design);
                cut.stage.set_design(cut_design);
            }
            main.run(call);
            cut.run(call);
        }
        const std::size_t differ = differing(main.out.data(), cut.out.data(), main.out.size());
        std::printf("      the designer told %zu and the design set on the state bound for %zu, the %s level: it "
                    "runs; backing_size() now %zu bins, the ring bound %zu; values %zu, differ from the response cut "
                    "to %zu partitions %zu\n",
                    k_longer, k_most, k_audit ? "audit" : "boundary", main.stage.backing_size(), main.ring.size(),
                    main.out.size(), k_most, differ);
        verdict(!told && told.error() == catenae::status::out_of_range && differ == 0 && main.out.size() == cut.out.size(),
                "told the bound the designer refuses the longer response; told its own length, the bare stage writes "
                "the response cut to the bound, and nothing says so");
    }

    // 3. A new binding is a reset: what is heard.
    void section_3() {
        std::printf("3. a new binding: set_design(longer) and reset(state, a ring for %zu partitions), the bare "
                    "stage; beside it the stage's fade to a response the bound holds\n",
                    k_longer);
        // Responses that fall 2 dB a partition, so that a hop's output is of every partition; an
        // input of noise through one pole at 0.98, so that the output moves little from a frame to
        // the next and a step shows.
        const float           per_tap = std::pow(10.0f, -2.0f / (20.0f * static_cast<float>(k_hop)));
        const counts          six{k_longer, k_longer, k_longer, k_longer};
        const response        first  = response_of(0, counts{4, 4, 4, 4}, per_tap);
        const response        longer = response_of(77, six, per_tap);
        const response        other  = response_of(78, counts{4, 4, 4, 4}, per_tap);
        std::vector<bin_type> first_table(k_slot_bins), other_table(k_slot_bins), longer_table(table_bins(longer));
        const design_type     first_design  = design_into(first_table, first);
        const design_type     other_design  = design_into(other_table, other);
        const design_type     longer_design = design_into(longer_table, longer, k_longer);
        constexpr std::size_t trials = 64;
        constexpr std::size_t after  = 10; // hops looked at after the reset
        constexpr std::size_t k_per  = k_hop / k_call;

        const std::size_t  most_calls = (40 + trials + after + 2) * k_per;
        std::vector<float> x(most_calls * k_call * k_in);
        {
            numbers                  from(2026);
            std::array<float, k_in>  pole{};
            for (std::size_t n = 0; n < x.size(); ++n) {
                pole[n % k_in] = 0.98f * pole[n % k_in] + 0.02f * from.sample();
                x[n]           = pole[n % k_in] * 4.0f;
            }
        }
        const std::vector<float> silence(k_call * k_in, 0.0f);
        const auto               frames_of = [&x](std::size_t call) { return x.data() + call * k_call * k_in; };

        // The stage that ran the longer response from the start, over a ring for it.
        bare always(longer_design);
        for (std::size_t call = 0; call < most_calls; ++call) {
            always.run(frames_of(call));
        }

        std::array<double, after>      error{};   // the reset stage less the always-longer stage, a hop
        std::array<double, after>      level{};   // the always-longer stage, that hop
        std::array<std::size_t, after> exact{};   // trials whose hop has its bits
        std::array<double, after>      tail{};    // what the old response would still have written
        double                         before_power = 0.0, step_reset = 0.0, step_reset_most = 0.0;
        double                         step_fade = 0.0, step_fade_most = 0.0, moves = 0.0, moves_most = 0.0;
        std::size_t                    before_count = 0, moves_count = 0;
        std::size_t                    reset_bins   = 0;
        for (std::size_t t = 0; t < trials; ++t) {
            const std::size_t at   = (40 + t) * k_per; // the call the host acts before: a hop's first
            const std::size_t last = at + after * k_per;
            bare              reset(first_design), faded(first_design), old(first_design);
            std::vector<bin_type> new_ring(stage_type::backing_size_for(k_longer));
            reset_bins = new_ring.size();
            for (std::size_t call = 0; call < last; ++call) {
                if (call == at) {
                    reset.stage.set_design(longer_design);
                    reset.stage.reset(reset.state[0], new_ring); // the new binding
                    faded.stage.set_design(other_design);        // the exchange the stage has
                }
                reset.run(frames_of(call));
                faded.run(frames_of(call));
                old.run(call >= at ? silence.data() : frames_of(call)); // the old response's tail of what came before
            }
            const std::size_t edge = at * k_call * k_out; // the first value written after
            for (std::size_t n = edge - 8 * k_hop * k_out; n < edge; ++n) {
                before_power += double{reset.out[n]} * double{reset.out[n]};
                ++before_count;
            }
            for (std::size_t n = edge - 8 * k_hop * k_out + k_out; n < edge; ++n) {
                const double d = double{reset.out[n]} - double{reset.out[n - k_out]};
                moves += d * d;
                moves_most = d * d > moves_most ? d * d : moves_most;
                ++moves_count;
            }
            for (std::size_t c = 0; c < k_out; ++c) {
                const double dr = double{reset.out[edge + c]} - double{reset.out[edge + c - k_out]};
                const double df = double{faded.out[edge + c]} - double{faded.out[edge + c - k_out]};
                step_reset += dr * dr;
                step_fade += df * df;
                step_reset_most = dr * dr > step_reset_most ? dr * dr : step_reset_most;
                step_fade_most  = df * df > step_fade_most ? df * df : step_fade_most;
            }
            for (std::size_t h = 0; h < after; ++h) {
                const std::size_t from = edge + h * k_hop * k_out;
                for (std::size_t n = from; n < from + k_hop * k_out; ++n) {
                    const double d = double{reset.out[n]} - double{always.out[n]};
                    error[h] += d * d;
                    level[h] += double{always.out[n]} * double{always.out[n]};
                    tail[h] += double{old.out[n]} * double{old.out[n]};
                }
                exact[h] += differing(&reset.out[from], &always.out[from], k_hop * k_out) == 0 ? 1u : 0u;
            }
        }
        const double rms    = before_power / static_cast<double>(before_count);
        const double per    = static_cast<double>(trials * k_out);
        std::printf("      %zu resets, each before a hop's first frame; dB re the output's power over the 8 hops "
                    "before\n",
                    trials);
        std::printf("      from the last frame before to the first after: the reset %+.2f dB RMS (%+.2f at most); "
                    "the stage's fade %+.2f dB RMS (%+.2f at most); the output itself a frame %+.2f dB RMS (%+.2f at "
                    "most)\n",
                    db(step_reset / per, rms), db(step_reset_most, rms), db(step_fade / per, rms),
                    db(step_fade_most, rms), db(moves / static_cast<double>(moves_count), rms), db(moves_most, rms));
        std::printf("      hop after the reset | the reset stage less a stage that always ran the longer response, dB "
                    "re that stage's hop | resets whose hop has its bits | the old response's tail cut off, dB re the "
                    "output before\n");
        bool settles = true;
        for (std::size_t h = 0; h < after; ++h) {
            std::printf("      %19zu | %8.2f | %2zu of %zu | %8.2f\n", h, db(error[h], level[h]), exact[h], trials,
                        db(tail[h] / (static_cast<double>(trials) * k_hop * k_out), rms));
            settles = settles && (h < k_longer ? exact[h] == 0 : exact[h] == trials);
        }
        std::printf("      the reset writes the new ring's %zu bins (%zu bytes) on the thread that runs the stage; "
                    "bound for 2 s at 48 kHz, two inputs, at this hop: %zu bins (%zu bytes)\n",
                    reset_bins, reset_bins * sizeof(bin_type),
                    stage_type::backing_size_for(design_type::partitions_for(96000)),
                    stage_type::backing_size_for(design_type::partitions_for(96000)) * sizeof(bin_type));
        verdict(settles, "after a new binding the output is that of a stage that always ran the longer response from "
                         "the hop its partitions-th after, and no hop before");

        // A reset inside a hop: the frames gathered are gone.
        {
            bare                  inside(first_design);
            std::vector<bin_type> new_ring(stage_type::backing_size_for(k_longer));
            constexpr std::size_t calls = 100;
            for (std::size_t call = 0; call < calls; ++call) {
                if (call == 43) { // three callbacks into a hop
                    inside.stage.set_design(longer_design);
                    inside.stage.reset(inside.state[0], new_ring);
                }
                inside.run(frames_of(call));
            }
            const std::size_t frames_in  = calls * k_call;
            const std::size_t frames_out = inside.out.size() / k_out;
            const std::size_t waiting    = (frames_in - 3 * k_call) % k_hop; // gathered since, their hop not complete
            std::printf("      a reset three callbacks into a hop: %zu frames in, %zu out; of the %zu with no output, "
                        "%zu wait for their hop and %zu, gathered at the reset, are gone\n",
                        frames_in, frames_out, frames_in - frames_out, waiting, frames_in - frames_out - waiting);
            verdict(frames_in - frames_out == 3 * k_call + waiting,
                    "a reset inside a hop drops the frames gathered: the bare stage's output is that many frames "
                    "short");
        }

        // The chain's reset: every stage, steady's FIFO among them.
        {
            auto chain       = catenae::chain(catenae::gain<float, k_in>(0.5f, 0u)) | catenae::steady{stage_type(first_design)};
            using chain_type = decltype(chain);
            std::vector<catenae::memory_of<chain_type>> memory(1);
            std::vector<bin_type>                       ring(chain.backing_sizes()[0]);
            chain.reset(memory[0].state, catenae::backing<stage_type>(ring));
            std::vector<bin_type>             new_ring;
            std::vector<float>                y;
            std::array<float, k_call * k_in>  in{};
            std::array<float, k_call * k_out> out{};
            constexpr std::size_t             at = 160; // a hop's first callback
            std::size_t                       fifo_held = 0;
            for (std::size_t call = 0; call < 240; ++call) {
                if (call == at) {
                    fifo_held = chain_type::stage_state<held_type>(memory[0].state).held;
                    catenae::stage<held_type>(chain).inner().set_design(longer_design);
                    new_ring.resize(chain.backing_sizes()[0]);
                    chain.reset(memory[0].state, catenae::backing<stage_type>(new_ring));
                }
                std::copy(frames_of(call), frames_of(call) + k_call * k_in, in.begin());
                chain.process(memory[0], in, out); // a fixed extent: its count is its type's
                y.insert(y.end(), out.begin(), out.end());
            }
            std::size_t zeros = 0;
            for (std::size_t n = at * k_call; n < y.size() / k_out; ++n) {
                if (y[n * k_out] != 0.0f || y[n * k_out + 1] != 0.0f) {
                    break;
                }
                ++zeros;
            }
            std::printf("      in gain | steady{stage}, the %s level: the chain's reset with the new ring (%zu bins "
                        "where it was %zu) passes; the FIFO held %zu frames of the old response's output, which are "
                        "not heard; the %zu frames after the reset are exact zeros\n",
                        k_audit ? "audit" : "boundary", new_ring.size(), ring.size(), fifo_held, zeros);
            verdict(zeros == k_hop - 1 && fifo_held == k_hop - 1 && y.size() == 240 * k_call * k_out,
                    "the chain's reset is the whole chain's: Hop - 1 frames written and not heard, and Hop - 1 frames "
                    "of silence");
        }
    }

    /// Sections 4 to 6: a chain bound for four partitions a path, given what its binding does not hold.
    void chain_section(int which) {
        const counts          six{k_longer, k_longer, k_longer, k_longer};
        const response        first   = response_of(0);
        const response        shorter = response_of(79, counts{2, 1, 0, 2});
        const response        longer  = response_of(77, six);
        std::vector<bin_type> first_table(k_slot_bins), table(table_bins(which == 4 ? shorter : longer)),
            twin_table(k_slot_bins);
        const design_type first_design = design_into(first_table, first);
        // 4: the shorter response made for its own longest path (most_partitions 0), not the bound.
        const design_type given =
            which == 4 ? design_into(table, shorter, 0) : design_into(table, longer, k_longer);
        const design_type twin_design = design_into(twin_table, which == 4 ? shorter : cut_to(longer, k_most));

        auto chain       = catenae::chain(catenae::gain<float, k_in>(0.5f, 0u)) | catenae::steady{stage_type(first_design)};
        using chain_type = decltype(chain);
        auto twin        = chain;
        std::vector<catenae::memory_of<chain_type>> memory(2);
        std::vector<bin_type>                       ring(chain.backing_sizes()[0]), twin_ring(chain.backing_sizes()[0]);
        chain.reset(memory[0].state, catenae::backing<stage_type>(ring));
        twin.reset(memory[1].state, catenae::backing<stage_type>(twin_ring));
        std::vector<bin_type>             new_ring(stage_type::backing_size_for(k_longer));
        std::vector<float>                y, want;
        std::array<float, k_call * k_in>  in{};
        std::array<float, k_call * k_out> out{};
        std::printf("%d. gain | steady{stage} bound for %zu partitions a path (%zu bins), the %s level: ", which, k_most,
                    ring.size(), k_audit ? "audit" : "boundary");
        if (which == 4) {
            std::printf("given a response of 2, 1, 0 and 2 partitions made for its own longest (most_partitions %u, "
                        "backing_size() %zu bins): ",
                        static_cast<unsigned>(given.most_partitions()), stage_type(given).backing_size());
        }
        else if (which == 5) {
            std::printf("given a response of %zu partitions a path (backing_size() %zu bins): ", k_longer,
                        stage_type(given).backing_size());
        }
        else {
            std::printf("the stage given a response of %zu partitions a path and reset over a ring for it by "
                        "steady<Stage>::inner_state(), the chain not told: ",
                        k_longer);
        }
        std::fflush(stdout);
        if (which == 6 && !k_audit) {
            std::printf("not run at this level: nothing checks it, and the chain's records and steady's FIFO still "
                        "describe the stage as it was\n");
            return;
        }
        for (std::size_t call = 0; call < 200; ++call) {
            if (call == 48) {
                catenae::stage<held_type>(chain).inner().set_design(given);
                catenae::stage<held_type>(twin).inner().set_design(twin_design);
                if (which == 6) {
                    catenae::stage<held_type>(chain).inner().reset(
                        held_type::inner_state(chain_type::stage_state<held_type>(memory[0].state)), new_ring);
                }
            }
            input_of(call, in.data());
            chain.process(memory[0], in, out); // a fixed extent: its count is its type's
            y.insert(y.end(), out.begin(), out.end());
            twin.process(memory[1], in, out);
            want.insert(want.end(), out.begin(), out.end());
        }
        const std::size_t differ = differing(y.data(), want.data(), y.size());
        std::printf("it runs; values %zu, differ from %s %zu\n", y.size(),
                    which == 4 ? "the same response made for the bound" : "the response cut to the bound", differ);
        verdict(!k_audit && differ == 0 && y.size() == want.size(),
                which == 4 ? "at the boundary level a design made for another most_partitions runs, and has the bits of "
                             "the design made for the bound"
                           : "at the boundary level the longer response is cut to the bound, and nothing says so");
    }

} // namespace

int main(int argc, char** argv) {
    const int which = argc > 1 ? std::atoi(argv[1]) : 0;
    if (which >= 4 && which <= 6) {
        chain_section(which);
    }
    else {
        std::printf("lengths: Hop %zu in callbacks of %zu frames, %zu in and %zu out, the %s level\n", k_hop, k_call,
                    k_in, k_out, k_audit ? "audit" : "boundary");
        section_1();
        section_2();
        section_3();
    }
    std::printf("%d FAIL\n", g_failed);
    return g_failed;
}
