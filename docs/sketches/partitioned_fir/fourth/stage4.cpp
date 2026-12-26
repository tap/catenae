// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir/fourth): the stage's other checks. `stage4 N` runs
// section N, and no argument all; each prints a table and a PASS or FAIL line.
//
//   1  the arithmetic, in each order of the sum, and calls of many lengths
//   2  a reset with a design waiting, two states through one configuration, a table written again
//      in its place, and a slot used again
//   3  the two tails, with a design set by the flush's first frame and inside it
//   4  a value that is not finite
//   5  the generic harness, bare, behind a gain and inside steady; and a chain's flush, with a
//      design set at random ahead of it, inside it and after it
//   6  the bytes each part takes
//   7  what the constants say, and what does not compile

#include <type_traits>

#include "catenae/chain.h"
#include "catenae/fft_fir.h"
#include "catenae/gain.h"
#include "catenae/steady.h"
#include "catenae_test/harness.h"
#include "rig4.h"
#include "structures.h"

namespace {

    using rig::held_design;
    using rig::runner;
    using sketch4::change;
    using sketch4::partitioned_fir;
    using sketch4::sum_order;
    using sketch4::take_up;

    // 1. The arithmetic.

    template <typename T, std::size_t Hop>
    model::matrix<T> matrix_3x2() { // path (i, o) at 2 i + o
        return {model::decaying<T>(40 * Hop + 17, 1), {},
                model::decaying<T>(Hop / 2 - 3, 3),   model::decaying<T>(2 * Hop + Hop / 3, 4),
                model::decaying<T>(3 * Hop, 5),       model::decaying<T>(3 * Hop + 1, 6)};
    }

    template <typename T, std::size_t Hop, sum_order Order>
    bool order_of(const char* name, const std::vector<T>& x, const std::vector<long double>& ref,
                  const std::vector<T>& want) {
        using Stage = partitioned_fir<T, 3, 2, Hop, change::step, take_up::next_hop, Order>;
        const model::matrix<T>   h = matrix_3x2<T, Hop>();
        const held_design<Stage> d(h, h[0].size());
        const std::vector<T>     whole  = rig::through<Stage>(*d.design, x);
        const std::size_t        frames = x.size() / 3;
        std::size_t              moved  = 0;
        std::size_t              runs   = 0;
        for (const std::size_t call :
             {std::size_t{1}, std::size_t{7}, std::size_t{64}, Hop, Hop + 1, 3 * Hop,
              std::size_t{0}, std::size_t{0}, std::size_t{0}}) {
            runner<Stage>  r(*d.design);
            std::vector<T> out;
            model::noise   sizes(100 + runs++);
            for (std::size_t at = 0; at < frames;) {
                const std::size_t n =
                    std::min(call != 0 ? call : sizes.bits() % (6 * Hop), frames - at);
                r.run(x.data() + at * 3, n, out);
                at += n;
            }
            moved += out.size() == whole.size() ? rig::unlike(out.data(), whole.data(), out.size())
                                                : out.size();
        }
        const double      e     = rig::worst_db(whole.data(), ref);
        const std::size_t other = rig::unlike(whole.data(), want.data(), whole.size());
        const bool        ok = e < (sizeof(T) == 4 ? -125.0 : -290.0) && moved == 0 && other == 0;
        std::printf("  %-6s Hop %3zu  %-28s %8.1f dB   %zu moved by %zu splits   %zu of %zu%s\n",
                    rig::type_name<T>(), Hop, name, e, moved, runs, other, whole.size(),
                    ok ? "" : "   <- FAIL");
        return ok;
    }

    template <typename T, std::size_t Hop>
    bool arithmetic() {
        const std::size_t              frames = 60 * Hop;
        const std::vector<T>           x      = model::noise_input<T>(frames, 3, 7);
        const model::matrix<T>         h      = matrix_3x2<T, Hop>();
        const std::vector<long double> ref    = model::direct(h, 3, 2, x, 0, frames);
        const model::naive<T, Hop>     words(3, 2, x);
        const std::vector<T>           newest = words.output(h, true);
        const std::vector<T>           oldest = words.output(h);
        using old              = structures::stage<structures::strided<T, 3, 2, Hop, 3>>;
        const std::vector<T> c = [&] { // the structures' sketch's C, over a table of its own
            typename old::design_type::spec_type spec{};
            std::array<std::size_t, 6>           taps{};
            for (std::size_t p = 0; p < 6; ++p) {
                spec.responses[p] = catenae::span<const T>(h[p]);
                taps[p]           = h[p].size();
            }
            std::vector<typename old::bin_type> table(old::design_type::table_size_for(taps));
            const auto                          design =
                old::design_type::from_spec(spec, catenae::span<typename old::bin_type>(table), {});
            return rig::through<old>(*design, x);
        }();
        bool ok = order_of<T, Hop, sum_order::input_newest>("input by input, newest first", x, ref,
                                                            newest);
        ok      = order_of<T, Hop, sum_order::input_oldest>("input by input, oldest first", x, ref,
                                                            oldest)
             && ok;
        return order_of<T, Hop, sum_order::draft>("the draft's order", x, ref, c) && ok;
    }

    void section1() {
        std::printf(
            "1. 3 in, 2 out, paths of 40 Hop + 17 taps, none, Hop/2 - 3, 2 Hop + Hop/3, 3 Hop and "
            "3 "
            "Hop + 1:\n   the largest error re the peak of the convolution in long double; the "
            "values moved by calls\n   of 1, 7, 64, Hop, Hop + 1 and 3 Hop frames and three random "
            "runs to 6 Hop; and the values\n   whose bits are not the naive model's (the first "
            "two) "
            "or the structures' sketch's (the third).\n\n");
        bool ok = arithmetic<float, 64>();
        ok      = arithmetic<float, 256>() && ok;
        ok      = arithmetic<float, 480>() && ok;
        ok      = arithmetic<double, 64>() && ok;
        ok      = arithmetic<double, 256>() && ok;
        ok      = arithmetic<double, 480>() && ok;
        rig::verdict(ok, "1: each order is the convolution, and no split moves a bit; two "
                         "are the naive model's bits, the draft's the structures' sketch's");
    }


    // 2. What the simpler rule could lose.

    /// Mono, Hop 64, float; `Stage` a kind and a rule.
    template <typename Stage>
    bool contexts(const char* name) {
        using T                         = float;
        constexpr std::size_t    Hop    = 64;
        const model::matrix<T>   a_taps = {model::decaying<T>(20 * Hop, 31)};
        const model::matrix<T>   b_taps = {model::decaying<T>(20 * Hop, 32)};
        const model::matrix<T>   c_taps = {model::decaying<T>(20 * Hop, 33)};
        const std::vector<T>     x      = model::noise_input<T>(60 * Hop, 1, 34);
        const held_design<Stage> a(a_taps, 20 * Hop);
        const held_design<Stage> b(b_taps, 20 * Hop);
        const held_design<Stage> c(c_taps, 20 * Hop);
        const std::vector<T>     only_a = rig::through<Stage>(*a.design, x);
        const std::vector<T>     only_b = rig::through<Stage>(*b.design, x);
        const std::vector<T>     only_c = rig::through<Stage>(*c.design, x);
        bool                     ok     = true;
        const auto               check  = [&](bool good, const char* what) {
            std::printf("  %-20s %s%s\n", name, what, good ? "" : "   <- FAIL");
            ok = ok && good;
        };
        const auto hop_is = [&](const std::vector<T>& out, std::size_t k, const std::vector<T>& y) {
            return rig::unlike(out.data() + k * Hop, y.data() + k * Hop, Hop) == 0;
        };
        { // A reset 10 frames into a hop with a design waiting, over a state that a NaN spoiled.
            runner<Stage>  r(*a.design);
            std::vector<T> out;
            std::vector<T> bad(5 * Hop + 10, std::numeric_limits<T>::quiet_NaN());
            r.run(bad.data(), bad.size(), out);
            r.stage.set_design(*b.design);
            r.reset();
            const bool settled = r.stage.settled(*r.state);
            out.clear();
            r.run(x.data(), x.size(), out);
            check(settled && rig::unlike(out.data(), only_b.data(), out.size()) == 0,
                  "a reset with a design waiting: the design's own output from rest, none faded");
        }
        { // Set after the reset and before the first call.
            runner<Stage>  r(*a.design);
            std::vector<T> out;
            r.stage.set_design(*b.design);
            r.run(x.data(), x.size(), out);
            const bool first = hop_is(out, 0, only_b);
            const bool rest =
                rig::unlike(out.data() + Hop, only_b.data() + Hop, out.size() - Hop) == 0;
            check(rest && first == !Stage::fades,
                  Stage::fades ? "set before the first call: hop 0 a fade, the rest the design's"
                               : "set before the first call: hop 0 on the design's, whole");
        }
        { // One call of 9 hops and a half, with a design set 20 frames into a hop before it.
            runner<Stage>  r(*a.design);
            std::vector<T> out;
            r.run(x.data(), 10 * Hop + 20, out);
            r.stage.set_design(*b.design);
            r.run(x.data() + 10 * Hop + 20, 9 * Hop + 12, out);
            std::size_t first = 0; // the first hop that is the new design's, whole
            for (std::size_t k = 0; k < 19; ++k) {
                first = hop_is(out, k, only_b) ? first : k + 1;
            }
            char line[96];
            std::snprintf(
                line, sizeof line,
                "set 20 frames into hop 10, a call of 9 hops: the new design's from hop %zu",
                first);
            check(r.stage.settled(*r.state) && first >= 10 && first <= 12, line);
        }
        { // Two states through one configuration, one mid-hop and one between hops.
            runner<Stage>  r(*a.design);
            runner<Stage>  other(*a.design);
            std::vector<T> out;
            std::vector<T> out2;
            r.run(x.data(), 10 * Hop, out);
            other.run(x.data(), 10 * Hop + 40, out2);
            r.stage.set_design(*b.design);
            std::string answers;
            for (std::size_t call = 0; call < 12; ++call) {
                if (call < 9) {
                    answers += r.stage.settled(*r.state) ? '1' : '0';
                    answers += r.stage.settled(*other.state) ? '1' : '0';
                    answers += ' ';
                }
                r.run(x.data() + 10 * Hop + call * 16, 16, out);
                const std::size_t at = out2.size();
                out2.resize(at + Stage::outputs_for(*other.state, 16));
                static_cast<void>(
                    r.stage.run(*other.state, *other.ws,
                                catenae::span<const T>(x.data() + 10 * Hop + 40 + call * 16, 16),
                                catenae::span<T>(out2.data() + at, out2.size() - at)));
            }
            const std::size_t late = Stage::fades ? 12 : 11;
            const bool        good = hop_is(out, 11, only_b) && hop_is(out2, late, only_b)
                              && r.stage.settled(*r.state) && r.stage.settled(*other.state);
            char line[128];
            std::snprintf(line, sizeof line,
                          "two states, set before calls of 16: settled() a call, each %s",
                          answers.c_str());
            check(good, line);
        }
        { // The table in use written again in its place 20 frames into hop 10, nothing set.
            held_design<Stage> d(a_taps, 20 * Hop);
            runner<Stage>      r(*d.design);
            std::vector<T>     out;
            r.run(x.data(), 10 * Hop + 20, out);
            std::copy(c.table.begin(), c.table.end(), d.table.begin());
            r.run(x.data() + 10 * Hop + 20, 9 * Hop, out);
            check(
                hop_is(out, 9, only_a) && hop_is(out, 10, only_c) && hop_is(out, 18, only_c),
                "a table written again in its place inside hop 10: hop 10 its new values', whole");
        }
        { // The table in use with fewer partitions, by from_table(): one pointer, other counts.
            using design     = typename Stage::design_type;
            using view       = sketch4::sized_table_view<typename Stage::bin_type>;
            const design cut = design::from_table(view::over(a.table.data(), 3 * design::bins),
                                                  {{3}}, 7 * design::partition)
                                   .value();
            const std::vector<T> only_cut = rig::through<Stage>(cut, x);
            runner<Stage>        r(*a.design);
            std::vector<T>       out;
            r.run(x.data(), 10 * Hop, out);
            r.stage.set_design(cut);
            const bool settled = r.stage.settled(*r.state);
            r.run(x.data() + 10 * Hop, 10 * Hop, out);
            const bool whole = hop_is(out, 10, only_cut);
            check(hop_is(out, 11, only_cut) && whole == !Stage::fades && settled == !Stage::fades
                      && r.stage.settled(*r.state),
                  Stage::fades
                      ? "the same table with fewer partitions: another design, faded to"
                      : "the same table with fewer partitions: another design, stepped to");
        }
        { // A slot used again under one view: a to b, a's slot rewritten once settled, then a's
          // view.
            held_design<Stage> slot(a_taps, 20 * Hop);
            runner<Stage>      r(*slot.design);
            std::vector<T>     out;
            r.run(x.data(), 10 * Hop, out);
            r.stage.set_design(*b.design);
            std::size_t waited = 0;
            while (!r.stage.settled(*r.state)) {
                r.run(x.data() + out.size() + r.state->count, 16, out);
                ++waited;
            }
            std::copy(c.table.begin(), c.table.end(), slot.table.begin());
            r.stage.set_design(*slot.design); // a's view, c's values
            const std::size_t at = out.size() + r.state->count;
            r.run(x.data() + at, 30 * Hop - at, out);
            char line[128];
            std::snprintf(line, sizeof line,
                          "a slot written again once settled (%zu calls of 16) and its view set: "
                          "heard%s",
                          waited, Stage::fades ? ", faded to" : "");
            const std::size_t k     = waited == 0 ? 10 : 11; // the hop that takes c up
            const bool        faded = !hop_is(out, k, only_c) && !hop_is(out, k, only_b);
            check(hop_is(out, k + 1, only_c) && faded == Stage::fades
                      && (Stage::fades || hop_is(out, k, only_c)),
                  line);
        }
        return ok;
    }

    /// 2 by 2: a design of up to 6 partitions a path in a state bound for 4 is that of the taps cut
    /// to 4, from the hop that takes it up; and a design of fewer runs as itself.
    template <typename Stage>
    bool lengths(const char* name) {
        using T                      = float;
        constexpr std::size_t P      = 3 * Stage::hop;
        const std::size_t     taps[] = {6 * P, 5 * P - 7, 2 * P, 4 * P + 1};
        model::matrix<T>      whole;
        model::matrix<T>      cut;
        model::matrix<T>      before;
        for (std::size_t path = 0; path < 4; ++path) {
            whole.push_back(model::decaying<T>(taps[path], 50 + path));
            cut.push_back(whole.back());
            cut.back().resize(std::min(taps[path], 4 * P));
            before.push_back(model::decaying<T>((path + 1) * P, 60 + path));
        }
        const held_design<Stage> a(before, 4 * P);
        const held_design<Stage> longer(whole, 6 * P);
        const held_design<Stage> held(cut, 4 * P);
        const std::vector<T>     x = model::noise_input<T>(60 * Stage::hop, 2, 61);
        std::vector<T>           out[2];
        for (std::size_t which = 0; which < 2; ++which) {
            runner<Stage> r(*a.design);
            r.run(x.data(), 20 * Stage::hop + 5, out[which]);
            r.stage.set_design(which == 0 ? *longer.design : *held.design);
            r.run(x.data() + (20 * Stage::hop + 5) * 2, 40 * Stage::hop - 5, out[which]);
        }
        const std::size_t moved = rig::unlike(out[0].data(), out[1].data(), out[0].size());
        std::printf(
            "  %-20s 6 partitions in a state bound for 4: %zu values unlike the taps' cut to "
            "4%s\n",
            name, moved, moved == 0 ? "" : "   <- FAIL");
        return moved == 0;
    }

    void section2() {
        std::printf("2. Mono, Hop 64, float, 20 hops of taps; the last two 2 by 2.\n\n");
        bool ok = contexts<partitioned_fir<float, 1, 1, 64>>("next hop, step");
        ok      = contexts<partitioned_fir<float, 1, 1, 64, change::fade>>("next hop, fade") && ok;
        ok      = contexts<partitioned_fir<float, 1, 1, 64, change::step, take_up::first_frame>>(
                 "first frame, step")
             && ok;
        ok = contexts<partitioned_fir<float, 1, 1, 64, change::fade, take_up::first_frame>>(
                 "first frame, fade")
             && ok;
        ok = lengths<partitioned_fir<float, 2, 2, 64>>("next hop, step") && ok;
        ok = lengths<partitioned_fir<float, 2, 2, 64, change::fade>>("next hop, fade") && ok;
        rig::verdict(ok, "2: a reset, a long call, two states, and tables written again");
    }


    // 3. The tail.

    /// Whether v is a zero of either sign.
    template <typename T>
    bool is_zero(T v) {
        return !(v < T{}) && !(v > T{});
    }

    /// The frames after the input's last to the last that is not zero, a design set `after` frames
    /// after that last one (-1: none), in calls of `call`.
    template <typename Stage>
    std::size_t ring_of(const held_design<Stage>& from, const held_design<Stage>* to,
                        std::size_t frames, std::size_t set, std::size_t call) {
        using T          = typename Stage::value_type;
        std::vector<T> x = model::noise_input<T>(frames - 1, 1, 5 + frames);
        x.push_back(static_cast<T>(0.5)); // the last frame is not a zero
        x.resize(frames + 60 * Stage::hop);
        runner<Stage>  r(*from.design);
        std::vector<T> out;
        for (std::size_t at = 0; at < x.size();) {
            if (to != nullptr && at == set) {
                r.stage.set_design(*to->design);
            }
            std::size_t n = std::min(call, x.size() - at);
            n             = to != nullptr && at < set ? std::min(n, set - at) : n;
            r.run(x.data() + at, n, out);
            at += n;
        }
        std::size_t last = 0;
        for (std::size_t n = 0; n < out.size(); ++n) {
            last = is_zero(out[n]) ? last : n + 1;
        }
        return last > frames ? last - frames : 0;
    }

    template <typename T, change C, take_up W>
    bool tails(const char* name) {
        constexpr std::size_t Hop   = 64;
        using Stage                 = partitioned_fir<T, 1, 1, Hop, C, W>;
        bool              ok        = true;
        const std::size_t lengths[] = {0, 1, 3 * Hop, 3 * Hop + 1, 10 * Hop, 30 * Hop};
        std::printf("  %-6s %-18s", rig::type_name<T>(), name);
        for (const std::size_t taps : lengths) {
            const held_design<Stage> now({model::decaying<T>(taps, 9)}, 30 * Hop);
            const std::size_t        stated = Stage(*now.design).practical_tail_frames();
            const std::size_t        exact  = Stage(*now.design).tail_frames();
            std::size_t              most   = 0; // set by the flush's first frame, or not at all
            std::size_t              inside = 0; // set inside the flush: past where it stops
            for (const std::size_t before : {std::size_t{1}, std::size_t{12 * Hop}, 30 * Hop}) {
                const held_design<Stage> old({model::decaying<T>(before, 8)}, 30 * Hop);
                for (const std::size_t frames :
                     {40 * Hop, 40 * Hop + 1, 40 * Hop + 17, 41 * Hop - 1}) {
                    for (const std::size_t call : {std::size_t{8}, 3 * Hop}) {
                        most = std::max(most, ring_of<Stage>(now, nullptr, frames, 0, call));
                        for (const std::size_t ago : {0u, 1u, 9u, 63u, 64u}) {
                            most = std::max(most,
                                            ring_of<Stage>(old, &now, frames, frames - ago, call));
                        }
                        for (const std::size_t in :
                             {std::size_t{1}, std::size_t{63}, std::size_t{64}, std::size_t{100},
                              std::size_t{300}}) {
                            const std::size_t end =
                                ring_of<Stage>(old, &now, frames, frames + in, call);
                            const std::size_t fed = std::max(stated, in);
                            inside                = std::max(inside, end > fed ? end - fed : 0);
                            ok                    = ok && end <= exact;
                        }
                    }
                }
            }
            std::printf("  %4zu %4zu +%-4zu%s", stated, most, inside,
                        most > stated ? "<-FAIL" : "");
            ok = ok && most <= stated && most <= exact && stated <= exact;
        }
        std::printf("\n");
        return ok;
    }

    void section3() {
        std::printf(
            "3. Mono, Hop 64: noise that ends at a hop's end, 1 and 17 frames past one and 1 "
            "short\n"
            "   of one, then zeros. For a design of 0, 1, 3 Hop, 3 Hop + 1, 10 Hop and 30 "
            "Hop taps\n"
            "   in a ring bound for 30 Hop: the practical tail it states; the most frames "
            "past the\n"
            "   input's last that are not zero, with the design there throughout or set in "
            "place of\n"
            "   one of 1, 12 Hop or 30 Hop taps 0, 1, 9, 63 or 64 frames before the input's "
            "end;\n"
            "   and, where it is set 1, 63, 64, 100 or 300 frames after the input's end, "
            "inside the\n"
            "   flush, the most such frames past the later of the set and that tail. The "
            "exact tail,\n"
            "   %zu frames, holds every one.\n"
            "\n",
            partitioned_fir<float, 1, 1, 64>(
                *held_design<partitioned_fir<float, 1, 1, 64>>({{}}, std::size_t{30} * 64).design)
                .tail_frames());
        bool ok = tails<float, change::step, take_up::next_hop>("next hop, step");
        ok      = tails<float, change::fade, take_up::next_hop>("next hop, fade") && ok;
        ok      = tails<float, change::step, take_up::first_frame>("first frame, step") && ok;
        ok      = tails<float, change::fade, take_up::first_frame>("first frame, fade") && ok;
        ok      = tails<double, change::step, take_up::next_hop>("next hop, step") && ok;
        ok      = tails<double, change::fade, take_up::next_hop>("next hop, fade") && ok;
        rig::verdict(ok,
                     "3: exact zeros past the practical tail for a design set no later than the "
                     "flush's first frame, and past the exact one for a design set anywhere");
    }


    // 4. A value that is not finite.

    void section4() {
        constexpr std::size_t Hop = 64;
        using Stage               = partitioned_fir<float, 2, 2, Hop>;
        std::printf("4. 2 by 2, Hop 64: one NaN in input 0 at frame 20 Hop + 5, paths (0,0) of 7 "
                    "hops, (0,1) none,\n   (1,0) of 3 hops, (1,1) of 7.\n\n");
        const model::matrix<float> h      = {model::decaying<float>(7 * Hop, 1),
                                             {},
                                             model::decaying<float>(3 * Hop, 2),
                                             model::decaying<float>(7 * Hop, 3)};
        const model::matrix<float> longer = {
            model::decaying<float>(40 * Hop, 4), {}, {}, model::decaying<float>(7 * Hop, 5)};
        const held_design<Stage> d(h, 40 * Hop);
        const held_design<Stage> l(longer, 40 * Hop);
        std::vector<float>       x = model::noise_input<float>(120 * Hop, 2, 6);
        x[(20 * Hop + 5) * 2]      = std::numeric_limits<float>::quiet_NaN();
        runner<Stage>      r(*d.design);
        std::vector<float> out;
        r.run(x.data(), 60 * Hop, out);
        r.stage.set_design(*l.design); // 40 hops after: reads back to 39 + 3 hops
        r.run(x.data() + 60 * Hop * 2, 60 * Hop, out);
        std::vector<std::size_t> spoiled[2];
        for (std::size_t k = 0; k < 120; ++k) {
            for (std::size_t o = 0; o < 2; ++o) {
                std::size_t bad = 0;
                for (std::size_t n = 0; n < Hop; ++n) {
                    bad += sketch4::parts::is_finite(out[(k * Hop + n) * 2 + o]) ? 0u : 1u;
                }
                if (bad != 0) {
                    spoiled[o].push_back(k);
                    if (bad != Hop) {
                        std::printf("  a hop spoiled in part\n");
                    }
                }
            }
        }
        std::printf("  output 0: %zu hops, from %zu:", spoiled[0].size(), spoiled[0].front());
        for (const std::size_t k : spoiled[0]) {
            std::printf(" %zu", k);
        }
        std::printf("\n  output 1: %zu hops\n", spoiled[1].size());
        // P = 3: hops 20 to 29, 3 P + 1 of them; P = 14 set at hop 60: to 20 + 3 P = 62.
        const bool ok = spoiled[0].size() == 13 && spoiled[0][9] == 29 && spoiled[0][10] == 60
                        && spoiled[0][12] == 62 && spoiled[1].empty();
        rig::verdict(ok,
                     "4: a NaN spoils the 3 P + 1 hops from its own of each output its input has "
                     "a path to, and a longer design set later reads it again");
    }


    // 5. The generic harness, and a flush.

    template <typename Stage>
    bool harness_over(const char* what, const Stage& stage) {
        const ::testing::AssertionResult results[] = {
            catenae_test::reset_ignores_storage(stage), catenae_test::counts_are_exact(stage),
            catenae_test::arrival_numbers_hold(stage, true),
            catenae_test::splitting_is_bit_exact(stage)};
        bool ok = true;
        std::printf("  %-56s", what);
        for (const auto& result : results) {
            std::printf(" %s", result ? "pass" : "FAIL");
            ok = ok && result;
        }
        std::printf("\n");
        for (const auto& result : results) {
            if (!result) {
                std::printf("      %s\n", result.message());
            }
        }
        return ok;
    }

    template <typename T, std::size_t In, std::size_t Out, std::size_t Hop, change C, take_up W>
    bool harness_at() {
        using Stage = partitioned_fir<T, In, Out, Hop, C, W>;
        model::matrix<T> h;
        for (std::size_t path = 0; path < In * Out; ++path) {
            const std::size_t taps[4] = {9 * Hop + 9, Hop, 0, 5 * Hop};
            h.push_back(model::decaying<T>(taps[path % 4], 81 + path));
        }
        const held_design<Stage> d(h, 9 * Hop + 9);
        const Stage              stage(*d.design);
        char                     what[128];
        const char* const        kind = C == change::fade ? "fade" : "step";
        const char* const        rule = W == take_up::next_hop ? "next" : "first";
        const auto               name = [&](const char* form) {
            std::snprintf(what, sizeof what, "%s, %zu by %zu, Hop %zu, %s, %s, %s",
                                        rig::type_name<T>(), In, Out, Hop, kind, rule, form);
            return what;
        };
        bool                       ok = harness_over(name("bare"), stage);
        const catenae::gain<T, In> trim(static_cast<T>(0.5), 0u);
        ok = harness_over(name("gain | stage"), catenae::chain(trim) | stage) && ok;
        if constexpr (In == Out) {
            ok = harness_over(name("steady"), catenae::steady{stage}) && ok;
            ok = harness_over(name("gain | steady"), catenae::chain(trim) | catenae::steady{stage})
                 && ok;
        }
        return ok;
    }

    /// `gain | stage`, a design set 20 frames before the input's end, flushed in pieces of `piece`
    /// frames of output, against the same chain given the zeros by hand.
    template <typename T, change C, take_up W, bool Steady>
    bool flush_of(const char* name, std::size_t before, std::size_t after) {
        constexpr std::size_t Hop = 64;
        using Stage               = partitioned_fir<T, 1, 1, Hop, C, W>;
        const held_design<Stage>  a({model::decaying<T>(before, 3)}, 30 * Hop);
        const held_design<Stage>  b({model::decaying<T>(after, 4)}, 30 * Hop);
        const catenae::gain<T, 1> trim(static_cast<T>(0.5), 0u);
        const auto                made = [&] {
            if constexpr (Steady) {
                return catenae::chain(trim) | catenae::steady{Stage(*a.design)};
            }
            else {
                return catenae::chain(trim) | Stage(*a.design);
            }
        }();
        auto       chain         = made;
        const auto change_design = [&] {
            if constexpr (Steady) {
                using held = catenae::steady<Stage>;
                catenae::stage<held>(chain).inner().set_design(*b.design);
            }
            else {
                catenae::apply_design<Stage>(chain, *b.design);
            }
        };
        using chain_t = std::remove_const_t<decltype(made)>;
        std::vector<typename Stage::bin_type> ring(Stage::backing_size_for(30 * 3 * Hop));
        const auto                            st = std::make_unique<typename chain_t::state>();
        const auto                            ws = std::make_unique<typename chain_t::workspace>();
        const std::size_t                     frames = 40 * Hop + 17;
        std::vector<T>                        x      = model::noise_input<T>(frames, 1, 11);
        const std::size_t                     zeros  = 100 * Hop;
        std::vector<T>                        want(frames + zeros + Hop);
        std::vector<T>                        got(want.size());
        const auto                            play = [&](std::vector<T>& out) {
            chain = made;
            chain.reset(*st, catenae::backing<Stage>(ring));
            std::size_t n = chain.process(*st, *ws, catenae::span<const T>(x.data(), frames - 20),
                                                                     catenae::span<T>(out));
            change_design();
            n += chain.process(*st, *ws, catenae::span<const T>(x.data() + frames - 20, 20),
                                                          catenae::span<T>(out).subspan(n));
            return n;
        };
        std::size_t          given = play(want);
        const std::vector<T> silence(zeros);
        given += chain.process(*st, *ws, catenae::span<const T>(silence),
                               catenae::span<T>(want).subspan(given));
        std::size_t       flushed = play(got);
        const std::size_t from    = flushed;
        const std::size_t piece   = 100;
        while (chain.flush_remaining(*st) > 0) {
            flushed += chain.flush(*st, *ws, catenae::span<T>(got).subspan(flushed, piece));
        }
        const bool  same = rig::unlike(got.data(), want.data(), flushed) == 0;
        std::size_t left = 0;
        for (std::size_t n = flushed; n < given; ++n) {
            left += is_zero(want[n]) ? 0u : 1u;
        }
        std::printf(
            "  %-6s %-28s %4zu to %4zu taps: %4zu frames flushed, the bits %s; %zu left past "
            "them\n",
            rig::type_name<T>(), name, before, after, flushed - from,
            same ? "zero-padding's" : "ANOTHER", left);
        return same && left == 0;
    }

    /// What random flushes left out, by the partitions of the design set: 0 to 4.
    struct short_flushes {
        std::array<std::size_t, 5> left{}; ///< runs a longer flush would have written more in
        std::array<std::size_t, 5> runs{};
    };

    enum class set_at : std::uint8_t { ahead, inside, after };

    /// `gain | stage` at Hop 16, a ring bound for 4 partitions: noise of 1 to 8 hops, a flush to
    /// `which` tail in pieces, and a design of 0 to 4 partitions set ahead of the flush, inside it
    /// or once it is finished, the zeros going on. Held against the same calls with no flush, only
    /// zeros: the same bits, and nothing but zeros past where the flush stopped.
    template <change C, take_up W, bool Steady>
    short_flushes random_flushes(catenae::tail which, set_at where) {
        constexpr std::size_t   Hop       = 16;
        constexpr std::uint32_t k_most    = 4;
        constexpr std::size_t   k_longest = k_most * 3 * Hop;
        using Stage                       = partitioned_fir<float, 1, 1, Hop, C, W>;
        using design                      = typename Stage::design_type;
        model::noise                          from(77);
        short_flushes                         found;
        std::vector<typename Stage::bin_type> tables[2], rings[2];
        for (std::size_t n = 0; n < 2; ++n) {
            tables[n].resize(k_most * design::bins);
            rings[n].resize(Stage::backing_size_for(k_longest));
        }
        const auto made = [&](std::size_t slot, std::size_t partitions) {
            const std::size_t taps =
                partitions == 0 ? 0 : (partitions - 1) * 3 * Hop + 1 + from.bits() % (3 * Hop);
            const std::vector<float> h = model::noise_input<float>(taps, 1, from.bits());
            return *design::from_spec(
                typename design::spec_type{}.with_response(0, 0, h).with_longest_taps(k_longest),
                catenae::span<typename Stage::bin_type>(tables[slot]));
        };
        for (std::size_t run = 0; run < 1500; ++run) {
            const design      a     = made(0, 1 + from.bits() % k_most);
            const std::size_t count = from.bits() % (k_most + 1);
            const design      b     = made(1, count);
            auto              chain = [&] {
                const catenae::gain<float, 1> trim(0.5f, 0u);
                if constexpr (Steady) {
                    return catenae::chain(trim) | catenae::steady{Stage(a)};
                }
                else {
                    return catenae::chain(trim) | Stage(a);
                }
            }();
            const auto set = [&] {
                if constexpr (Steady) {
                    catenae::stage<catenae::steady<Stage>>(chain).inner().set_design(b);
                }
                else {
                    catenae::apply_design<Stage>(chain, b);
                }
            };
            using memory                         = catenae::memory_of<decltype(chain)>;
            const std::unique_ptr<memory> m[2]   = {std::make_unique<memory>(),
                                                    std::make_unique<memory>()};
            const std::size_t             frames = 1 + from.bits() % (8 * Hop);
            const std::vector<float>      x      = model::noise_input<float>(frames, 1, run);
            const std::vector<float>      zeros(40 * Hop);
            std::vector<float>            out[2] = {std::vector<float>(80 * Hop),
                                                    std::vector<float>(80 * Hop)};
            std::size_t                   n[2]   = {0, 0};
            const auto                    give = [&](std::size_t s, catenae::span<const float> in) {
                n[s] += chain.process(*m[s], in, catenae::span<float>(out[s]).subspan(n[s]));
            };
            const auto flush = [&] { // a piece, and the other's as many zeros
                const std::size_t before = m[0]->state.flushed;
                n[0] += chain.flush(
                    *m[0],
                    catenae::span<float>(out[0]).subspan(n[0], Hop + from.bits() % (2 * Hop)),
                    which);
                give(1, catenae::span<const float>(zeros).first(m[0]->state.flushed - before));
            };
            for (std::size_t s = 0; s < 2; ++s) {
                chain.reset(m[s]->state, catenae::backing<Stage>(rings[s]));
                give(s, x);
            }
            if (where == set_at::ahead) {
                set();
            }
            if (where == set_at::inside) {
                flush();
                set();
            }
            while (chain.flush_remaining(m[0]->state, which) > 0) {
                flush();
            }
            if (where == set_at::after) {
                set();
            }
            give(1, zeros);
            bool good = rig::unlike(out[0].data(), out[1].data(), n[0]) == 0;
            for (std::size_t k = n[0]; k < n[1]; ++k) {
                good = good && is_zero(out[1][k]);
            }
            ++found.runs[count];
            found.left[count] += good ? 0u : 1u;
        }
        return found;
    }

    template <change C, take_up W, bool Steady>
    bool flushes_of(const char* name) {
        bool ok = true;
        for (const catenae::tail which : {catenae::tail::exact, catenae::tail::practical}) {
            const bool exact = which == catenae::tail::exact;
            std::printf("  %-22s %-9s", name, exact ? "exact" : "practical");
            for (const set_at where : {set_at::ahead, set_at::inside, set_at::after}) {
                const short_flushes f    = random_flushes<C, W, Steady>(which, where);
                std::size_t         left = 0;
                for (std::size_t p = 0; p < f.left.size(); ++p) {
                    std::printf(" %3zu/%-3zu", f.left[p], f.runs[p]);
                    left += f.left[p];
                }
                std::printf(" %s", where == set_at::after ? "" : "|");
                ok = ok && (left == 0 || (!exact && where != set_at::ahead));
            }
            std::printf("\n");
        }
        return ok;
    }

    void section5() {
        std::printf("5. reset_ignores_storage, counts_are_exact, arrival_numbers_hold (exact), "
                    "splitting_is_bit_exact.\n\n");
        constexpr take_up next  = take_up::next_hop;
        constexpr take_up first = take_up::first_frame;
        bool              ok    = harness_at<float, 1, 1, 64, change::step, next>();
        ok                      = harness_at<float, 2, 2, 16, change::step, next>() && ok;
        ok                      = harness_at<float, 2, 2, 60, change::fade, next>() && ok;
        ok                      = harness_at<double, 2, 2, 64, change::fade, next>() && ok;
        ok                      = harness_at<double, 1, 2, 64, change::step, next>() && ok;
        ok                      = harness_at<float, 2, 1, 30, change::fade, next>() && ok;
        ok                      = harness_at<float, 2, 2, 64, change::fade, first>() && ok;
        ok                      = harness_at<double, 1, 1, 60, change::step, first>() && ok;
        std::printf(
            "\n  gain | stage and gain | steady{stage}, mono, Hop 64: a design set 20 frames "
            "before the input's end,\n  then the flush in pieces of 100 frames.\n");
        for (const std::size_t after : {std::size_t{0}, std::size_t{100}, std::size_t{1500}}) {
            ok = flush_of<float, change::step, next, false>("next, step", 1800, after) && ok;
            ok = flush_of<float, change::fade, next, false>("next, fade", 1800, after) && ok;
            ok = flush_of<double, change::fade, first, false>("first, fade", 1800, after) && ok;
            ok = flush_of<float, change::fade, next, true>("next, fade, in steady", 1800, after)
                 && ok;
        }
        std::printf(
            "\n  gain | stage at Hop 16, a ring bound for 4 partitions, 1,500 flushes a cell of "
            "five: how many\n  left something unheard, by the partitions of the design set, 0 to 4,"
            " "
            "ahead of the flush |\n  inside it | after it.\n");
        ok = flushes_of<change::step, next, false>("next, step") && ok;
        ok = flushes_of<change::fade, next, false>("next, fade") && ok;
        ok = flushes_of<change::step, first, false>("first, step") && ok;
        ok = flushes_of<change::fade, first, false>("first, fade") && ok;
        ok = flushes_of<change::fade, next, true>("next, fade, in steady") && ok;
        rig::verdict(ok, "5: the generic tests pass bare, behind a gain and inside steady; a flush "
                         "to either tail is zero-padding's output, whole, for a design set by its "
                         "first frame, and to the exact tail for one set at any time");
    }


    // 6. The bytes.

    template <std::size_t N, std::size_t Hop>
    void bytes(std::size_t taps, std::size_t paths) {
        using Step = partitioned_fir<float, N, N, Hop>;
        using Fade = partitioned_fir<float, N, N, Hop, change::fade>;
        using Old  = partitioned_fir<float, N, N, Hop, change::step, take_up::first_frame>;
        using Olds = partitioned_fir<float, N, N, Hop, change::fade, take_up::first_frame>;
        std::array<std::size_t, N * N> lengths{};
        for (std::size_t p = 0; p < N * N; ++p) {
            lengths[p] = paths == N * N || p % (N + 1) == 0 ? taps : 0;
        }
        const std::size_t table = Step::design_type::table_size_for(lengths) * 8;
        const std::size_t ring  = Step::backing_size_for(taps) * 8;
        std::printf(
            "  %3zu %6zu  %zu by %zu, %zu   %9zu %9zu %9zu   %6zu %6zu %6zu %6zu   %6zu %5zu\n",
            Hop, taps, N, N, paths, ring, table, ring + 2 * table, sizeof(typename Step::state),
            sizeof(typename Fade::state), sizeof(typename Old::state), sizeof(typename Olds::state),
            sizeof(typename Step::workspace), sizeof(Step));
    }

    void section6() {
        std::printf(
            "6. Bytes, float, pointers of 8 bytes: the ring, a table, the ring and two "
            "tables; the state of a\n   stage that steps and one that fades, under "
            "next_hop and under first_frame; the workspace; the\n   configuration.\n\n"
            "  Hop   taps  matrix, paths     ring     table    2 tables     step   fade   step "
            "  fade     work config\n");
        for (const std::size_t taps : {1920u, 4800u, 9600u, 24000u, 96000u}) {
            bytes<1, 128>(taps, 1);
            bytes<2, 128>(taps, 2);
            bytes<2, 128>(taps, 4);
            bytes<1, 512>(taps, 1);
            bytes<2, 512>(taps, 2);
            bytes<2, 512>(taps, 4);
        }
        using most = partitioned_fir<float, 124, 1, 64>;
        std::printf("\n  124 by 1, the most paths: a configuration of %zu bytes.\n\n",
                    sizeof(most));
    }


    // 7. Constants, and what does not compile.

    using mono = partitioned_fir<float, 1, 1, 64>;
    using spec = mono::spec_type;
    using view = sketch4::sized_table_view<mono::bin_type>;

    template <typename From, typename = void>
    struct takes_taps : std::false_type {};
    template <typename From>
    struct takes_taps<
        From, std::void_t<decltype(std::declval<spec>().with_response(0, 0, std::declval<From>()))>>
    : std::true_type {};

    static_assert(takes_taps<std::vector<float>&>::value, "a container that stands is taken");
    static_assert(takes_taps<std::array<float, 4>&>::value, "an array that stands is taken");
    static_assert(!takes_taps<std::array<float, 4>>::value, "a temporary array is refused");
    static_assert(!takes_taps<const std::array<float, 4>>::value, "a temporary array is refused");
    static_assert(!takes_taps<std::vector<float>>::value, "a temporary container is refused");
    static_assert(!takes_taps<float (&&)[4]>::value, "a temporary built-in array is refused");
    static_assert(!std::is_constructible<view, std::array<mono::bin_type, 4>>::value,
                  "a temporary table is refused");
    static_assert(!std::is_convertible<catenae::span<mono::bin_type>, view>::value,
                  "storage the caller wrote is viewed by an explicit entry");
    static_assert(catenae::holds_view<spec>::value && catenae::holds_view<mono>::value
                      && catenae::holds_view<mono::design_type>::value
                      && catenae::holds_view<view>::value,
                  "each is marked");
    static_assert(catenae::stage_traits<mono>::rate_ratio.up == 1, "the traits take the stage");
    static_assert(std::is_trivially_copyable<mono>::value
                      && std::is_trivially_copyable<spec>::value,
                  "a configuration and a spec copy as bytes");

    // Silence as a constant, for a state bound for 1,729 taps, 10 partitions of 192.
    constexpr auto k_silence = mono::design_type::silence(1729);
    static_assert(k_silence.has_value() && k_silence->most_partitions() == 10u
                      && k_silence->longest_partitions() == 0u,
                  "a constant design of silence");
    constexpr mono k_stage{*k_silence};
    static_assert(k_stage.backing_size() == (9 * 3 + 1) * 129
                      && k_stage.backing_size() == mono::backing_size_for(1729),
                  "the ring asked for");
    static_assert(mono::design_type::silence(0)->most_partitions() == 1u
                      && mono::backing_size_for(0) == 129u,
                  "a ring holds a partition at least");

    constexpr std::array<mono::bin_type, 129> k_table{};
    constexpr auto                            k_one = mono::design_type::from_table(k_table, {{1}});
    constexpr auto                            k_two = mono::design_type::from_table(k_table, {{2}});
    constexpr auto                            k_most =
        mono::design_type::from_table(k_table, {{1}}, std::size_t{0xFFFFFFFFu} * 192);
    static_assert(k_one.has_value(), "a constant table's design");
    static_assert(!k_two.has_value() && k_two.error() == catenae::status::size_mismatch,
                  "a table of another length: a status, in a constant expression");
    static_assert(!k_most.has_value() && k_most.error() == catenae::status::out_of_range,
                  "a ring whose spectra pass 32 bits");

    void section7() {
        const mono::design_type::spec_type none{};
        const auto                         made = mono::design_type::from_spec(none, {});
        const bool                         ok = made.has_value() && made->longest_partitions() == 0u
                        && made->most_partitions() == 1u
                        && mono(*made).tail_frames() == 4u * 64u - 1u;
        std::printf(
            "7. A default spec makes silence from no storage, bound for one partition: %s. The "
            "rest of the section\n   is static_asserts.\n",
            ok ? "yes" : "no");
        rig::verdict(ok, "7: the constants");
    }

} // namespace


int main(int argc, char** argv) {
    void (*const sections[])() = {section1, section2, section3, section4,
                                  section5, section6, section7};
    const long only            = argc > 1 ? std::strtol(argv[1], nullptr, 10) : 0;
    for (long n = 1; n <= 7; ++n) {
        if (only == 0 || only == n) {
            sections[n - 1]();
        }
    }
    return rig::g_ok ? 0 : 1;
}
