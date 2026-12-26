// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir/together): the stage inside steady inside a chain with
// a gain ahead, a design given and the settled question asked through the chain, by the public
// surface alone. refused.cpp is what does not compile; this is what does, run: a chain and a bare
// stage beside it, the bare stage fed the gain's output in the same calls, each given the same
// designs before the same calls. At every call the chain's answer to "has the stage settled" must
// be the bare stage's, and the chain's output the bare stage's, Hop - 1 frames later.
//
// Twice: the steady found by its own type, and a named steady found by its name. Then the callback
// of callbacks.h over a stage that steps (exchange::step), bare: the same lines serve it.

#include "catenae/named.h"

#include "callbacks.h"

namespace {

    using namespace together;

    constexpr std::size_t k_spread = k_hop - k_call;
    using stage_type               = convolver<k_spread>;
    using held_type                = catenae::steady<stage_type>;
    struct reverb;

    /// The stage of a chain, by the type that finds its holder: the steady's own, or a name.
    template <typename Found, typename Chain>
    stage_type& stage_in(Chain& chain) noexcept {
        return catenae::stage<Found>(chain).inner();
    }

    /// The stage's part of a chain's state, by the same.
    template <typename Found, typename Chain>
    const stage_type::state& state_in(const catenae::state_of<Chain>& state) noexcept {
        return held_type::inner_state(Chain::template stage_state<Found>(state));
    }

    int g_failed = 0;

    template <typename Found, typename Chain>
    void run(const char* what, Chain chain, const design_type& first, std::vector<bin_type>& tables) {
        std::vector<catenae::memory_of<Chain>> memory(1);
        std::vector<bin_type>                  ring(chain.backing_sizes()[0]);
        chain.reset(memory[0].state, catenae::backing<stage_type>(ring));

        stage_type                         bare(first);
        std::vector<stage_type::state>     bare_state(1);
        std::vector<stage_type::workspace> bare_workspace(1);
        std::vector<bin_type>              bare_ring(bare.backing_size());
        bare.reset(bare_state[0], bare_ring);

        constexpr std::size_t calls = 400;
        std::vector<float>    through, direct;
        std::array<float, k_call * k_in>  in{};
        std::array<float, k_call * k_in>  halved{};
        std::array<float, k_call * k_out> out{};
        std::vector<float>                burst(k_hop * k_out);
        std::size_t                       answers_differ = 0;
        std::size_t                       unsettled      = 0;
        std::uint32_t                     index          = 0;
        for (std::size_t call = 0; call < calls; ++call) {
            if (call % 7 == 3) { // a new design before this call, in the slot the stage does not read
                ++index;
                const design_type next = design_into(
                    catenae::span<bin_type>(tables.data() + (index % 2u) * k_slot_bins, k_slot_bins), response_of(index));
                stage_in<Found>(chain).set_design(next); // through the chain
                bare.set_design(next);
            }
            input_of(call, in.data());
            for (std::size_t n = 0; n < in.size(); ++n) {
                halved[n] = in[n] * 0.5f; // the gain's product, exact
            }
            chain.process(memory[0], in, out); // a fixed extent through a frame-synchronous chain: its count is its type's
            through.insert(through.end(), out.begin(), out.end());
            const std::size_t made = bare.run(bare_state[0], bare_workspace[0], halved, burst);
            direct.insert(direct.end(), burst.begin(), burst.begin() + static_cast<std::ptrdiff_t>(made * k_out));
            const bool asked = stage_in<Found>(chain).settled(state_in<Found, Chain>(memory[0].state)); // through the chain
            const bool own   = bare.settled(bare_state[0]);
            answers_differ += asked != own ? 1u : 0u;
            unsettled += asked ? 0u : 1u;
        }
        // The chain's output is the bare stage's, Hop - 1 frames later, after the priming's zeros.
        constexpr std::size_t late     = (k_hop - 1) * k_out;
        std::size_t           compared = 0;
        std::size_t           differ   = 0;
        for (std::size_t n = 0; n + late < through.size() && n < direct.size(); ++n) {
            differ += differing(&through[n + late], &direct[n], 1);
            ++compared;
        }
        const bool ok = answers_differ == 0 && differ == 0 && unsettled != 0 && compared != 0 && index != 0;
        std::printf("%s\n      %u designs given through the chain in %zu calls; calls the stage was not settled after "
                    "%zu; calls the chain's answer is not the bare stage's %zu;\n      values compared %zu, differ "
                    "%zu; the chain's configuration %zu bytes, its state %zu, its workspace %zu\n",
                    what, static_cast<unsigned>(index), calls, unsettled, answers_differ, compared, differ,
                    sizeof(Chain), sizeof(catenae::state_of<Chain>), sizeof(catenae::workspace_of<Chain>));
        std::printf("%s  the settled question asked through the chain is the stage's own, and the output the bare "
                    "stage's %zu frames later\n",
                    ok ? "PASS" : "FAIL", k_hop - 1);
        g_failed += ok ? 0 : 1;
    }

    /// callbacks.h's callback over a stage that steps: it has always settled, so the release
    /// leaves in the callback that took, and with two slots the control side, given its turn
    /// before every callback, is never refused.
    void run_step() {
        using step_type = sketch2::partitioned_fir<float, k_in, k_out, k_hop, k_spread, sketch2::exchange::step>;
        std::vector<bin_type> tables(2 * k_slot_bins), twin_tables(2 * k_slot_bins);
        const auto            slot = [](std::vector<bin_type>& t, std::size_t s) {
            return catenae::span<bin_type>(t.data() + s * k_slot_bins, k_slot_bins);
        };
        step_type                         stage(design_into(slot(tables, 0), response_of(0)));
        step_type                         twin(design_into(slot(twin_tables, 0), response_of(0)));
        std::vector<step_type::state>     state(2);
        std::vector<step_type::workspace> workspace(2);
        std::vector<bin_type>             ring(stage.backing_size()), twin_ring(twin.backing_size());
        stage.reset(state[0], ring);
        twin.reset(state[1], twin_ring);
        exchange_type                    through;
        sketch::exchange_slots<2>        slots;
        std::array<float, k_call * k_in> in{};
        std::vector<float>               out(k_hop * k_out), want(k_hop * k_out);
        std::size_t                      refused = 0, differ = 0, values = 0, unsettled = 0;
        constexpr std::uint32_t          designs = 300;
        for (std::uint32_t call = 0; call < designs; ++call) {
            const std::size_t s = slots.acquire(through); // the control side's turn, a design ready
            if (s == sketch::exchange_slots<2>::none) {
                ++refused;
            }
            else {
                static_cast<void>(slots.post(through, s, design_into(slot(tables, s), response_of(call + 1u))));
                twin.set_design(design_into(slot(twin_tables, s), response_of(call + 1u)));
            }
            input_of(call, in.data());
            const std::size_t wrote = callback(stage, state[0], workspace[0], through, in, out);
            const std::size_t made  = twin.run(state[1], workspace[1], in, want);
            differ += wrote == made ? differing(out.data(), want.data(), wrote * k_out) : 1u;
            values += wrote * k_out;
            unsettled += stage.settled(state[0]) ? 0u : 1u;
        }
        const bool ok = refused == 0 && differ == 0 && unsettled == 0 && through.taken() == designs;
        std::printf("a stage that steps (exchange::step), bare, callbacks.h's callback, 2 slots, a design ready "
                    "before every callback\n      designs taken %u in %u callbacks; no slot free %zu times; calls "
                    "not settled after %zu; values %zu, differ from a stage given the same designs with no exchange "
                    "%zu\n",
                    static_cast<unsigned>(through.taken()), static_cast<unsigned>(designs), refused, unsettled, values,
                    differ);
        std::printf("%s  the same callback serves a stage that steps: it releases in the callback that took\n",
                    ok ? "PASS" : "FAIL");
        g_failed += ok ? 0 : 1;
    }

} // namespace

int main() {
    std::vector<bin_type> tables(3 * k_slot_bins);
    const design_type     first =
        design_into(catenae::span<bin_type>(tables.data() + 2 * k_slot_bins, k_slot_bins), response_of(0));
    std::printf("in a chain: gain<float, %zu> | steady{partitioned_fir<float, %zu, %zu, %zu, %zu, fade>}, the %s "
                "level\n",
                k_in, k_in, k_out, k_hop, k_spread, CATENAE_CHECKS == CATENAE_CHECKS_AUDIT ? "audit" : "boundary");
    run<held_type>("found by the holder's type: catenae::stage<steady<Stage>>(chain).inner(), "
                   "steady<Stage>::inner_state(Chain::stage_state<steady<Stage>>(state))",
                   catenae::chain(catenae::gain<float, k_in>(0.5f, 0u)) | catenae::steady{stage_type(first)}, first,
                   tables);
    run<reverb>("found by a name on the holder: catenae::stage<reverb>(chain).inner(), "
                "steady<Stage>::inner_state(Chain::stage_state<reverb>(state))",
                catenae::chain(catenae::gain<float, k_in>(0.5f, 0u))
                    | catenae::name<reverb>(catenae::steady{stage_type(first)}),
                first, tables);
    run_step();
    std::printf("%d FAIL\n", g_failed);
    return g_failed;
}
