// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir/exchange): every interleaving of the two sides of
// sketch::exchange, explored on one thread.
//
// The model's grain is one mailbox operation a step: a post or a take of either mailbox is
// atomic here, and what happens inside one (the triple buffer's own atomic word and its memory
// orders) is the mailbox's own battery's, not this program's. What a side does to its own words
// goes with the mailbox operation it follows; a write of a slot's storage by the control side is
// a step of its own, and a read of a table by the audio side is possible wherever the audio side
// is between two of its steps.
//
// The steps:
//   control  fill      choose a slot the bookkeeping calls free, by the acknowledgement it last
//                      saw, and write its table
//            post      post a design that views the slot filled
//            poll      released(): take the acknowledgement
//   audio    take      take the design from the mailbox
//            apply     the stage holds it (with the fading stage, beside the one it held)
//            read      read every table the stage holds: checked wherever it could happen
//            release   the stage settles, and release() posts the generation taken
//
// The invariant: the audio side never reads storage the control side has written since posting
// it. A view (in the mailbox, arrived, held, or held and fading from) goes invalid when its slot
// is written; a read of an invalid view is the violation.
//
// Section 1 holds the model to the sketch: over every sequence of calls to a depth, the model's
// answers are sketch::exchange's and sketch::exchange_slots's, call for call. Built with
// EXCHANGE_SKETCH_MUTANT set, the program runs that section alone, the model's mutant against
// the header's.

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <vector>

#include "exchange_reporting.h"
#include "exchange_sketch.h"

namespace {

    /// What the real exchange carries in section 1: a view of one word, a slot's "table".
    struct table_design {
        const std::uint32_t* words;
        std::uint32_t        slot;
    };

} // namespace

namespace catenae {

    template <>
    struct holds_view<table_design> : std::true_type {};

} // namespace catenae

namespace {

    constexpr std::uint8_t k_none       = 0xFF;
    constexpr std::uint8_t k_rom        = 0xFE; // generation 0's table where it is no slot's
    constexpr unsigned     k_most_slots = 4;

    int g_fails = 0;

    void verdict(bool pass, const char* what) {
        std::printf("%s  %s\n", pass ? "PASS" : "FAIL", what);
        g_fails += pass ? 0 : 1;
    }

    struct options {
        unsigned      slots         = 2;
        bool          fades         = false; // the stage reads the table it held until it settles
        bool          retake        = true;  // the audio side may take while its stage fades
        bool          apply_reads   = false; // apply() reads the table the stage held, once, as it changes
        bool          first_in_slot = true;  // generation 0's table is slot 0 (false: no slot's)
        unsigned      bits          = 32;    // generations count modulo 2^bits
        std::uint32_t first         = 0;     // the generation the stage holds at rest
        int           mutant        = 0;     // 0, or one of the breaks below
        bool          reports       = false; // a post says whether it replaced a design never taken
        bool          guard         = false; // with `reports`: no post 2^(bits-1) - 1 ahead of the release
        bool          any_free      = true;  // a fill takes any free slot (false: the lowest, the helper's)
    };

    // The mutants. 1, 2, 3, 5, 6 and 7 are the header's by the same numbers.
    constexpr int k_reuse_at_equal = 1; // a slot is free once its own generation is released
    constexpr int k_folded         = 2; // take() posts the acknowledgement, after apply
    constexpr int k_ack_first      = 3; // take() posts the acknowledgement before apply
    constexpr int k_one_box        = 4; // one mailbox both ways, what it carries not told apart
    constexpr int k_off_by_one     = 5; // a slot recorded against the generation before its post's
    constexpr int k_plain_compare  = 6; // generations compared as plain numbers
    constexpr int k_short_scan     = 7; // the scan for a free slot stops one short
    constexpr int k_one_box_tagged = 8; // one mailbox both ways, each side dropping the other kind

    struct view {
        std::uint8_t slot;
        std::uint8_t valid; // not written since it was posted
    };

    struct state {
        // The control side: the bookkeeping, the generation last posted, the acknowledgement last seen.
        std::uint32_t gen[k_most_slots];
        std::uint32_t posted;
        std::uint32_t released;
        // The first mailbox's value, the second's, and the audio side's generations.
        std::uint32_t f_gen;
        std::uint32_t b_gen;
        std::uint32_t taken;
        std::uint32_t acked;
        std::uint32_t got_gen;
        std::uint8_t  busy;   // the bookkeeping: a bit a slot
        std::uint8_t  filled; // the slot written and not yet posted, or k_none
        std::uint8_t  f_fresh;
        std::uint8_t  f_kind; // one mailbox both ways: 0 a design, 1 an acknowledgement
        view          f_view;
        std::uint8_t  b_fresh;
        view          cur; // the table the stage reads
        view          old; // the table it fades from, while `fading`
        view          got; // arrived, not yet applied
        std::uint8_t  fading;
        std::uint8_t  pc; // 0 between calls; 1 arrived, apply next; 2 arrived, acknowledge then apply; 3 applied,
                          // acknowledge next
        std::uint8_t pad;

        bool operator==(const state& other) const noexcept {
            return std::memcmp(this, &other, sizeof(state)) == 0;
        }
    };

    static_assert(sizeof(state) == 60, "the model's state has no padding");
    static_assert(std::has_unique_object_representations<state>::value, "the model's state compares by its bytes");

    struct state_hash {
        std::size_t operator()(const state& s) const noexcept {
            unsigned char bytes[sizeof(state)];
            std::memcpy(bytes, &s, sizeof(state));
            std::uint64_t h = 1469598103934665603ull;
            for (const unsigned char b : bytes) {
                h = (h ^ b) * 1099511628211ull;
            }
            return static_cast<std::size_t>(h ^ (h >> 29));
        }
    };

    enum class op : std::uint8_t { poll, fill, post, take, ack_early, apply, ack_late, release };

    struct step {
        op           what;
        std::uint8_t slot;
    };

    std::uint32_t mask_of(const options& o) {
        return o.bits >= 32 ? 0xFFFFFFFFu : (std::uint32_t{1} << o.bits) - 1u;
    }

    std::uint32_t half_of(const options& o) {
        return std::uint32_t{1} << (o.bits - 1);
    }

    bool after(const options& o, std::uint32_t a, std::uint32_t b) {
        if (o.mutant == k_plain_compare) {
            return a > b;
        }
        const std::uint32_t d = (a - b) & mask_of(o);
        return d != 0u && d < half_of(o);
    }

    bool is_busy(const state& s, unsigned slot) {
        return ((s.busy >> slot) & 1u) != 0u;
    }

    state initial(const options& o) {
        state s;
        std::memset(&s, 0, sizeof(state));
        s.posted = s.released = s.taken = s.acked = o.first & mask_of(o);
        s.filled                                  = k_none;
        if (o.first_in_slot) {
            s.busy   = 1u;
            s.gen[0] = s.posted;
            s.cur    = view{0, 1};
        }
        else {
            s.cur = view{k_rom, 1};
        }
        return s;
    }

    /// The bookkeeping's free_slot(): what the acknowledgement has passed is free from here on.
    /// Returns the slots a fill may take, a bit each.
    std::uint8_t sweep(const options& o, state& s) {
        for (unsigned slot = 0; slot < o.slots; ++slot) {
            const bool passed =
                o.mutant == k_reuse_at_equal ? !after(o, s.gen[slot], s.released) : after(o, s.released, s.gen[slot]);
            if (is_busy(s, slot) && passed) {
                s.busy      = static_cast<std::uint8_t>(s.busy & ~(1u << slot));
                s.gen[slot] = 0u;
            }
        }
        if (o.guard && ((s.posted - s.released) & mask_of(o)) >= half_of(o) - 1u) {
            return 0u;
        }
        const unsigned scanned = o.mutant == k_short_scan ? o.slots - 1u : o.slots;
        std::uint8_t   free    = 0u;
        for (unsigned slot = 0; slot < scanned; ++slot) {
            if (!is_busy(s, slot)) {
                free = static_cast<std::uint8_t>(free | (1u << slot));
            }
        }
        return free;
    }

    void invalidate(state& s, std::uint8_t slot) {
        if (s.f_fresh != 0u && s.f_view.slot == slot) {
            s.f_view.valid = 0u;
        }
        if ((s.pc == 1u || s.pc == 2u) && s.got.slot == slot) {
            s.got.valid = 0u;
        }
        if (s.cur.slot == slot) {
            s.cur.valid = 0u;
        }
        if (s.fading != 0u && s.old.slot == slot) {
            s.old.valid = 0u;
        }
    }

    bool one_box(const options& o) {
        return o.mutant == k_one_box || o.mutant == k_one_box_tagged;
    }

    void clear_forward(state& s) {
        s.f_fresh = 0u;
        s.f_kind  = 0u;
        s.f_view  = view{0, 0};
        s.f_gen   = 0u;
    }

    /// The audio side posts back `generation`: through the second mailbox, or, one mailbox both
    /// ways, through the first, over whatever it holds.
    void acknowledge(const options& o, state& s, std::uint32_t generation) {
        if (one_box(o)) {
            s.f_fresh = 1u;
            s.f_kind  = 1u;
            s.f_view  = s.cur;
            s.f_gen   = generation;
        }
        else {
            s.b_fresh = 1u;
            s.b_gen   = generation;
        }
        s.acked = generation;
    }

    // Each step: whether it is enabled in `s` and changes it, and the state after.

    bool do_poll(const options& o, state& s) {
        if (one_box(o)) {
            if (s.f_fresh == 0u) {
                return false;
            }
            if (o.mutant == k_one_box || s.f_kind == 1u) {
                s.released = s.f_gen;
            }
            clear_forward(s);
            return true;
        }
        if (s.b_fresh == 0u) {
            return false;
        }
        s.released = s.b_gen;
        s.b_fresh  = 0u;
        s.b_gen    = 0u;
        return true;
    }

    void do_fill(state& s, std::uint8_t slot) {
        s.filled = slot;
        invalidate(s, slot);
    }

    bool do_post(const options& o, state& s) {
        if (s.filled == k_none) {
            return false;
        }
        const std::uint32_t generation = (s.posted + 1u) & mask_of(o);
        const bool          replaced   = s.f_fresh != 0u && s.f_kind == 0u;
        const std::uint32_t before     = s.f_gen;
        s.f_fresh                      = 1u;
        s.f_kind                       = 0u;
        s.f_view                       = view{s.filled, 1};
        s.f_gen                        = generation;
        s.gen[s.filled]                = o.mutant == k_off_by_one ? s.posted : generation;
        s.busy                         = static_cast<std::uint8_t>(s.busy | (1u << s.filled));
        if (o.reports && replaced) { // the design it replaced was never taken: its slot is free now
            for (unsigned slot = 0; slot < o.slots; ++slot) {
                if (slot != s.filled && is_busy(s, slot) && s.gen[slot] == before) {
                    s.busy      = static_cast<std::uint8_t>(s.busy & ~(1u << slot));
                    s.gen[slot] = 0u;
                }
            }
        }
        s.posted = generation;
        s.filled = k_none;
        return true;
    }

    bool do_take(const options& o, state& s) {
        if (s.pc != 0u || s.f_fresh == 0u || (s.fading != 0u && !o.retake)) {
            return false;
        }
        if (o.mutant == k_one_box_tagged && s.f_kind == 1u) { // its own acknowledgement: dropped
            clear_forward(s);
            return true;
        }
        s.got     = s.f_view;
        s.got_gen = s.f_gen;
        clear_forward(s);
        s.pc = o.mutant == k_ack_first ? 2u : 1u;
        return true;
    }

    bool do_ack_early(const options& o, state& s) {
        if (s.pc != 2u) {
            return false;
        }
        acknowledge(o, s, s.got_gen);
        s.pc = 1u;
        return true;
    }

    /// Returns false where the step is not enabled. `stale` is set where apply() read a table
    /// written since it was posted.
    bool do_apply(const options& o, state& s, bool& stale) {
        if (s.pc != 1u) {
            return false;
        }
        stale     = o.apply_reads && s.cur.valid == 0u;
        s.old     = o.fades ? s.cur : view{0, 0};
        s.cur     = s.got;
        s.fading  = o.fades ? 1u : 0u;
        s.taken   = s.got_gen;
        s.got     = view{0, 0};
        s.got_gen = 0u;
        s.pc      = o.mutant == k_folded ? 3u : 0u;
        return true;
    }

    bool do_ack_late(const options& o, state& s) {
        if (s.pc != 3u) {
            return false;
        }
        acknowledge(o, s, s.taken);
        s.pc = 0u;
        return true;
    }

    bool do_release(const options& o, state& s) {
        if (s.pc != 0u) {
            return false;
        }
        const bool says = o.mutant != k_folded && o.mutant != k_ack_first && s.taken != s.acked;
        if (s.fading == 0u && !says) {
            return false;
        }
        s.fading = 0u;
        s.old    = view{0, 0};
        if (says) {
            acknowledge(o, s, s.taken);
        }
        return true;
    }

    /// Whether a read the audio side can make in `s` finds storage written since it was posted.
    bool stale_read(const state& s) {
        return s.pc == 0u && (s.cur.valid == 0u || (s.fading != 0u && s.old.valid == 0u));
    }

    struct successor {
        step  via;
        state after;
        bool  stale; // the step itself read stale storage (an apply that reads)
    };

    void successors(const options& o, const state& s, std::vector<successor>& out) {
        out.clear();
        state t = s;
        if (do_poll(o, t)) {
            out.push_back(successor{step{op::poll, 0}, t, false});
        }
        if (s.filled == k_none) {
            t                       = s;
            const std::uint8_t free = sweep(o, t);
            for (unsigned slot = 0; slot < o.slots; ++slot) {
                if (((free >> slot) & 1u) != 0u) {
                    state u = t;
                    do_fill(u, static_cast<std::uint8_t>(slot));
                    out.push_back(successor{step{op::fill, static_cast<std::uint8_t>(slot)}, u, false});
                    if (!o.any_free) {
                        break;
                    }
                }
            }
        }
        t = s;
        if (do_post(o, t)) {
            out.push_back(successor{step{op::post, 0}, t, false});
        }
        t = s;
        if (do_take(o, t)) {
            out.push_back(successor{step{op::take, 0}, t, false});
        }
        t = s;
        if (do_ack_early(o, t)) {
            out.push_back(successor{step{op::ack_early, 0}, t, false});
        }
        t          = s;
        bool stale = false;
        if (do_apply(o, t, stale)) {
            out.push_back(successor{step{op::apply, 0}, t, stale});
        }
        t = s;
        if (do_ack_late(o, t)) {
            out.push_back(successor{step{op::ack_late, 0}, t, false});
        }
        t = s;
        if (do_release(o, t)) {
            out.push_back(successor{step{op::release, 0}, t, false});
        }
    }

    // What the exploration asks of each state it reaches.

    /// The audio side runs until it has nothing to do (takes what is there, applies, lets its
    /// stage settle and releases), and the control side asks: can it post?
    bool can_post_after_audio(const options& o, state s) {
        for (int i = 0; i < 32; ++i) {
            bool stale = false;
            if (do_ack_early(o, s) || do_apply(o, s, stale) || do_ack_late(o, s)) {
                continue;
            }
            if (s.fading != 0u && !o.retake) { // the stage settles before it takes again
                if (do_release(o, s)) {
                    continue;
                }
            }
            if (do_take(o, s) || do_release(o, s)) {
                continue;
            }
            break;
        }
        static_cast<void>(do_poll(o, s));
        return s.filled != k_none || sweep(o, s) != 0u;
    }

    /// How many times the control side can post with the audio side taking no step, to `cap`.
    unsigned posts_alone(const options& o, state s, unsigned cap) {
        unsigned posts = 0;
        while (posts < cap) {
            static_cast<void>(do_poll(o, s));
            if (s.filled == k_none) {
                const std::uint8_t free = sweep(o, s);
                if (free == 0u) {
                    break;
                }
                unsigned slot = 0;
                while (((free >> slot) & 1u) == 0u) {
                    ++slot;
                }
                do_fill(s, static_cast<std::uint8_t>(slot));
            }
            static_cast<void>(do_post(o, s));
            ++posts;
        }
        return posts;
    }

    bool audio_at_rest(const state& s) {
        return s.pc == 0u && s.fading == 0u && s.taken == s.acked;
    }

    /// Between two callbacks: no take() is under way, and the stage has released what it took or
    /// is still fading to it (a stage that steps releases in the callback that took).
    bool between_callbacks(const state& s) {
        return s.pc == 0u && (s.fading != 0u || s.taken == s.acked);
    }

    bool at_the_guard(const options& o, const state& s) {
        return o.guard && ((s.posted - s.released) & mask_of(o)) >= half_of(o) - 1u;
    }

    __extension__ typedef unsigned __int128 count_t; // a count of interleavings passes 64 bits

    std::string decimal(count_t n) {
        if (n == 0) {
            return "0";
        }
        std::string digits;
        while (n != 0) {
            digits.insert(digits.begin(), static_cast<char>('0' + static_cast<int>(n % 10)));
            n /= 10;
        }
        return digits;
    }

    struct found {
        std::size_t       states   = 0;
        unsigned          depth    = 0;     // the deepest layer that held a new state
        bool              closed   = false; // no state was left to expand: every reachable state was seen
        bool              violated = false;
        std::vector<step> violation;               // the shortest interleaving to a stale read
        bool              violation_apply = false; // the stale read was apply()'s own
        bool              stuck = false; // a state where the control side cannot post after the audio side has run
        std::vector<step> stuck_path;
        std::size_t       held_up         = 0; // states where the control side alone cannot post
        std::size_t       held_up_between = 0; // of those, between two callbacks and not held by the guard
        std::vector<step> held_up_path;        // the shortest interleaving to one
        unsigned          most_alone  = 0;     // the most posts in a row with the audio side taking no step
        unsigned          least_alone = 0;     // the fewest, over states where the audio side is at rest
        count_t           paths       = 0;     // interleavings of exactly `path_depth` steps
        unsigned          path_depth  = 0;
    };

    constexpr unsigned    k_alone_cap   = 40;
    constexpr std::size_t k_most_states = 2000000; // a search that reaches this many is not closed

    found explore(const options& o, unsigned max_depth, unsigned path_depth) {
        found                                                f;
        std::vector<state>                                   states;
        std::vector<std::uint32_t>                           parent;
        std::vector<step>                                    via;
        std::vector<std::uint16_t>                           depth;
        std::unordered_map<state, std::uint32_t, state_hash> index;
        const auto                                           path_to = [&](std::uint32_t node) {
            std::vector<step> path;
            while (node != 0u) {
                path.insert(path.begin(), via[node]);
                node = parent[node];
            }
            return path;
        };
        states.push_back(initial(o));
        parent.push_back(0u);
        via.push_back(step{op::poll, 0});
        depth.push_back(0u);
        index.emplace(states[0], 0u);
        std::vector<successor> next;
        f.least_alone = k_alone_cap;
        f.closed      = true;
        for (std::uint32_t at = 0; at < states.size(); ++at) {
            const state s = states[at];
            if (stale_read(s)) {
                f.violated  = true;
                f.violation = path_to(at);
                break;
            }
            if (!f.stuck && !can_post_after_audio(o, s)) {
                f.stuck      = true;
                f.stuck_path = path_to(at);
            }
            const unsigned alone = posts_alone(o, s, k_alone_cap);
            f.most_alone         = alone > f.most_alone ? alone : f.most_alone;
            if (audio_at_rest(s)) {
                f.least_alone = alone < f.least_alone ? alone : f.least_alone;
            }
            if (alone == 0u) {
                if (f.held_up == 0u) {
                    f.held_up_path = path_to(at);
                }
                ++f.held_up;
                f.held_up_between += between_callbacks(s) && !at_the_guard(o, s) ? 1u : 0u;
            }
            if (depth[at] >= max_depth || states.size() >= k_most_states) {
                f.closed = false;
                continue;
            }
            successors(o, s, next);
            bool stop = false;
            for (const successor& n : next) {
                if (n.stale) {
                    f.violated        = true;
                    f.violation_apply = true;
                    f.violation       = path_to(at);
                    f.violation.push_back(n.via);
                    stop = true;
                    break;
                }
                if (index.find(n.after) == index.end()) {
                    index.emplace(n.after, static_cast<std::uint32_t>(states.size()));
                    states.push_back(n.after);
                    parent.push_back(at);
                    via.push_back(n.via);
                    depth.push_back(static_cast<std::uint16_t>(depth[at] + 1u));
                    f.depth = depth.back() > f.depth ? depth.back() : f.depth;
                }
            }
            if (stop) {
                break;
            }
        }
        f.states = states.size();
        if (f.violated) {
            f.closed = false;
        }
        // The interleavings of exactly `path_depth` steps, counted layer by layer.
        if (path_depth != 0u && !f.violated) {
            std::unordered_map<state, count_t, state_hash> layer;
            layer.emplace(initial(o), count_t{1});
            for (unsigned d = 0; d < path_depth; ++d) {
                std::unordered_map<state, count_t, state_hash> following;
                for (const auto& entry : layer) {
                    successors(o, entry.first, next);
                    for (const successor& n : next) {
                        following[n.after] += entry.second;
                    }
                }
                layer.swap(following);
            }
            for (const auto& entry : layer) {
                f.paths += entry.second;
            }
            f.path_depth = path_depth;
        }
        return f;
    }

    void print_path(const options& o, const std::vector<step>& path, bool ends_in_read, bool apply_read) {
        state s = initial(o);
        int   n = 0;
        for (const step& p : path) {
            state t     = s;
            bool  stale = false;
            ++n;
            switch (p.what) {
            case op::poll:
                static_cast<void>(do_poll(o, t));
                if (one_box(o)) {
                    std::printf("      %2d  control  released() takes the one mailbox's value: released is %u\n", n,
                                static_cast<unsigned>(t.released));
                }
                else {
                    std::printf("      %2d  control  released() -> %u\n", n, static_cast<unsigned>(t.released));
                }
                break;
            case op::fill:
                static_cast<void>(sweep(o, t));
                do_fill(t, p.slot);
                std::printf("      %2d  control  slot %u is free by its bookkeeping (released %u): writes slot %u\n", n,
                            static_cast<unsigned>(p.slot), static_cast<unsigned>(s.released),
                            static_cast<unsigned>(p.slot));
                break;
            case op::post:
                static_cast<void>(do_post(o, t));
                std::printf("      %2d  control  post(view of slot %u) -> generation %u\n", n,
                            static_cast<unsigned>(s.filled), static_cast<unsigned>(t.posted));
                break;
            case op::take:
                static_cast<void>(do_take(o, t));
                if (t.pc == 0u) {
                    std::printf("      %2d  audio    take() finds its own acknowledgement and drops it\n", n);
                }
                else {
                    std::printf("      %2d  audio    take(): generation %u arrives, a view of slot %u\n", n,
                                static_cast<unsigned>(t.got_gen), static_cast<unsigned>(t.got.slot));
                }
                break;
            case op::ack_early:
                static_cast<void>(do_ack_early(o, t));
                std::printf("      %2d  audio    take() posts back generation %u, the design not yet applied\n", n,
                            static_cast<unsigned>(t.acked));
                break;
            case op::apply:
                static_cast<void>(do_apply(o, t, stale));
                if (apply_read && n == static_cast<int>(path.size())) {
                    std::printf("      %2d  audio    apply() reads slot %u, the table the stage held, written since "
                                "it was posted  <- the violation\n",
                                n, static_cast<unsigned>(s.cur.slot));
                }
                else if (t.fading != 0u) {
                    std::printf("      %2d  audio    apply(): the stage reads slot %u and fades from slot %u\n", n,
                                static_cast<unsigned>(t.cur.slot), static_cast<unsigned>(t.old.slot));
                }
                else {
                    std::printf("      %2d  audio    apply(): the stage reads slot %u\n", n,
                                static_cast<unsigned>(t.cur.slot));
                }
                break;
            case op::ack_late:
                static_cast<void>(do_ack_late(o, t));
                std::printf("      %2d  audio    take() posts back generation %u itself\n", n,
                            static_cast<unsigned>(t.acked));
                break;
            case op::release:
                static_cast<void>(do_release(o, t));
                if (t.acked != s.acked || (one_box(o) && t.f_kind == 1u)) {
                    std::printf("      %2d  audio    the stage has settled; release() posts back generation %u\n", n,
                                static_cast<unsigned>(t.acked));
                }
                else {
                    std::printf("      %2d  audio    the stage settles\n", n);
                }
                break;
            }
            s = t;
        }
        if (ends_in_read && !apply_read) {
            const bool         old_one = s.cur.valid != 0u;
            const std::uint8_t slot    = old_one ? s.old.slot : s.cur.slot;
            std::printf(
                "      %2d  audio    reads slot %u, the table %s, written since it was posted  <- the violation\n",
                n + 1, static_cast<unsigned>(slot), old_one ? "it fades from" : "it holds");
        }
    }

    const char* stage_name(const options& o) {
        if (o.fades) {
            return o.retake ? "fades" : "fades, settles before it takes";
        }
        return o.apply_reads ? "steps, apply reads" : "steps";
    }

    // Section 1: the model against the sketch, call for call.

    /// The real side: sketch::exchange and its slots, or, `Reporting`, the exchange written for
    /// the purpose and its slots (exchange_reporting.h).
    template <std::size_t N, bool Reporting>
    struct real_side {
        std::conditional_t<Reporting, sketch::reporting_exchange<table_design>, sketch::exchange<table_design>> through;
        std::conditional_t<Reporting, sketch::reporting_slots<N>, sketch::exchange_slots<N>>                    slots;
        std::array<std::uint32_t, N> storage{}; // a slot's table: the generation it was written for
        table_design                 cur{};
        table_design                 old{};
        std::uint32_t                cur_gen  = 0;
        std::uint32_t                old_gen  = 0;
        bool                         fading   = false;
        std::uint32_t                released = 0;
        std::size_t                  filled   = N;
    };

    struct tally {
        std::uint64_t sequences = 0;
        std::uint64_t calls     = 0;
        std::uint64_t compared  = 0;
        std::uint64_t differ    = 0;
    };

    template <std::size_t N, bool Reporting>
    void run_sequence(const options& o, const std::vector<int>& calls, real_side<N, Reporting>& real, tally& t) {
        state s = initial(o);
        real.through.reset_at(o.first);
        real.slots.first_is(0, o.first);
        real.storage.fill(0u);
        real.storage[0] = o.first;
        real.cur        = table_design{&real.storage[0], 0};
        real.cur_gen    = o.first;
        real.fading     = false;
        real.released   = o.first;
        real.filled     = N;
        const auto same = [&t](bool equal) {
            ++t.compared;
            t.differ += equal ? 0u : 1u;
        };
        for (const int call : calls) {
            ++t.calls;
            switch (call) {
            case 0: { // the control side: released()
                real.released = real.through.released();
                static_cast<void>(do_poll(o, s));
                same(real.released == s.released);
                break;
            }
            case 1: { // the control side: free_slot() by the acknowledgement last seen, and the table written
                if (real.filled != N) {
                    break;
                }
                const std::size_t  slot = real.slots.free_slot(real.released);
                const std::uint8_t free = sweep(o, s);
                unsigned           low  = 0;
                while (low < o.slots && ((free >> low) & 1u) == 0u) {
                    ++low;
                }
                same(slot == low);
                if (slot != N && low < o.slots) {
                    real.storage[slot] = real.through.posted() + 1u;
                    real.filled        = slot;
                    do_fill(s, static_cast<std::uint8_t>(low));
                }
                break;
            }
            case 2: { // the control side: post
                if (real.filled == N) {
                    break;
                }
                const std::uint32_t generation =
                    real.slots.post(real.through, real.filled,
                                    table_design{&real.storage[real.filled], static_cast<std::uint32_t>(real.filled)});
                real.filled = N;
                static_cast<void>(do_post(o, s));
                same(generation == s.posted);
                break;
            }
            case 3: { // the audio side: take, which applies
                const bool took       = real.through.take([&real, &o](const table_design& design) noexcept {
                    real.old     = real.cur;
                    real.old_gen = real.cur_gen;
                    real.cur     = design;
                    real.cur_gen = real.through.taken();
                    real.fading  = o.fades;
                });
                bool       model_took = do_take(o, s);
                bool       stale      = false;
                static_cast<void>(do_ack_early(o, s));
                static_cast<void>(do_apply(o, s, stale));
                static_cast<void>(do_ack_late(o, s));
                same(took == model_took);
                same(real.through.taken() == s.taken);
                break;
            }
            default: { // the audio side: the stage settles, and release()
                real.through.release();
                real.fading = false;
                static_cast<void>(do_release(o, s));
                break;
            }
            }
            // A read: the table says which generation it was written for.
            same((*real.cur.words == real.cur_gen) == (s.cur.valid != 0u));
            same(real.cur.slot == s.cur.slot);
            if (real.fading) {
                same((*real.old.words == real.old_gen) == (s.old.valid != 0u));
                same(real.old.slot == s.old.slot);
            }
        }
        ++t.sequences;
    }

    template <std::size_t N, bool Reporting = false>
    tally against_the_sketch(options o, unsigned depth) {
        o.slots               = static_cast<unsigned>(N);
        o.bits                = 32;
        o.retake              = true;
        o.any_free            = false;
        o.reports             = Reporting;
        o.guard               = Reporting;
        auto             real = std::make_unique<real_side<N, Reporting>>();
        tally            t;
        std::vector<int> calls(depth, 0);
        for (;;) {
            run_sequence(o, calls, *real, t);
            unsigned place = 0;
            while (place < depth && calls[place] == 4) {
                calls[place] = 0;
                ++place;
            }
            if (place == depth) {
                break;
            }
            ++calls[place];
        }
        return t;
    }

    void section_1() {
        const int mutant = EXCHANGE_SKETCH_MUTANT;
        std::printf("== 1. The model against sketch::exchange and sketch::exchange_slots, call for call ==\n");
        std::printf("   every sequence of 9 calls of released(), free_slot() and the write, post(), take() and "
                    "release();\n   after each call the model's answer and what a read would find are compared with "
                    "the sketch's.\n");
        if (mutant != 0) {
            std::printf("   built with EXCHANGE_SKETCH_MUTANT %d: the header's mutant against the model's.\n", mutant);
        }
        std::printf("   %-5s %-6s %-12s %12s %14s %14s %8s\n", "slots", "stage", "generation 0", "sequences", "calls",
                    "compared", "differ");
        std::uint64_t differ = 0;
        for (const bool fades : {false, true}) {
            for (const std::uint32_t first : {0u, 0xFFFFFFFEu}) {
                options o;
                o.fades         = fades;
                o.first         = first;
                o.mutant        = mutant;
                const tally two = against_the_sketch<2>(o, 9);
                std::printf("   %-5d %-6s %-12s %12llu %14llu %14llu %8llu\n", 2, fades ? "fades" : "steps",
                            first == 0u ? "0" : "2^32 - 2", static_cast<unsigned long long>(two.sequences),
                            static_cast<unsigned long long>(two.calls), static_cast<unsigned long long>(two.compared),
                            static_cast<unsigned long long>(two.differ));
                const tally three = against_the_sketch<3>(o, 9);
                std::printf("   %-5d %-6s %-12s %12llu %14llu %14llu %8llu\n", 3, fades ? "fades" : "steps",
                            first == 0u ? "0" : "2^32 - 2", static_cast<unsigned long long>(three.sequences),
                            static_cast<unsigned long long>(three.calls),
                            static_cast<unsigned long long>(three.compared),
                            static_cast<unsigned long long>(three.differ));
                differ += two.differ + three.differ;
            }
        }
        verdict(differ == 0u, mutant == 0 ? "1: the model is the sketch, call for call, from generation 0 and across "
                                            "the wrap at 2^32"
                                          : "1: the model's mutant is the header's, call for call");
        if (mutant == 0) {
            // The comparison has teeth: each mutant of the model differs from the sketch as it is.
            std::printf("   the model's mutants against the sketch as it is (2 slots, a stage that fades, from "
                        "generation 2^32 - 2):\n   comparisons that differ:");
            bool told = true;
            for (const int m : {k_reuse_at_equal, k_folded, k_ack_first, k_off_by_one, k_plain_compare, k_short_scan}) {
                options o;
                o.fades       = true;
                o.first       = 0xFFFFFFFEu;
                o.mutant      = m;
                const tally t = against_the_sketch<2>(o, 9);
                std::printf("  mutant %d %llu", m, static_cast<unsigned long long>(t.differ));
                told = told && t.differ != 0u;
            }
            std::printf("\n");
            verdict(told, "1: the comparison tells each of the model's mutants from the sketch");
            // Section 4's model against the exchange written for the purpose (exchange_reporting.h). Nine
            // calls reach a post that replaces a design never taken; they do not reach the guard.
            std::printf("   section 4's model, a post that reports and the guard, against sketch::reporting_exchange "
                        "and\n   sketch::reporting_slots (a stage that fades):\n");
            std::printf("   %-5s %-6s %-12s %12s %14s %14s %8s\n", "slots", "stage", "generation 0", "sequences",
                        "calls", "compared", "differ");
            std::uint64_t reporting = 0;
            std::uint64_t apart     = 0;
            for (const std::uint32_t first : {0u, 0xFFFFFFFEu}) {
                options o;
                o.fades           = true;
                o.first           = first;
                const tally three = against_the_sketch<3, true>(o, 9);
                const tally four  = against_the_sketch<4, true>(o, 9);
                for (const tally* t : {&three, &four}) {
                    std::printf("   %-5d %-6s %-12s %12llu %14llu %14llu %8llu\n", t == &three ? 3 : 4, "fades",
                                first == 0u ? "0" : "2^32 - 2", static_cast<unsigned long long>(t->sequences),
                                static_cast<unsigned long long>(t->calls), static_cast<unsigned long long>(t->compared),
                                static_cast<unsigned long long>(t->differ));
                    reporting += t->differ;
                }
                // And the two models are told apart: the model that does not report against the same type.
                options plain;
                plain.fades           = true;
                plain.first           = first;
                plain.slots           = 3;
                plain.bits            = 32;
                plain.any_free        = false;
                auto             real = std::make_unique<real_side<3, true>>();
                tally            t;
                std::vector<int> calls(9, 0);
                for (;;) {
                    run_sequence(plain, calls, *real, t);
                    unsigned place = 0;
                    while (place < 9u && calls[place] == 4) {
                        calls[place] = 0;
                        ++place;
                    }
                    if (place == 9u) {
                        break;
                    }
                    ++calls[place];
                }
                apart += t.differ;
            }
            std::printf("   the model that does not report against the same type, 3 slots: comparisons that differ "
                        "%llu\n",
                        static_cast<unsigned long long>(apart));
            verdict(reporting == 0u && apart != 0u,
                    "1: section 4's model is sketch::reporting_exchange, call for call, to a post that replaces a "
                    "design never taken");
        }
    }

    // Section 2: the sketch as it is.

    void row_header() {
        std::printf("   %-5s %-30s %-10s %-9s %6s %9s %7s %-24s %-9s %-9s %8s %7s\n", "slots", "stage", "first table",
                    "modulo", "depth", "states", "closed", "interleavings", "stale", "can post", "held up", "alone");
    }

    found row(const options& o, unsigned max_depth, unsigned path_depth) {
        const found f = explore(o, max_depth, path_depth);
        char        modulo[16];
        std::snprintf(modulo, sizeof(modulo), "2^%u", o.bits);
        char alone[24];
        if (f.most_alone >= k_alone_cap) {
            std::snprintf(alone, sizeof(alone), "%u..any", f.least_alone);
        }
        else {
            std::snprintf(alone, sizeof(alone), "%u..%u", f.least_alone, f.most_alone);
        }
        const std::string paths =
            f.path_depth == 0u ? std::string("-") : decimal(f.paths) + " of " + std::to_string(f.path_depth);
        std::printf("   %-5u %-30s %-10s %-9s %6u %9zu %7s %-24s %-9s %-9s %8zu %7s\n", o.slots, stage_name(o),
                    o.first_in_slot ? "slot 0" : "elsewhere", modulo, f.depth, f.states, f.closed ? "yes" : "no",
                    paths.c_str(), f.violated ? "READ" : "never", f.stuck ? "NOT" : "always", f.held_up, alone);
        return f;
    }

    void section_2() {
        std::printf("\n== 2. The sketch as it is: every interleaving ==\n");
        std::printf("   depth: the longest interleaving that reached a new state. closed: no state was left to "
                    "expand, so every\n   reachable state of the model was seen (generations modulo 2^4, where the "
                    "states are finitely many);\n   modulo 2^32 the search stops at 22 steps. interleavings: the "
                    "sequences of exactly that many steps.\n   stale: a read of storage written since it was posted. "
                    "can post: in every state, once the audio side\n   has taken, settled and released, the control "
                    "side has a slot to post from. held up: states where the\n   control side cannot post until the "
                    "audio side takes a step. alone: the fewest posts in a row the\n   control side can make from a "
                    "state where the audio side is at rest, and the most from any state.\n");
        row_header();
        bool safe       = true;
        bool live       = true;
        bool all_closed = true;
        bool alone_ok   = true;
        for (const unsigned slots : {2u, 3u}) {
            for (const int stage : {0, 1, 2, 3}) {
                for (const bool in_slot : {true, false}) {
                    options o;
                    o.slots          = slots;
                    o.fades          = stage >= 2;
                    o.retake         = stage != 3;
                    o.apply_reads    = stage == 1;
                    o.first_in_slot  = in_slot;
                    o.bits           = 32;
                    const found deep = row(o, 22, 22);
                    o.bits           = 4;
                    const found all  = row(o, 100000, 0);
                    safe             = safe && !deep.violated && !all.violated;
                    live             = live && !deep.stuck && !all.stuck;
                    all_closed       = all_closed && all.closed;
                    // With the first table in a slot the control side has slots - 1 to post from, else slots.
                    alone_ok = alone_ok && all.most_alone == (in_slot ? slots - 1u : slots);
                }
            }
        }
        verdict(safe, "2: no interleaving reads storage written since it was posted, with 2 slots and with 3");
        verdict(live,
                "2: once the audio side has taken, settled and released, the control side can post, in every state");
        verdict(all_closed, "2: modulo 2^4 every reachable state was seen, through the wrap");
        verdict(alone_ok, "2: with the audio side taking no step the control side posts at most once a slot the stage "
                          "does not hold, and is then held up");

        std::printf("\n   The shortest way to a held up control side, 2 slots and then 3 (the stage steps, the first "
                    "table in slot 0):\n");
        for (const unsigned slots : {2u, 3u}) {
            options o;
            o.slots       = slots;
            const found f = explore(o, 12, 0);
            std::printf("    %u slots, %zu steps; it can post again once the audio side has taken and released:\n",
                        slots, f.held_up_path.size());
            print_path(o, f.held_up_path, false, false);
        }
    }

    // Section 3: the mutants.

    void mutant_row(const char* name, options o, unsigned max_depth, bool expect_stale, bool expect_stuck) {
        const found f = explore(o, max_depth, 0);
        std::printf("\n   %s\n   (%u slots, the stage %s, generations modulo 2^%u; %zu states searched)\n", name,
                    o.slots, stage_name(o), o.bits, f.states);
        if (f.violated) {
            std::printf("    a read of storage written since it was posted, in %zu steps:\n",
                        f.violation.size() + (f.violation_apply ? 0u : 1u));
            print_path(o, f.violation, true, f.violation_apply);
        }
        else {
            std::printf("    no read of storage written since it was posted, to %u steps%s\n", f.depth,
                        f.closed ? " (every reachable state)" : "");
        }
        if (f.stuck && f.violated) {
            std::printf("    and, on the way, a state from which the control side cannot post though the audio side "
                        "takes, settles and\n    releases: after %zu of those steps\n",
                        f.stuck_path.size());
        }
        else if (f.stuck) {
            std::printf("    a state from which the control side cannot post though the audio side takes, settles and "
                        "releases,\n    %s%zu steps:\n",
                        f.stuck_path.empty() ? "the first, in " : "in ", f.stuck_path.size());
            print_path(o, f.stuck_path, false, false);
        }
        char line[200];
        if (expect_stale) {
            std::snprintf(line, sizeof(line), "3: caught, by a stale read: %s", name);
            verdict(f.violated, line);
        }
        else if (expect_stuck) {
            std::snprintf(line, sizeof(line), "3: caught, by a control side that can never post: %s", name);
            verdict(f.stuck && !f.violated, line);
        }
        else {
            std::snprintf(line, sizeof(line), "3: nothing to catch: %s", name);
            verdict(!f.violated && !f.stuck, line);
        }
    }

    void section_3() {
        std::printf(
            "\n== 3. The rule and the type, broken one place at a time: the shortest counterexample of each ==\n");
        options o;
        o.slots  = 2;
        o.mutant = k_reuse_at_equal;
        mutant_row("mutant 1: storage reused once released() >= g", o, 14, true, false);

        o        = options{};
        o.slots  = 2;
        o.fades  = true;
        o.mutant = k_folded;
        mutant_row("mutant 2: release() folded into take(), under a stage that fades", o, 14, true, false);
        o.fades = false;
        mutant_row("mutant 2 under a stage that steps (the fold is then sound)", o, 22, false, false);
        o.bits = 4;
        mutant_row("mutant 2 under a stage that steps, modulo 2^4", o, 100000, false, false);

        o             = options{};
        o.slots       = 2;
        o.apply_reads = true;
        o.mutant      = k_ack_first;
        mutant_row("mutant 3: the acknowledgement posted before the design is applied, apply() reading the table "
                   "the stage held",
                   o, 14, true, false);
        o.apply_reads = false;
        o.fades       = true;
        mutant_row("mutant 3 under a stage that fades", o, 14, true, false);
        o.fades = false;
        o.bits  = 4;
        mutant_row("mutant 3 under a stage that steps and whose apply() reads no table (sound, as mutant 2 is)", o,
                   100000, false, false);

        o        = options{};
        o.slots  = 2;
        o.mutant = k_one_box;
        mutant_row("mutant 4: one mailbox both ways", o, 14, true, false);
        o.mutant = k_one_box_tagged;
        mutant_row("mutant 4, each side dropping what is not for it", o, 14, false, true);

        o        = options{};
        o.slots  = 2;
        o.mutant = k_off_by_one;
        mutant_row("mutant 5: the bookkeeping records a slot against the generation before its post's", o, 14, true,
                   false);
        o.slots = 3;
        mutant_row("mutant 5, with 3 slots", o, 14, true, false);

        o        = options{};
        o.slots  = 2;
        o.bits   = 3;
        o.mutant = k_plain_compare;
        mutant_row("mutant 6: generations compared as plain numbers, the rule as PLAN.md words it, at the wrap", o,
                   100000, true, false);

        o        = options{};
        o.slots  = 2;
        o.mutant = k_short_scan;
        mutant_row("mutant 7: the bookkeeping's scan stops one slot short", o, 14, false, true);
    }

    // Section 4: a post that says whether it replaced a design never taken.

    void section_4() {
        std::printf(
            "\n== 4. If a post said whether it replaced a design never taken (the public mailbox does not) ==\n");
        std::printf("   The control side then knows at once that the replaced design's storage is free. Generations "
                    "modulo 2^4,\n   every reachable state. guard: the bookkeeping refuses a post 2^3 - 1 generations "
                    "ahead of the release.\n   between: the held up states that lie between two callbacks (no take "
                    "under way, the stage released\n   or still fading) and are not the guard's.\n");
        std::printf("   %-5s %-30s %-6s %9s %7s %-9s %-9s %8s %10s %7s\n", "slots", "stage", "guard", "states",
                    "closed", "stale", "can post", "held up", "between", "alone");
        bool    guarded_safe     = true;
        bool    three_never      = false;
        bool    four_never       = false;
        bool    two_held_up      = false;
        bool    unguarded_caught = false;
        options witness;
        found   witness_found;
        for (const bool guard : {false, true}) {
            for (const unsigned slots : {2u, 3u, 4u}) {
                for (const int stage : {0, 2, 3}) {
                    options o;
                    o.slots       = slots;
                    o.fades       = stage >= 2;
                    o.retake      = stage != 3;
                    o.bits        = 4;
                    o.reports     = true;
                    o.guard       = guard;
                    const found f = explore(o, 100000, 0);
                    char        alone[24];
                    if (f.most_alone >= k_alone_cap) {
                        std::snprintf(alone, sizeof(alone), "%u..any", f.least_alone);
                    }
                    else {
                        std::snprintf(alone, sizeof(alone), "%u..%u", f.least_alone, f.most_alone);
                    }
                    std::printf("   %-5u %-30s %-6s %9zu %7s %-9s %-9s %8zu %10zu %7s\n", slots, stage_name(o),
                                guard ? "yes" : "no", f.states, f.closed ? "yes" : "no", f.violated ? "READ" : "never",
                                f.stuck ? "NOT" : "always", f.held_up, f.held_up_between, alone);
                    if (guard) {
                        guarded_safe = guarded_safe && !f.violated && !f.stuck && f.closed;
                        if (slots == 2u && stage == 0) {
                            two_held_up = f.held_up_between != 0u;
                        }
                        if (slots == 3u && stage == 0) {
                            three_never = f.held_up_between == 0u;
                        }
                        if (slots == 4u && stage == 3) {
                            four_never = f.held_up_between == 0u;
                        }
                    }
                    else if (f.violated && !unguarded_caught) {
                        unguarded_caught = true;
                        witness          = o;
                        witness_found    = f;
                    }
                }
            }
        }
        verdict(guarded_safe, "4: with the guard, no stale read and the control side can always post after the audio "
                              "side has run");
        verdict(two_held_up, "4: with 2 slots the control side is still held up while a post waits");
        verdict(three_never, "4: with 3 slots and a stage that steps, the control side is never held up between two "
                             "callbacks, short of the guard");
        verdict(four_never, "4: with 4 slots and a stage that fades and settles before it takes, the same");
        verdict(unguarded_caught, "4: without the guard the control side runs half the generations ahead, and the "
                                  "comparison then frees a slot still posted");
        if (unguarded_caught) {
            std::printf("   the shortest such interleaving (%u slots, the stage %s), %zu steps:\n", witness.slots,
                        stage_name(witness), witness_found.violation.size() + 1u);
            print_path(witness, witness_found.violation, true, witness_found.violation_apply);
        }
    }

} // namespace


int main() {
    section_1();
    if (EXCHANGE_SKETCH_MUTANT == 0) {
        section_2();
        section_3();
        section_4();
    }
    std::printf("\n%d FAIL\n", g_fails);
    return g_fails;
}
