// Copyright 2026 Timothy Place
//
// An independent checker's driver over docs/sketches/partitioned_fir/second/partitioned_fir_sketch2.h:
// the stage's every output value against a second partitioned convolver written apart from it
// (myconv.h), bit for bit, and against the linear convolution in long double. Its inputs, its
// responses, its splits and its schedules of designs are its own.
//
// Every table but the ones the stage may still read is filled with NaN the moment the stage says
// it has settled (and, strictly, the moment a design is no longer the configuration's nor the one
// that made the last completed hop); every table has a tail of NaN past what the design asks for;
// every output buffer is NaN before the call and is exactly the size the call may write.

#include <algorithm>
#include <array>
#include <cinttypes>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <memory>
#include <vector>

#include "myconv.h"
#include "partitioned_fir_sketch2.h"

namespace {

    int g_fail = 0;

    void expect(bool ok, const char* what) {
        std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
        std::fflush(stdout);
        if (!ok) {
            ++g_fail;
        }
    }

    template <typename T>
    const char* type_name() {
        return sizeof(T) == sizeof(float) ? "float" : "double";
    }

    struct tally {
        std::size_t values = 0, differ = 0, hops = 0, faded = 0, sets = 0, rewrites = 0, resets = 0, zero_calls = 0,
                    calls = 0, settled_wrong = 0, written_wrong = 0, poisonings = 0, nan_out = 0;
        void add(const tally& o) {
            values += o.values;
            differ += o.differ;
            hops += o.hops;
            faded += o.faded;
            sets += o.sets;
            rewrites += o.rewrites;
            resets += o.resets;
            zero_calls += o.zero_calls;
            calls += o.calls;
            settled_wrong += o.settled_wrong;
            written_wrong += o.written_wrong;
            poisonings += o.poisonings;
            nan_out += o.nan_out;
        }
        bool clean() const {
            return differ == 0 && settled_wrong == 0 && written_wrong == 0 && nan_out == 0;
        }
    };

    enum class kind { set, rewrite, reset };

    struct event {
        kind        what;
        std::size_t design;
    };

    template <typename T, std::size_t In, std::size_t Out, std::size_t Hop, std::size_t Spread, sketch2::exchange X>
    struct rig {
        using stage_t  = sketch2::partitioned_fir<T, In, Out, Hop, Spread, X>;
        using design_t = typename stage_t::design_type;
        using bin_t    = mine::bin<T>;
        using taps_t   = mine::taps_of<T, In, Out>;

        static constexpr std::size_t k_tail = 37; // bins of NaN past what a design asks for

        struct made {
            taps_t                          taps;
            std::vector<bin_t>              pristine;
            std::unique_ptr<bin_t[]>        live;
            std::size_t                     used = 0;
            mine::design<T, In, Out, Hop>   ref;
            bool                            poisoned = false;
            bool                            in_double = false;
        };

        std::vector<made>     tables;
        std::vector<design_t> designs;
        std::size_t           most = 0;

        static T nan() {
            return std::numeric_limits<T>::quiet_NaN();
        }

        static bool is_nan(const bin_t& b) {
            return b.re != b.re && b.im != b.im;
        }

        // Taps of the lengths given, noise falling by `fall` a tap.
        static taps_t taps_of_lengths(const std::array<std::size_t, In * Out>& lengths, std::uint64_t seed, double fall = 0.99) {
            taps_t        t;
            mine::numbers from(seed);
            for (std::size_t path = 0; path < In * Out; ++path) {
                double level = 0.3;
                t[path].resize(lengths[path]);
                for (T& v : t[path]) {
                    v = static_cast<T>(from.sample() * level);
                    level *= fall;
                }
            }
            return t;
        }

        // The design of `taps` by the sketch's designer into storage of its own: the table NaN
        // before, a tail of NaN after. Returns false if the designer refused or wrote the tail.
        bool write(made& m, const taps_t& taps, bool first_time) {
            m.taps = taps;
            typename design_t::counts_type counts{};
            for (std::size_t path = 0; path < In * Out; ++path) {
                counts[path] = static_cast<std::uint32_t>(design_t::partitions_for(taps[path].size()));
            }
            const std::size_t used = design_t::table_size(counts);
            if (first_time) {
                m.used = used;
                m.live.reset(new bin_t[used + k_tail]);
            }
            else if (used != m.used) {
                return false;
            }
            for (std::size_t k = 0; k < used + k_tail; ++k) {
                m.live[k] = bin_t{nan(), nan()};
            }
            auto spec = typename stage_t::spec_type{}.with_most_partitions(static_cast<std::uint32_t>(most));
            for (std::size_t i = 0; i < In; ++i) {
                for (std::size_t o = 0; o < Out; ++o) {
                    spec = spec.with_response(i, o, m.taps[i * Out + o]);
                }
            }
            bool ok = true;
            if (m.in_double) {
                std::vector<catenae::complex<double>> work(design_t::double_workspace_size);
                const auto got = design_t::from_spec_double(
                    spec, catenae::span<bin_t>(m.live.get(), used + k_tail),
                    catenae::span<catenae::complex<double>, design_t::double_workspace_size>(work.data(), work.size()));
                ok = static_cast<bool>(got);
                if (ok) {
                    if (first_time) {
                        designs.push_back(*got);
                    }
                    else {
                        ok = got->same_as(designs[static_cast<std::size_t>(&m - tables.data())]);
                    }
                }
            }
            else {
                const auto got = design_t::from_spec(
                    spec, catenae::span<bin_t>(m.live.get(), used + k_tail),
                    catenae::span<typename design_t::scratch_type, design_t::scratch_size>(nullptr, std::size_t{0}));
                ok = static_cast<bool>(got);
                if (ok) {
                    if (first_time) {
                        designs.push_back(*got);
                    }
                    else {
                        ok = got->same_as(designs[static_cast<std::size_t>(&m - tables.data())]);
                    }
                }
            }
            for (std::size_t k = used; k < used + k_tail; ++k) {
                ok = ok && is_nan(m.live[k]);
            }
            for (std::size_t k = 0; k < used; ++k) {
                ok = ok && m.live[k].re == m.live[k].re && m.live[k].im == m.live[k].im;
            }
            m.pristine.assign(m.live.get(), m.live.get() + used);
            m.ref      = mine::design_of<T, In, Out, Hop>(m.taps, m.in_double);
            m.poisoned = false;
            return ok;
        }

        // The sketch's table against my design's partitions, by the packing the README states:
        // output after output, an output's inputs ascending, a path's partitions ascending.
        std::size_t table_differs(const made& m) const {
            std::size_t differ = 0;
            std::size_t at     = 0;
            for (std::size_t o = 0; o < Out; ++o) {
                for (std::size_t i = 0; i < In; ++i) {
                    for (const std::vector<bin_t>& part : m.ref.parts[i * Out + o]) {
                        for (std::size_t k = 0; k <= Hop; ++k) {
                            differ += mine::same_bits(part[k].re, m.live[at + k].re) ? 0u : 1u;
                            differ += mine::same_bits(part[k].im, m.live[at + k].im) ? 0u : 1u;
                        }
                        at += Hop + 1;
                    }
                }
            }
            return differ + (at == m.used ? 0u : 1u);
        }

        bool add(const std::array<std::size_t, In * Out>& lengths, std::uint64_t seed, bool in_double = false, double fall = 0.99) {
            tables.emplace_back();
            tables.back().in_double = in_double;
            return write(tables.back(), taps_of_lengths(lengths, seed, fall), true);
        }

        void poison(std::size_t d, tally& t) {
            made& m = tables[d];
            if (!m.poisoned) {
                for (std::size_t k = 0; k < m.used; ++k) {
                    m.live[k] = bin_t{nan(), nan()};
                }
                m.poisoned = true;
                ++t.poisonings;
            }
        }

        void restore(std::size_t d) {
            made& m = tables[d];
            if (m.poisoned) {
                std::copy(m.pristine.begin(), m.pristine.end(), m.live.get());
                m.poisoned = false;
            }
        }

        // Runs a schedule: `calls[c]` frames a call, `events[c]` before call c. `first` is the design
        // the stage is constructed with. `strict`: a table is NaN whenever it is neither the
        // configuration's nor, unsettled, the one that made the last completed hop.
        tally run(const std::vector<std::size_t>& calls, const std::vector<std::vector<event>>& events, std::size_t first,
                  std::uint64_t seed, bool strict, std::vector<T>* got_out = nullptr, std::vector<T>* in_out = nullptr,
                  std::vector<unsigned char>* faded_out = nullptr) {
            tally t;
            for (std::size_t d = 0; d < tables.size(); ++d) {
                restore(d);
            }
            stage_t stage(designs[first]);
            std::vector<bin_t> ring(stage_t::backing_size_for(most), bin_t{nan(), nan()});
            auto st = std::make_unique<typename stage_t::state>();
            auto ws = std::make_unique<typename stage_t::workspace>();
            stage.reset(*st, catenae::span<bin_t>(ring.data(), ring.size()));
            mine::convolver<T, In, Out, Hop> conv(most);
            std::size_t    cur = first;
            std::size_t    last = first; // the design that made the last completed hop
            std::vector<T> gather(Hop * In);
            std::size_t    gathered = 0;
            std::vector<T> got;
            std::vector<T> want;
            mine::numbers  from(seed ^ 0xABCDEFull);
            auto policy = [&]() {
                const bool settled  = stage.settled(*st);
                const bool expected = X == sketch2::exchange::step || last == cur;
                t.settled_wrong += settled == expected ? 0u : 1u;
                if (strict) {
                    for (std::size_t d = 0; d < tables.size(); ++d) {
                        // VERIFY_POISON_EARLY: the control, the old table poisoned before the stage says it has settled
                        if (d != cur && (settled || d != last || std::getenv("VERIFY_POISON_EARLY") != nullptr)) {
                            poison(d, t);
                        }
                    }
                }
            };
            policy();
            for (std::size_t c = 0; c < calls.size(); ++c) {
                for (const event& e : events[c]) {
                    switch (e.what) {
                        case kind::set:
                            restore(e.design);
                            stage.set_design(designs[e.design]);
                            cur = e.design;
                            ++t.sets;
                            break;
                        case kind::rewrite: { // the configuration's own table, written again in place and set again
                            std::array<std::size_t, In * Out> lengths{};
                            for (std::size_t path = 0; path < In * Out; ++path) {
                                lengths[path] = tables[cur].taps[path].size();
                            }
                            if (!write(tables[cur], taps_of_lengths(lengths, from.next()), false)) {
                                ++t.written_wrong;
                            }
                            stage.set_design(designs[cur]);
                            ++t.rewrites;
                            break;
                        }
                        default:
                            stage.reset(*st, catenae::span<bin_t>(ring.data(), ring.size()));
                            conv     = mine::convolver<T, In, Out, Hop>(most);
                            gathered = 0;
                            last     = cur;
                            ++t.resets;
                            break;
                    }
                    if (X == sketch2::exchange::step) {
                        last = cur;
                    }
                    policy();
                }
                const std::size_t n = calls[c];
                std::vector<T>    in(n * In);
                for (T& v : in) {
                    v = static_cast<T>(from.sample() * 0.5);
                }
                if (in_out != nullptr) {
                    in_out->insert(in_out->end(), in.begin(), in.end());
                }
                const std::size_t        room = stage_t::outputs_for(*st, n);
                std::unique_ptr<T[]>     out(new T[room * Out + 1]); // one more, so that a call of no output has an address
                for (std::size_t k = 0; k < room * Out; ++k) {
                    out[k] = nan();
                }
                const std::size_t written = stage.run(*st, *ws, catenae::span<const T>(in.data(), in.size()),
                                                      catenae::span<T>(out.get(), room * Out));
                t.written_wrong += written == room ? 0u : 1u;
                got.insert(got.end(), out.get(), out.get() + room * Out);
                ++t.calls;
                t.zero_calls += n == 0 ? 1u : 0u;
                for (std::size_t f = 0; f < n; ++f) {
                    std::copy(in.begin() + static_cast<std::ptrdiff_t>(f * In), in.begin() + static_cast<std::ptrdiff_t>((f + 1) * In),
                              gather.begin() + static_cast<std::ptrdiff_t>(gathered * In));
                    if (++gathered == Hop) {
                        gathered = 0;
                        conv.push(gather.data());
                        std::vector<T> a(Hop * Out);
                        const bool     fades = X == sketch2::exchange::fade && last != cur;
                        if (fades) {
                            std::vector<T> b(Hop * Out);
                            conv.sum(tables[last].ref, a.data());
                            conv.sum(tables[cur].ref, b.data());
                            mine::fade(a.data(), b.data(), Hop, Out);
                            ++t.faded;
                        }
                        else {
                            conv.sum(tables[cur].ref, a.data());
                        }
                        if (faded_out != nullptr) {
                            faded_out->push_back(fades ? 1 : 0);
                        }
                        last = cur;
                        want.insert(want.end(), a.begin(), a.end());
                        ++t.hops;
                    }
                }
                policy();
            }
            t.values = want.size();
            t.written_wrong += got.size() == want.size() ? 0u : 1u;
            for (std::size_t k = 0; k < std::min(got.size(), want.size()); ++k) {
                t.differ += mine::same_bits(got[k], want[k]) ? 0u : 1u;
                t.nan_out += got[k] == got[k] ? 0u : 1u;
            }
            if (got_out != nullptr) {
                *got_out = got;
            }
            return t;
        }
    };

    // The splits and the schedules of designs.
    void schedule(std::size_t hop, std::size_t frames, int mode, std::size_t designs, std::uint64_t seed, bool with_rewrites,
                  bool with_resets, std::vector<std::size_t>& calls, std::vector<std::vector<event>>& events) {
        mine::numbers from(seed);
        calls.clear();
        events.clear();
        const std::size_t fixed[] = {1, 7, hop - 1, hop + 1, hop, 3 * hop + 5};
        std::size_t       left    = frames;
        while (left > 0) {
            std::size_t n = 0;
            if (mode < 6) {
                n = fixed[mode];
            }
            else {
                const std::size_t pick = from.below(10);
                n = pick < 2 ? 0 : pick == 2 ? 1 : pick == 3 ? 7 : pick == 4 ? hop - 1 : pick == 5 ? hop + 1 : pick == 6 ? hop
                                                                                                               : from.below(2 * hop + 3);
            }
            n = std::min(n, left);
            left -= n;
            calls.push_back(n);
        }
        for (std::size_t c = 0; c < calls.size(); ++c) {
            std::vector<event> e;
            // About an event every 0.6 of a hop, wherever the calls fall.
            const std::size_t odds = std::max<std::size_t>(1, (6 * hop / 10) / std::max<std::size_t>(1, calls[c]));
            if (from.below(odds) == 0) {
                const std::size_t pick = from.below(20);
                if (pick < 9) {
                    e.push_back({kind::set, from.below(designs)});
                }
                else if (pick < 13) { // two with no call between: the first is never heard
                    e.push_back({kind::set, from.below(designs)});
                    e.push_back({kind::set, from.below(designs)});
                }
                else if (pick < 17) {
                    if (with_rewrites) {
                        e.push_back({kind::rewrite, 0});
                    }
                    else {
                        e.push_back({kind::set, from.below(designs)});
                    }
                }
                else if (pick < 19) { // another design, a table written again in place, and a third
                    e.push_back({kind::set, from.below(designs)});
                    if (with_rewrites) {
                        e.push_back({kind::rewrite, 0});
                    }
                    const std::size_t third = from.below(designs);
                    if (std::getenv("VERIFY_CALL_AFTER_REWRITE") == nullptr) {
                        e.push_back({kind::set, third});
                    }
                }
                else if (with_resets) {
                    e.push_back({kind::reset, 0});
                }
            }
            events.push_back(e);
        }
    }

    // Lengths of a design's paths, by a seed: absent, one tap, part of a hop, a hop, a hop and one,
    // several hops.
    template <std::size_t Paths>
    std::array<std::size_t, Paths> lengths_of(std::size_t hop, std::size_t most, std::uint64_t seed, bool none) {
        std::array<std::size_t, Paths> l{};
        mine::numbers                  from(seed);
        for (std::size_t& v : l) {
            const std::size_t pick = from.below(9);
            v = none ? 0
                     : pick == 0 ? 0
                                 : pick == 1 ? 1
                                             : pick == 2 ? hop / 2 + 1
                                                         : pick == 3 ? hop
                                                                     : pick == 4 ? hop + 1
                                                                                 : pick == 5 ? most * hop
                                                                                             : 1 + from.below(most * hop);
        }
        return l;
    }

    template <typename T, std::size_t In, std::size_t Out, std::size_t Hop, std::size_t Spread, sketch2::exchange X>
    tally matrix(std::size_t scenarios, std::size_t most, bool strict, std::uint64_t seed0) {
        tally total;
        std::size_t table_differs = 0;
        bool        made_all = true;
        for (std::size_t s = 0; s < scenarios; ++s) {
            rig<T, In, Out, Hop, Spread, X> r;
            r.most                    = most;
            const std::uint64_t seed  = seed0 * 1000003ull + s * 7919ull + Hop * 31ull + Spread;
            const std::size_t   count = 5;
            for (std::size_t d = 0; d < count; ++d) {
                // design 1 has no path at all; design 2's first path is absent; design 3 is one long path and short ones
                std::array<std::size_t, In * Out> l = lengths_of<In * Out>(Hop, most, seed + d * 101ull, d == 1);
                if (d == 2) {
                    l[0] = 0;
                    l[In * Out - 1] = most * Hop - 3;
                }
                if (d == 3) {
                    for (std::size_t& v : l) {
                        v = 1 + (v % 5);
                    }
                    l[(seed / 7) % (In * Out)] = most * Hop;
                }
                made_all = r.add(l, seed + d * 13ull, false) && made_all;
                table_differs += r.table_differs(r.tables.back());
            }
            std::vector<std::size_t>        calls;
            std::vector<std::vector<event>> events;
            schedule(Hop, 9 * Hop + 5, static_cast<int>(s % 7), count, seed ^ 0x5151ull, std::getenv("VERIFY_NO_REWRITE") == nullptr,
                     std::getenv("VERIFY_NO_RESET") == nullptr, calls, events);
            std::vector<T> got_here;
            const tally    here = r.run(calls, events, s % count, seed, strict, &got_here);
            total.add(here);
            if (!here.clean() && std::getenv("VERIFY_DUMP") != nullptr && total.differ == here.differ) {
                // The first scenario that differs: its schedule, and which hops differ (run again, lenient, to compare).
                std::printf("    scenario %zu, first design %zu:\n", s, s % count);
                std::size_t at = 0;
                for (std::size_t c = 0; c < calls.size(); ++c) {
                    for (const event& e : events[c]) {
                        std::printf("      at frame %zu (hop %zu and %zu frames): %s %zu\n", at, at / Hop, at % Hop,
                                    e.what == kind::set ? "set design" : e.what == kind::rewrite ? "rewrite in place and set" : "reset",
                                    e.design);
                    }
                    at += calls[c];
                }
                std::printf("      calls:");
                for (std::size_t c = 0; c < calls.size() && c < 60; ++c) {
                    std::printf(" %zu", calls[c]);
                }
                std::printf("\n      %zu values differ\n", here.differ);
            }
        }
        char line[400];
        std::snprintf(line, sizeof line,
                      "%-6s %zu by %zu, Hop %3zu, Spread %3zu, %s: %zu scenarios, %zu calls (%zu of no frame), %zu hops (%zu faded), "
                      "%zu sets, %zu rewrites in place, %zu resets, %zu tables made NaN; %zu of %zu values differ, %zu NaN, "
                      "settled() wrong %zu times, the count written wrong %zu times, %zu table values differ from my designer's",
                      type_name<T>(), In, Out, Hop, Spread, X == sketch2::exchange::fade ? "fade" : "step", scenarios, total.calls,
                      total.zero_calls, total.hops, total.faded, total.sets, total.rewrites, total.resets, total.poisonings, total.differ,
                      total.values, total.nan_out, total.settled_wrong, total.written_wrong, table_differs);
        expect(total.clean() && made_all && table_differs == 0, line);
        return total;
    }

    double db(long double error, long double peak) {
        return error <= 0.0L ? -999.0 : static_cast<double>(20.0L * std::log10(error / peak));
    }

    // Before, within and after a faded hop against the linear convolution in long double; and a
    // second design in mid-fade; in one call, and in splits of 1, 7, Hop - 1 and Hop + 1 frames.
    template <typename T, std::size_t Hop, std::size_t Spread>
    void fade_against_linear() {
        constexpr std::size_t In = 2, Out = 2;
        using rig_t = rig<T, In, Out, Hop, Spread, sketch2::exchange::fade>;
        rig_t r;
        r.most = 4;
        bool made = true;
        made = r.add({3 * Hop + 9, 2 * Hop, Hop / 2, 4 * Hop}, 11) && made;
        made = r.add({Hop + 1, 0, 4 * Hop - 1, 2 * Hop + 5}, 12) && made;
        made = r.add({0, 3 * Hop, Hop, 7}, 13) && made;
        const std::size_t frames = 12 * Hop;
        // Hop 5 (frames 5 Hop to 6 Hop - 1) fades from design 0 to 1; a design 2 is set during hop 8
        // and design 1 again before hop 8 completes (no fade); design 2 is set in hop 9 and design 0
        // before it completes: hop 9 fades from 1 to 0, 2 never heard.
        bool        all_same = true;
        std::size_t differ_between_splits = 0;
        std::vector<T> one;
        for (int mode = 0; mode < 6; ++mode) {
            const std::size_t sizes[] = {frames, 1, 7, Hop - 1, Hop + 1, 0};
            std::vector<std::size_t>        calls;
            std::vector<std::vector<event>> events;
            std::size_t                     at = 0;
            const std::size_t when[4]   = {5 * Hop + Hop / 3, 8 * Hop + 3, 8 * Hop + Hop / 2, 9 * Hop + Hop / 4};
            // Calls end at each event's frame so the events fall on the same frames in every split.
            std::vector<std::size_t> cuts = {when[0], when[1], when[2], when[3], when[3] + Hop / 2, frames};
            std::size_t cut = 0;
            mine::numbers from(77);
            while (at < frames) {
                std::vector<event> e;
                if (at == when[0]) {
                    e.push_back({kind::set, 1});
                }
                if (at == when[1]) {
                    e.push_back({kind::set, 2});
                }
                if (at == when[2]) {
                    e.push_back({kind::set, 1});
                }
                if (at == when[3]) {
                    e.push_back({kind::set, 2});
                }
                if (at == when[3] + Hop / 2) {
                    e.push_back({kind::set, 0});
                }
                while (cuts[cut] <= at) {
                    ++cut;
                }
                std::size_t n = mode == 5 ? from.below(Hop + 2) : sizes[mode];
                n             = std::min(n, cuts[cut] - at);
                if (mode == 5 && n > 0 && from.below(3) == 0) { // a call of no frame, with the events
                    calls.push_back(0);
                    events.push_back(e);
                    e.clear();
                }
                calls.push_back(n);
                events.push_back(e);
                at += n;
            }
            std::vector<T>             got, in;
            std::vector<unsigned char> faded;
            const tally t = r.run(calls, events, 0, 4242, true, &got, &in, &faded);
            all_same      = all_same && t.clean() && t.faded == 2 && faded.size() == 12 && faded[5] == 1 && faded[9] == 1;
            if (mode == 0) {
                one = got;
                // The linear convolution of each design over the whole input, from silence.
                std::array<std::vector<long double>, 3> lin;
                for (std::size_t d = 0; d < 3; ++d) {
                    lin[d] = mine::linear<T, In, Out>(r.tables[d].taps, in, frames, r.most * Hop);
                }
                long double peak = 0.0L;
                for (const long double v : lin[0]) {
                    peak = std::max(peak, std::fabs(v));
                }
                long double worst[4] = {0.0L, 0.0L, 0.0L, 0.0L}; // before, within, after, the last frame of a faded hop
                for (std::size_t n = 0; n < frames; ++n) {
                    const std::size_t hop_at = n / Hop;
                    for (std::size_t o = 0; o < Out; ++o) {
                        const std::size_t k = n * Out + o;
                        long double       want = 0.0L;
                        int               where = 0;
                        if (hop_at < 5) {
                            want = lin[0][k];
                        }
                        else if (hop_at == 5 || hop_at == 9) {
                            const long double w   = static_cast<long double>(n % Hop + 1) / static_cast<long double>(Hop);
                            const long double was = hop_at == 5 ? lin[0][k] : lin[1][k];
                            const long double now = hop_at == 5 ? lin[1][k] : lin[0][k];
                            want                  = was + (now - was) * w;
                            where                 = 1;
                        }
                        else if (hop_at < 9) {
                            want  = lin[1][k];
                            where = 2;
                        }
                        else {
                            want  = lin[0][k];
                            where = 2;
                        }
                        const long double e = std::fabs(static_cast<long double>(got[k]) - want);
                        worst[where]        = std::max(worst[where], e);
                        if (where == 1 && n % Hop == Hop - 1) {
                            worst[3] = std::max(worst[3], e);
                        }
                    }
                }
                std::printf("  %s Hop %zu Spread %zu: against the linear convolution in long double, dB re the peak: before the faded "
                            "hop %.1f, within the two faded hops %.1f (their last frames %.1f), after %.1f\n",
                            type_name<T>(), Hop, Spread, db(worst[0], peak), db(worst[1], peak), db(worst[3], peak), db(worst[2], peak));
                const double floor_db = sizeof(T) == sizeof(float) ? -110.0 : -280.0;
                all_same = all_same && db(worst[0], peak) < floor_db && db(worst[1], peak) < floor_db && db(worst[2], peak) < floor_db;
            }
            else {
                for (std::size_t k = 0; k < std::min(one.size(), got.size()); ++k) {
                    differ_between_splits += mine::same_bits(one[k], got[k]) ? 0u : 1u;
                }
                differ_between_splits += one.size() == got.size() ? 0u : 1u;
            }
        }
        char line[300];
        std::snprintf(line, sizeof line,
                      "%s Hop %zu Spread %zu, fade: hops 5 and 9 alone fade (a design set and set back is not heard), every value my "
                      "convolver's bits in one call and in calls of 1, 7, Hop - 1, Hop + 1 and random with calls of no frame; %zu "
                      "values differ between the splits",
                      type_name<T>(), Hop, Spread, differ_between_splits);
        expect(made && all_same && differ_between_splits == 0, line);
    }

    // The packed table: absent paths, the first path absent, one long path and short ones; a state
    // bound for fewer partitions than a design has; against my convolver and the long double sum.
    template <typename T, std::size_t Hop, std::size_t Spread, sketch2::exchange X>
    void packed() {
        constexpr std::size_t In = 3, Out = 2;
        using rig_t = rig<T, In, Out, Hop, Spread, X>;
        // paths (i, o) at i * 2 + o
        const std::array<std::size_t, 6> shapes[] = {
            {0, 5 * Hop + 9, 0, 0, Hop / 2, 0},           // the first path absent, output 0 fed by input 2 alone, three absent
            {0, 0, 0, 0, 0, 6 * Hop},                     // one path, the last
            {6 * Hop, 1, 3, Hop, 2, Hop + 1},             // one long path, the first, and short ones
            {1, 2, 3, 4, 5, 6 * Hop - 1},                 // one long path, the last, and short ones
            {0, 0, 2 * Hop, 0, 0, 0},                     // output 1 has no path at all
            {0, 0, 0, 0, 0, 0},                           // no path at all
        };
        std::size_t differ = 0, values = 0, table_differ = 0, nan_out = 0;
        bool        ok = true;
        double      worst_db = -999.0;
        for (std::size_t s = 0; s < 6; ++s) {
            rig_t r;
            r.most = 6;
            ok     = r.add(shapes[s], 500 + s) && ok;
            table_differ += r.table_differs(r.tables[0]);
            for (int mode : {5, 0, 1, 2, 3, 6}) {
                std::vector<std::size_t>        calls;
                std::vector<std::vector<event>> events;
                schedule(Hop, 10 * Hop + 3, mode, 1, 9, false, false, calls, events);
                for (std::vector<event>& e : events) {
                    e.clear();
                }
                std::vector<T> got, in;
                const tally    t = r.run(calls, events, 0, 31 + s, true, &got, &in);
                differ += t.differ;
                values += t.values;
                nan_out += t.nan_out;
                ok = ok && t.written_wrong == 0;
                if (mode == 5) {
                    const std::vector<long double> lin = mine::linear<T, In, Out>(r.tables[0].taps, in, got.size() / Out, r.most * Hop);
                    long double peak = 0.0L, worst = 0.0L;
                    for (std::size_t k = 0; k < got.size(); ++k) {
                        peak  = std::max(peak, std::fabs(lin[k]));
                        worst = std::max(worst, std::fabs(static_cast<long double>(got[k]) - lin[k]));
                    }
                    if (peak > 0.0L) {
                        worst_db = std::max(worst_db, db(worst, peak));
                    }
                    else {
                        ok = ok && worst == 0.0L;
                    }
                }
            }
        }
        // A design of 6 partitions a path on a state whose ring is bound for 3.
        std::size_t held_differ = 0, held_values = 0;
        {
            rig_t r;
            r.most = 6;
            ok     = r.add({6 * Hop, 2 * Hop, 0, 4 * Hop + 1, 3 * Hop, 5 * Hop}, 600) && ok;
            ok     = r.add({Hop, 2 * Hop, 3 * Hop, 0, 1, 2 * Hop + 1}, 601) && ok;
            r.most = 3; // the ring's bound, and my convolver's
            std::vector<std::size_t>        calls;
            std::vector<std::vector<event>> events;
            schedule(Hop, 12 * Hop, 6, 2, 17, false, false, calls, events);
            const tally t = r.run(calls, events, 1, 99, true);
            held_differ   = t.differ + t.written_wrong + t.settled_wrong;
            held_values   = t.values;
        }
        char line[400];
        std::snprintf(line, sizeof line,
                      "%s 3 by 2, Hop %zu, Spread %zu, %s: six tables with absent paths, each table NaN past its design and every output "
                      "NaN before the call: %zu of %zu values differ from my convolver's, %zu NaN, %zu table values differ; worst "
                      "against the long double sum %.1f dB re the peak; a design of 6 partitions on a ring bound for 3: %zu of %zu differ",
                      type_name<T>(), Hop, Spread, X == sketch2::exchange::fade ? "fade" : "step", differ, values, nan_out, table_differ,
                      worst_db, held_differ, held_values);
        expect(ok && differ == 0 && nan_out == 0 && table_differ == 0 && held_differ == 0
                   && worst_db < (sizeof(T) == sizeof(float) ? -110.0 : -280.0),
               line);
    }

    // 2^32 set_design() calls between two calls of run(), the table written again in place before
    // them: the serial reads as it did.
    template <std::size_t Spread, sketch2::exchange X>
    void wrap() {
        constexpr std::size_t Hop = 16;
        using rig_t = rig<float, 1, 1, Hop, Spread, X>;
        rig_t r;
        r.most = 4;
        r.add({4 * Hop}, 1);
        using stage_t = typename rig_t::stage_t;
        stage_t stage(r.designs[0]);
        std::vector<mine::bin<float>> ring(stage_t::backing_size_for(4));
        auto st = std::make_unique<typename stage_t::state>();
        auto ws = std::make_unique<typename stage_t::workspace>();
        stage.reset(*st, catenae::span<mine::bin<float>>(ring.data(), ring.size()));
        mine::convolver<float, 1, 1, Hop> conv(4);
        mine::numbers      from(5);
        std::vector<float> in(6 * Hop), got(6 * Hop), want(6 * Hop);
        for (float& v : in) {
            v = static_cast<float>(from.sample());
        }
        // Four hops and 10 frames of the fifth; then the table again in place, and 2^32 sets.
        std::size_t written = stage.run(*st, *ws, catenae::span<const float>(in.data(), 4 * Hop + 10), catenae::span<float>(got.data(), 4 * Hop));
        const mine::design<float, 1, 1, Hop> before = r.tables[0].ref;
        r.write(r.tables[0], rig_t::taps_of_lengths({4 * Hop}, 2), false);
        for (std::uint64_t n = 0; n < (std::uint64_t{1} << 32); ++n) {
            stage.set_design(r.designs[0]);
        }
        written += stage.run(*st, *ws, catenae::span<const float>(in.data() + 4 * Hop + 10, 2 * Hop - 10),
                             catenae::span<float>(got.data() + 4 * Hop, 2 * Hop));
        for (std::size_t h = 0; h < 6; ++h) {
            conv.push(in.data() + h * Hop);
            conv.sum(h < 4 ? before : r.tables[0].ref, want.data() + h * Hop);
        }
        std::size_t differ[6] = {};
        for (std::size_t k = 0; k < 6 * Hop; ++k) {
            differ[k / Hop] += mine::same_bits(got[k], want[k]) ? 0u : 1u;
        }
        std::printf("  Spread %zu, %s: serial %u after 2^32 sets; values of hops 0 to 5 that are not the table's (the new table's from "
                    "hop 4): %zu %zu %zu %zu %zu %zu; written %zu\n",
                    Spread, X == sketch2::exchange::fade ? "fade" : "step", stage.serial(), differ[0], differ[1], differ[2], differ[3],
                    differ[4], differ[5], written);
    }

} // namespace

int main(int argc, char** argv) {
    const std::size_t scenarios = argc > 1 ? static_cast<std::size_t>(std::atol(argv[1])) : 70;
    const bool        strict    = !(argc > 2 && std::strcmp(argv[2], "lenient") == 0);
    const bool        wraps     = argc > 3 && std::strcmp(argv[3], "wrap") == 0;
    using sketch2::exchange;
    std::printf("Section 1: before, within and after a faded hop; a second design in mid-fade; the splits\n");
    fade_against_linear<float, 64, 0>();
    fade_against_linear<float, 64, 1>();
    fade_against_linear<float, 64, 63>();
    fade_against_linear<float, 64, 64>();
    fade_against_linear<double, 64, 0>();
    fade_against_linear<double, 64, 32>();
    fade_against_linear<float, 120, 77>();
    fade_against_linear<double, 256, 192>();

    std::printf("\nSection 2: the packed table\n");
    packed<float, 16, 0, exchange::step>();
    packed<float, 16, 7, exchange::step>();
    packed<float, 16, 16, exchange::fade>();
    packed<float, 64, 0, exchange::fade>();
    packed<float, 64, 63, exchange::step>();
    packed<double, 64, 32, exchange::fade>();
    packed<double, 24, 0, exchange::step>();
    packed<double, 24, 23, exchange::fade>();

    std::printf("\nSection 3: random schedules of designs, tables written again in place, resets, in every split; a table is NaN "
                "%s\n",
                strict ? "whenever it is neither the configuration's nor, unsettled, the last completed hop's"
                       : "not at all");
    matrix<float, 1, 1, 16, 0, exchange::step>(scenarios, 3, strict, 1);
    matrix<float, 1, 1, 16, 0, exchange::fade>(scenarios, 3, strict, 2);
    matrix<float, 1, 1, 16, 1, exchange::step>(scenarios, 3, strict, 3);
    matrix<float, 1, 1, 16, 1, exchange::fade>(scenarios, 3, strict, 4);
    matrix<float, 1, 1, 16, 7, exchange::step>(scenarios, 5, strict, 5);
    matrix<float, 1, 1, 16, 7, exchange::fade>(scenarios, 5, strict, 6);
    matrix<float, 1, 1, 16, 15, exchange::step>(scenarios, 3, strict, 7);
    matrix<float, 1, 1, 16, 15, exchange::fade>(scenarios, 3, strict, 8);
    matrix<float, 1, 1, 16, 16, exchange::step>(scenarios, 3, strict, 9);
    matrix<float, 1, 1, 16, 16, exchange::fade>(scenarios, 3, strict, 10);
    matrix<float, 2, 2, 16, 0, exchange::step>(scenarios, 4, strict, 11);
    matrix<float, 2, 2, 16, 0, exchange::fade>(scenarios, 4, strict, 12);
    matrix<float, 2, 2, 16, 5, exchange::step>(scenarios, 4, strict, 13);
    matrix<float, 2, 2, 16, 5, exchange::fade>(scenarios, 4, strict, 14);
    matrix<float, 2, 2, 16, 16, exchange::fade>(scenarios, 4, strict, 15);
    matrix<float, 3, 2, 16, 15, exchange::step>(scenarios, 4, strict, 16);
    matrix<float, 3, 2, 16, 15, exchange::fade>(scenarios, 4, strict, 17);
    matrix<float, 2, 3, 16, 3, exchange::fade>(scenarios, 4, strict, 18);
    matrix<float, 2, 2, 64, 0, exchange::fade>(scenarios, 3, strict, 19);
    matrix<float, 2, 2, 64, 1, exchange::fade>(scenarios, 3, strict, 20);
    matrix<float, 2, 2, 64, 7, exchange::step>(scenarios, 3, strict, 21);
    matrix<float, 2, 2, 64, 63, exchange::fade>(scenarios, 3, strict, 22);
    matrix<float, 2, 2, 64, 64, exchange::step>(scenarios, 3, strict, 23);
    matrix<float, 2, 2, 64, 64, exchange::fade>(scenarios, 3, strict, 24);
    matrix<float, 2, 1, 24, 11, exchange::fade>(scenarios, 4, strict, 25);
    matrix<double, 1, 1, 16, 7, exchange::fade>(scenarios, 5, strict, 26);
    matrix<double, 2, 2, 16, 0, exchange::fade>(scenarios, 4, strict, 27);
    matrix<double, 2, 2, 16, 15, exchange::step>(scenarios, 4, strict, 28);
    matrix<double, 2, 2, 16, 16, exchange::fade>(scenarios, 4, strict, 29);
    matrix<double, 3, 2, 64, 33, exchange::fade>(scenarios, 3, strict, 30);
    matrix<double, 1, 2, 24, 24, exchange::fade>(scenarios, 4, strict, 31);
    matrix<double, 2, 2, 120, 60, exchange::fade>(scenarios / 4 + 1, 3, strict, 32);

    if (wraps) {
        std::printf("\nSection 4: 2^32 sets between two calls, the table written again in place before them\n");
        wrap<0, exchange::step>();
        wrap<7, exchange::step>();
        wrap<0, exchange::fade>();
        wrap<7, exchange::fade>();
    }
    std::printf("\n%d FAIL\n", g_fail);
    return g_fail;
}
