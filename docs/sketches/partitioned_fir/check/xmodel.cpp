// Copyright 2026 Timothy Place
//
// An independent checker's model of sketch::exchange<T> with sketch::exchange_slots<N>
// (docs/sketches/partitioned_fir/exchange/exchange_sketch.h), written apart from the sketch's own
// exchange_model.cpp and at a finer grain: one step is one access to something the two sides
// share. catenae::mailbox's own steps are modelled from include/catenae/mailbox.h: a post is the
// begin and the end of the write into the poster's slot and the exchange of the middle word; a
// take is the load of the middle word, the exchange, and the read of the slot. A table is written
// in two steps (begin, end) and read in two (begin, end), so a write that overlaps a read is seen
// as well as a read after a write.
//
// Generations are kept as exact integers relative to the audio side's acknowledged generation
// (the state is normalised after every step). Every use of a generation in the header is a copy,
// an equality, a + 1, or generation_after(a, b), which reads the difference alone; so the
// exploration from generation 0 is the exploration from any generation, the wrap among them, as
// long as two live generations never stand 2^31 apart. The model asserts that they never stand
// more than 100 apart, and prints the largest distance seen.

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

namespace {

    constexpr std::uint8_t k_none      = 0xF; // no design (the stage's old design, when settled)
    constexpr std::uint8_t k_fresh     = 4;
    constexpr int          k_max_slots = 4;

    std::uint8_t after(std::uint8_t s) {
        return s == 2 ? 0 : static_cast<std::uint8_t>(s + 1);
    }
    std::uint8_t before(std::uint8_t s) {
        return s == 0 ? 2 : static_cast<std::uint8_t>(s - 1);
    }
    std::uint8_t to_middle(std::uint8_t slot) {
        return before(slot);
    }
    std::uint8_t middle_of(std::uint8_t word) {
        return after(word & 3);
    }
    std::uint8_t to_taker(std::uint8_t slot) {
        return after(slot);
    }
    std::uint8_t taker_of(std::uint8_t stored) {
        return before(stored);
    }

    enum class stage_kind { step, fade };
    enum class form_kind {
        form0,    // take; run; release if settled        (together/callbacks.h form 0)
        form3,    // take; release if settled; run        (form 3)
        mistake1, // take; release; run                   (form 1)
        mistake2, // s = settled; take; release if s; run (form 2)
    };

    struct config {
        int        slots;
        stage_kind stage;
        form_kind  form;
        bool       first_elsewhere; // the stage's first design views no slot
        bool       stage_reset;     // the audio side may reset its stage at a callback's start
        int        exchange_reset;  // 0 none; 1 exchange.reset() + first_is(cur) whenever both sides are between calls;
                                    // 2 the same only while the stage has settled
        int        mutant;          // 0 none; 1 a slot is free once its own generation is released (>=)
        bool       skip_take = false; // the audio side may leave the take out of any callback (a gate of any kind)
        bool       slotless  = false; // the control side may post a design that views no slot, recorded nowhere,
                                      // while the newest generation is at most 3 past the oldest one still held
    };

    struct state {
        // forward mailbox: carried{design, generation}
        std::uint8_t f_mid, f_poster, f_taker;
        std::uint8_t f_slot[3];
        std::int8_t  f_gen[3];
        std::uint8_t f_stale[3];
        std::uint8_t f_torn[3];
        // back mailbox: a generation
        std::uint8_t b_mid, b_poster, b_taker;
        std::int8_t  b_gen[3];
        std::uint8_t b_torn[3];
        // the exchange's four words
        std::int8_t posted, released, taken, ack;
        // the helper
        std::int8_t  h_gen[k_max_slots];
        std::uint8_t h_busy;
        // the tables
        std::uint8_t writing, reading;
        // the stage
        std::uint8_t cur, old, cur_stale, old_stale;
        // the control side
        std::uint8_t cpc, c_slot, c_newest;
        // the audio side
        std::uint8_t aop, asub, a_newest, a_snap;
    };

    struct result {
        bool        violated = false;
        std::string what;
    };

    bool gen_after(int a, int b) {
        return a > b; // exact while |a - b| < 2^31
    }

    int g_largest_distance = 0;

    void normalise(const config& cfg, state& s) {
        // What nothing reads before it is written again is zeroed, so that equal futures are one state.
        const std::uint8_t fp = s.f_poster;
        const std::uint8_t fm = middle_of(s.f_mid);
        const std::uint8_t ft = taker_of(s.f_taker);
        const bool         control_posting = s.cpc >= 6 && s.cpc <= 7;
        const bool         audio_taking    = s.a_newest != 0xFF;
        auto clear_f = [&](std::uint8_t i) {
            s.f_slot[i]  = 0;
            s.f_gen[i]   = 0;
            s.f_stale[i] = 0;
            s.f_torn[i]  = 0;
        };
        if (!control_posting) {
            clear_f(fp);
        }
        if ((s.f_mid & k_fresh) == 0) {
            clear_f(fm);
        }
        if (!audio_taking) {
            clear_f(ft);
        }
        const std::uint8_t bp = s.b_poster;
        const std::uint8_t bm = middle_of(s.b_mid);
        const std::uint8_t bt = taker_of(s.b_taker);
        const bool         audio_posting  = s.asub >= 6 && s.asub <= 7;
        const bool         control_taking = s.cpc == 2;
        auto clear_b = [&](std::uint8_t i) {
            s.b_gen[i]  = 0;
            s.b_torn[i] = 0;
        };
        if (!audio_posting) {
            clear_b(bp);
        }
        if ((s.b_mid & k_fresh) == 0) {
            clear_b(bm);
        }
        if (!control_taking) {
            clear_b(bt);
        }
        for (int i = 0; i < k_max_slots; ++i) {
            if (i >= cfg.slots || ((s.h_busy >> i) & 1) == 0) {
                s.h_gen[i] = 0;
            }
        }
        if (s.old == k_none) {
            s.old_stale = 0;
        }
        // Relative to the acknowledged generation.
        const int base = s.ack;
        int       lo = 0;
        int       hi = 0;
        auto rel = [&](std::int8_t& g, bool live) {
            if (live) {
                const int v = g - base;
                lo          = std::min(lo, v);
                hi          = std::max(hi, v);
                if (v < -100 || v > 100) {
                    std::printf("a live generation stands more than 100 from the acknowledged one\n");
                    std::exit(3);
                }
                g = static_cast<std::int8_t>(v);
            }
        };
        rel(s.posted, true);
        rel(s.released, true);
        rel(s.taken, true);
        if (control_posting) {
            rel(s.f_gen[fp], true);
        }
        if ((s.f_mid & k_fresh) != 0) {
            rel(s.f_gen[fm], true);
        }
        if (audio_taking) {
            rel(s.f_gen[ft], true);
        }
        if (audio_posting) {
            rel(s.b_gen[bp], true);
        }
        if ((s.b_mid & k_fresh) != 0) {
            rel(s.b_gen[bm], true);
        }
        if (control_taking) {
            rel(s.b_gen[bt], true);
        }
        for (int i = 0; i < cfg.slots; ++i) {
            rel(s.h_gen[i], ((s.h_busy >> i) & 1) != 0);
        }
        s.ack              = 0;
        g_largest_distance = std::max(g_largest_distance, hi - lo);
    }

    std::string key_of(const state& s) {
        return std::string(reinterpret_cast<const char*>(&s), sizeof s);
    }

    state initial(const config& cfg) {
        state s;
        std::memset(&s, 0, sizeof s);
        s.cur      = cfg.first_elsewhere ? static_cast<std::uint8_t>(cfg.slots) : 0;
        s.old      = k_none;
        s.h_busy   = cfg.first_elsewhere ? 0 : 1; // all zero: slot 0 holds generation 0
        s.a_newest = 0xFF;
        s.c_newest = 0xFF;
        return s;
    }

    // The audio side's callback, as a list of operations by form.
    enum op : std::uint8_t { op_snap, op_take, op_run, op_rel_if_settled, op_rel, op_rel_if_snap, op_end };

    const op* ops_of(form_kind f) {
        static const op f0[] = {op_take, op_run, op_rel_if_settled, op_end};
        static const op f3[] = {op_take, op_rel_if_settled, op_run, op_end};
        static const op m1[] = {op_take, op_rel, op_run, op_end};
        static const op m2[] = {op_snap, op_take, op_rel_if_snap, op_run, op_end};
        switch (f) {
            case form_kind::form0: return f0;
            case form_kind::form3: return f3;
            case form_kind::mistake1: return m1;
            default: return m2;
        }
    }

    struct successor {
        state       next;
        std::string label;
        result      r;
    };

    void mark_stale(const config& cfg, state& s, std::uint8_t slot) {
        static_cast<void>(cfg);
        for (int i = 0; i < 3; ++i) {
            if (s.f_slot[i] == slot) {
                s.f_stale[i] = 1;
            }
        }
        if (s.cur == slot) {
            s.cur_stale = 1;
        }
        if (s.old == slot) {
            s.old_stale = 1;
        }
    }

    // The helper's free_slot(released), and the control side's next step by its answer.
    void free_slot(const config& cfg, state& s) {
        for (int i = 0; i < cfg.slots; ++i) {
            const bool busy   = ((s.h_busy >> i) & 1) != 0;
            const bool passed = cfg.mutant == 1 ? !gen_after(s.h_gen[i], s.released) : gen_after(s.released, s.h_gen[i]);
            if (busy && passed) {
                s.h_busy = static_cast<std::uint8_t>(s.h_busy & ~(1u << i));
            }
        }
        for (int i = 0; i < cfg.slots; ++i) {
            if (((s.h_busy >> i) & 1) == 0) {
                s.c_slot = static_cast<std::uint8_t>(i);
                s.cpc    = 3;
                return;
            }
        }
        s.cpc = 0;
    }

    // One step of the control side. Its program: released() (0, 1, 2), free_slot, write the table
    // (3, 4), post (5, 6, 7), and the helper's posted().
    successor control_step(const config& cfg, const state& from) {
        successor out{from, "", {}};
        state&    s = out.next;
        switch (s.cpc) {
            case 0:
                if ((s.b_mid & k_fresh) != 0) {
                    s.cpc     = 1;
                    out.label = "control: released() loads the back word: fresh";
                }
                else {
                    free_slot(cfg, s);
                    out.label = s.cpc == 3 ? "control: released() finds nothing; free_slot gives slot " + std::to_string(s.c_slot)
                                           : "control: released() finds nothing; free_slot gives none";
                }
                break;
            case 1: {
                const std::uint8_t was    = s.b_mid;
                s.b_mid                   = to_middle(taker_of(s.b_taker));
                const std::uint8_t newest = middle_of(was);
                s.b_taker                 = to_taker(newest);
                s.c_newest                = newest;
                s.cpc                     = 2;
                out.label                 = "control: released() exchanges the back word";
                break;
            }
            case 2: {
                if (s.b_torn[s.c_newest] != 0) {
                    out.r = {true, "the control side reads a back slot while the audio side writes it"};
                }
                s.released = s.b_gen[s.c_newest];
                s.c_newest = 0xFF;
                free_slot(cfg, s);
                out.label = "control: released() reads the generation released (the audio side's acknowledged, " + std::to_string(s.released - s.ack) + ")"
                            + (s.cpc == 3 ? "; free_slot gives slot " + std::to_string(s.c_slot) : "; free_slot gives none");
                break;
            }
            case 3: {
                const std::uint8_t bit = static_cast<std::uint8_t>(1u << s.c_slot);
                if ((s.reading & bit) != 0) {
                    out.r = {true, "the control side begins to write a table the audio side is reading"};
                }
                s.writing = static_cast<std::uint8_t>(s.writing | bit);
                mark_stale(cfg, s, s.c_slot);
                s.cpc     = 4;
                out.label = "control: begins to write table " + std::to_string(s.c_slot);
                break;
            }
            case 4:
                s.writing = static_cast<std::uint8_t>(s.writing & ~(1u << s.c_slot));
                s.cpc     = 5;
                out.label = "control: has written table " + std::to_string(s.c_slot);
                break;
            case 5:
                s.f_torn[s.f_poster]  = 1;
                s.f_slot[s.f_poster]  = s.c_slot;
                s.f_gen[s.f_poster]   = static_cast<std::int8_t>(s.posted + 1);
                s.f_stale[s.f_poster] = 0;
                s.cpc                 = 6;
                out.label             = "control: post() begins the value in its slot";
                break;
            case 6:
                s.f_torn[s.f_poster] = 0;
                s.cpc                = 7;
                out.label            = "control: post() has the value in its slot";
                break;
            default: {
                const std::uint8_t was = s.f_mid;
                s.f_mid                = static_cast<std::uint8_t>(to_middle(s.f_poster) | k_fresh);
                s.f_poster             = middle_of(was);
                s.posted               = static_cast<std::int8_t>(s.posted + 1);
                if (s.c_slot < cfg.slots) {
                    s.h_gen[s.c_slot] = s.posted;
                    s.h_busy          = static_cast<std::uint8_t>(s.h_busy | (1u << s.c_slot));
                }
                s.cpc                  = 0;
                out.label = "control: post() exchanges the forward word: generation " + std::to_string(s.posted - s.ack)
                            + " views table " + std::to_string(s.c_slot);
                break;
            }
        }
        return out;
    }

    bool settled(const state& s) {
        return s.old == k_none;
    }

    // Moves the audio side to its next operation's first step.
    void next_op(const config& cfg, state& s) {
        const op* ops = ops_of(cfg.form);
        ++s.aop;
        if (ops[s.aop] == op_end) {
            s.aop = 0;
        }
        s.asub = 0;
    }

    // The steps of the audio side from a state: one, or two where a fade may or may not complete,
    // or where the stage may be reset.
    void audio_steps(const config& cfg, const state& from, std::vector<successor>& outs, int choice_limit = 2) {
        const op* ops = ops_of(cfg.form);
        const op  o   = ops[from.aop];
        auto push = [&](const state& s, const std::string& label, result r = {}) { outs.push_back({s, label, r}); };
        state s = from;
        switch (o) {
            case op_snap:
                s.a_snap = settled(s) ? 1 : 0;
                // local: goes on with the take's first step in one move
                next_op(cfg, s);
                {
                    std::vector<successor> more;
                    audio_steps(cfg, s, more, choice_limit);
                    for (successor& m : more) {
                        m.label = "audio: asks settled (" + std::to_string(s.a_snap) + "); " + m.label;
                        outs.push_back(m);
                    }
                }
                return;
            case op_take:
                if (s.asub == 0) {
                    if (cfg.stage_reset && !settled(s) && choice_limit > 1) {
                        // The stage's own reset in mid-fade: the old design is read no more.
                        state r   = s;
                        r.old     = k_none;
                        r.asub    = 0;
                        std::vector<successor> more;
                        audio_steps(cfg, r, more, 1);
                        for (successor& m : more) {
                            m.label = "audio: resets its stage; " + m.label;
                            outs.push_back(m);
                        }
                    }
                    if (cfg.skip_take && choice_limit > 1) {
                        state skipped = s;
                        next_op(cfg, skipped);
                        push(skipped, "audio: does not take in this callback");
                    }
                    if ((s.f_mid & k_fresh) != 0) {
                        s.asub = 1;
                        push(s, "audio: take() loads the forward word: fresh");
                    }
                    else {
                        next_op(cfg, s);
                        // Finding nothing is a load of the shared word: a step of its own.
                        push(s, "audio: take() loads the forward word: nothing");
                    }
                }
                else if (s.asub == 1) {
                    const std::uint8_t was    = s.f_mid;
                    s.f_mid                   = to_middle(taker_of(s.f_taker));
                    const std::uint8_t newest = middle_of(was);
                    s.f_taker                 = to_taker(newest);
                    s.a_newest                = newest;
                    s.asub                    = 2;
                    push(s, "audio: take() exchanges the forward word");
                }
                else {
                    result r;
                    if (s.f_torn[s.a_newest] != 0) {
                        r = {true, "the audio side reads a forward slot while the control side writes it"};
                    }
                    s.taken = s.f_gen[s.a_newest];
                    if (cfg.stage == stage_kind::fade && s.old == k_none) {
                        s.old       = s.cur;
                        s.old_stale = s.cur_stale;
                    }
                    s.cur             = s.f_slot[s.a_newest];
                    s.cur_stale       = s.f_stale[s.a_newest];
                    const int label_g = s.taken - s.ack;
                    s.a_newest        = 0xFF;
                    next_op(cfg, s);
                    push(s, "audio: take() reads generation " + std::to_string(label_g) + ", table " + std::to_string(s.cur)
                                + ", and the stage is given it",
                         r);
                }
                return;
            case op_run: {
                // asub 0: begin to read the old table; 1: end; 2: begin the current; 3: end, and the hop.
                const bool old_is_table = s.old != k_none && s.old < cfg.slots;
                const bool cur_is_table = s.cur < cfg.slots;
                if (s.asub == 0 && !old_is_table) {
                    s.asub = 2;
                }
                if (s.asub == 2 && !cur_is_table) {
                    s.asub = 4; // nothing to read: the hop's choice alone
                }
                if (s.asub == 0 || s.asub == 2) {
                    const std::uint8_t table = s.asub == 0 ? s.old : s.cur;
                    const bool         stale = s.asub == 0 ? s.old_stale != 0 : s.cur_stale != 0;
                    const std::uint8_t bit   = static_cast<std::uint8_t>(1u << table);
                    result             r;
                    if ((s.writing & bit) != 0) {
                        r = {true, "the audio side reads a table the control side is writing"};
                    }
                    else if (stale) {
                        r = {true, "the audio side reads a table written again since its design was posted"};
                    }
                    s.reading = static_cast<std::uint8_t>(s.reading | bit);
                    const std::string label = std::string("audio: begins to read ") + (s.asub == 0 ? "the old table " : "the table ")
                                              + std::to_string(table);
                    ++s.asub;
                    push(s, label, r);
                    return;
                }
                if (s.asub == 1) {
                    s.reading = static_cast<std::uint8_t>(s.reading & ~(1u << s.old));
                    s.asub    = 2;
                    push(s, "audio: has read the old table");
                    return;
                }
                // asub 3 (the end of the current table's read) or 4 (nothing was read)
                if (s.asub == 3) {
                    s.reading = static_cast<std::uint8_t>(s.reading & ~(1u << s.cur));
                }
                if (s.old != k_none) {
                    state done = s;
                    done.old   = k_none;
                    next_op(cfg, done);
                    push(done, "audio: has run; the faded hop is out, the stage has settled");
                    if (choice_limit > 1) {
                        next_op(cfg, s);
                        push(s, "audio: has run; the hop is not out yet");
                    }
                }
                else {
                    next_op(cfg, s);
                    push(s, "audio: has run");
                }
                return;
            }
            default: {
                // A release, conditional or not. asub 0 decides; 5, 6, 7 are the back post's steps.
                if (s.asub == 0) {
                    const bool wanted = o == op_rel || (o == op_rel_if_settled && settled(s)) || (o == op_rel_if_snap && s.a_snap != 0);
                    if (!wanted || s.taken == s.ack) {
                        // Local only: goes on with the next operation's first step in one move,
                        // unless the callback ends here: between callbacks is a state of its own.
                        next_op(cfg, s);
                        if (s.aop == 0) {
                            push(s, std::string("audio: release() ") + (wanted ? "has nothing to say" : "is not called")
                                        + "; the callback returns");
                            return;
                        }
                        std::vector<successor> more;
                        audio_steps(cfg, s, more, choice_limit);
                        for (successor& m : more) {
                            m.label = std::string("audio: release() ") + (wanted ? "has nothing to say; " : "is not called; ") + m.label;
                            outs.push_back(m);
                        }
                        return;
                    }
                    s.b_torn[s.b_poster] = 1;
                    s.b_gen[s.b_poster]  = s.taken;
                    s.asub               = 6;
                    push(s, "audio: release() begins generation " + std::to_string(s.taken - s.ack) + " in its back slot");
                }
                else if (s.asub == 6) {
                    s.b_torn[s.b_poster] = 0;
                    s.asub               = 7;
                    push(s, "audio: release() has the generation in its back slot");
                }
                else {
                    const std::uint8_t was = s.b_mid;
                    s.b_mid                = static_cast<std::uint8_t>(to_middle(s.b_poster) | k_fresh);
                    s.b_poster             = middle_of(was);
                    const int said         = s.taken - s.ack;
                    s.ack                  = s.taken;
                    next_op(cfg, s);
                    push(s, "audio: release() exchanges the back word: generation " + std::to_string(said) + " released");
                }
                return;
            }
        }
    }

    bool mailbox_sound(const state& s) {
        // Each side's slot, and the middle one, are a permutation of the three.
        const std::uint8_t f[3] = {s.f_poster, middle_of(s.f_mid), taker_of(s.f_taker)};
        const std::uint8_t b[3] = {s.b_poster, middle_of(s.b_mid), taker_of(s.b_taker)};
        return f[0] != f[1] && f[1] != f[2] && f[0] != f[2] && b[0] != b[1] && b[1] != b[2] && b[0] != b[2] && f[0] < 3 && f[1] < 3
               && f[2] < 3 && b[0] < 3 && b[1] < 3 && b[2] < 3;
    }

    // Whether, once the audio side has taken, settled and released, the control side can post:
    // the audio side alone until a whole callback neither takes nor is unsettled nor has a
    // generation to say; then the control side alone until it has a slot, or has asked twice in vain.
    bool control_can_post_after_audio(const config& cfg, state s) {
        if (s.cpc >= 3) {
            return true; // it is posting
        }
        for (int guard = 0; guard < 400; ++guard) {
            std::vector<successor> outs;
            audio_steps(cfg, s, outs, 1);
            s = outs.front().next;
            normalise(cfg, s);
            if (s.aop == 0 && s.asub == 0 && (s.f_mid & k_fresh) == 0 && settled(s) && s.taken == s.ack) {
                break;
            }
        }
        int asked = 0;
        for (int guard = 0; guard < 100 && asked < 3; ++guard) {
            const std::uint8_t was = s.cpc;
            s                      = control_step(cfg, s).next;
            normalise(cfg, s);
            if (s.cpc >= 3) {
                return true;
            }
            if (s.cpc == 0 && was != 1) {
                ++asked;
            }
        }
        return false;
    }

    struct row {
        std::size_t states = 0;
        std::size_t steps  = 0;
        bool        violated = false;
        std::string what;
        std::vector<std::string> trace;
        std::size_t cannot_post = 0;
        int         alone = 0;
        bool        permutation_broken = false;
    };

    row explore(const config& cfg, bool want_trace) {
        row                                          out;
        std::vector<state>                           seen;
        std::vector<std::uint32_t>                   parent;
        std::vector<std::string>                     label;
        std::unordered_map<std::string, std::uint32_t> index;
        state first = initial(cfg);
        normalise(cfg, first);
        seen.push_back(first);
        parent.push_back(0xFFFFFFFFu);
        label.emplace_back("");
        index.emplace(key_of(first), 0u);
        // The control side alone, from rest: how many designs it posts before it is held up.
        {
            state s     = first;
            int   posts = 0;
            int   asked = 0;
            for (int guard = 0; guard < 1000 && asked < 3; ++guard) {
                const std::uint8_t was = s.cpc;
                s                      = control_step(cfg, s).next;
                normalise(cfg, s);
                if (was == 7) {
                    ++posts;
                    asked = 0;
                }
                if (s.cpc == 0 && was != 7 && was != 1) {
                    ++asked;
                }
            }
            out.alone = posts;
        }
        for (std::size_t at = 0; at < seen.size(); ++at) {
            const state here = seen[at];
            if (!mailbox_sound(here)) {
                out.permutation_broken = true;
            }
            if (!control_can_post_after_audio(cfg, here)) {
                ++out.cannot_post;
            }
            std::vector<successor> outs;
            outs.push_back(control_step(cfg, here));
            int lowest = std::min<int>(here.ack, here.released);
            for (int i = 0; i < cfg.slots; ++i) {
                if (((here.h_busy >> i) & 1) != 0) {
                    lowest = std::min<int>(lowest, here.h_gen[i]);
                }
            }
            if (cfg.slotless && here.cpc == 0 && here.posted - lowest <= 3) {
                state s  = here;
                s.c_slot = static_cast<std::uint8_t>(cfg.slots); // no slot: nothing is written, nothing recorded
                s.cpc    = 5;
                outs.push_back({s, "control: will post a design that views no slot", {}});
            }
            audio_steps(cfg, here, outs);
            if (cfg.exchange_reset != 0 && here.cpc == 0 && here.aop == 0 && here.asub == 0
                && (cfg.exchange_reset == 1 || settled(here))) {
                // exchange.reset(), and the helper told first_is(the slot the stage's design views).
                state s = here;
                s.f_mid = s.f_poster = s.f_taker = 0;
                s.b_mid = s.b_poster = s.b_taker = 0;
                s.posted = s.released = s.taken = s.ack = 0;
                for (int i = 0; i < k_max_slots; ++i) {
                    s.h_gen[i] = 0;
                }
                s.h_busy = s.cur < cfg.slots ? static_cast<std::uint8_t>(1u << s.cur) : 0;
                outs.push_back({s, "neither side running: exchange.reset(), first_is(the stage's design's slot)", {}});
            }
            for (successor& n : outs) {
                ++out.steps;
                if (n.r.violated && !out.violated) {
                    out.violated = true;
                    out.what     = n.r.what;
                    if (want_trace) {
                        std::vector<std::string> back;
                        back.push_back(n.label);
                        for (std::uint32_t p = static_cast<std::uint32_t>(at); p != 0xFFFFFFFFu && parent[p] != 0xFFFFFFFFu; p = parent[p]) {
                            back.push_back(label[p]);
                        }
                        std::reverse(back.begin(), back.end());
                        out.trace = back;
                    }
                }
                if (n.r.violated) {
                    continue; // what follows a violation is not explored
                }
                normalise(cfg, n.next);
                const std::string k = key_of(n.next);
                if (index.find(k) == index.end()) {
                    index.emplace(k, static_cast<std::uint32_t>(seen.size()));
                    seen.push_back(n.next);
                    parent.push_back(static_cast<std::uint32_t>(at));
                    label.push_back(n.label);
                }
            }
            if (seen.size() > 60000000u) {
                std::printf("more than 60,000,000 states: stopped\n");
                std::exit(4);
            }
        }
        out.states = seen.size();
        return out;
    }

    const char* name_of(stage_kind k) {
        return k == stage_kind::step ? "steps" : "fades";
    }

    const char* name_of(form_kind f) {
        switch (f) {
            case form_kind::form0: return "take, run, release if settled";
            case form_kind::form3: return "take, release if settled, run";
            case form_kind::mistake1: return "take, release, run";
            default: return "settled?, take, release if so, run";
        }
    }

    int g_fail = 0;

    void expect(bool ok, const char* what) {
        std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
        if (!ok) {
            ++g_fail;
        }
    }

    row print_row(const config& cfg, bool trace) {
        g_largest_distance = 0;
        const row r        = explore(cfg, trace);
        std::printf("  %d slots, stage %s, first table %-9s, %-36s%s%s%s: %9zu states %10zu steps; %s; mailbox slots %s; "
                    "cannot post after the audio side has settled and released: %zu states; posts alone %d; "
                    "largest distance between live generations %d\n",
                    cfg.slots, name_of(cfg.stage), cfg.first_elsewhere ? "elsewhere" : "slot 0", name_of(cfg.form),
                    cfg.stage_reset ? ", stage reset mid-fade" : "",
                    cfg.exchange_reset == 1 ? ", exchange reset any time between calls"
                                            : cfg.exchange_reset == 2 ? ", exchange reset between calls while settled" : "",
                    cfg.mutant == 1 ? ", MUTANT >=" : cfg.skip_take && cfg.slotless ? ", takes left out at will, designs of no slot posted"
                                                      : cfg.skip_take ? ", takes left out at will" : cfg.slotless ? ", designs of no slot posted" : "",
                    r.states, r.steps,
                    r.violated ? ("VIOLATED: " + r.what).c_str() : "no read of a table written since its post, none overlapping a write",
                    r.permutation_broken ? "NOT a permutation" : "a permutation always", r.cannot_post, r.alone, g_largest_distance);
        if (r.violated && trace) {
            std::printf("      the shortest schedule, %zu steps:\n", r.trace.size());
            for (const std::string& l : r.trace) {
                std::printf("        %s\n", l.c_str());
            }
        }
        std::fflush(stdout);
        return r;
    }

} // namespace

int main(int argc, char** argv) {
    const int most_slots = argc > 1 ? std::atoi(argv[1]) : 3;
    std::printf("Section 1: the rule as stated, the helper as written, the mailbox's own steps\n");
    bool all_sound     = true;
    bool all_live      = true;
    bool alone_as_said = true;
    for (int slots = 2; slots <= most_slots; ++slots) {
        for (const bool elsewhere : {false, true}) {
            for (const stage_kind st : {stage_kind::step, stage_kind::fade}) {
                for (const form_kind f : {form_kind::form0, form_kind::form3}) {
                    for (const bool sr : {false, true}) {
                        if (sr && st == stage_kind::step) {
                            continue;
                        }
                        const row r   = print_row(config{slots, st, f, elsewhere, sr, 0, 0}, true);
                        all_sound     = all_sound && !r.violated && !r.permutation_broken;
                        all_live      = all_live && r.cannot_post == 0;
                        alone_as_said = alone_as_said && r.alone == (elsewhere ? slots : slots - 1);
                    }
                }
                if (st == stage_kind::step) {
                    // A stage that steps may release straight after the take.
                    const row r = print_row(config{slots, st, form_kind::mistake1, elsewhere, false, 0, 0}, true);
                    all_sound   = all_sound && !r.violated && !r.permutation_broken;
                    all_live    = all_live && r.cannot_post == 0;
                }
            }
        }
    }
    expect(all_sound, "1: no schedule reads a table written since its design was posted, or while it is written; the mailboxes' slots stay a permutation");
    expect(all_live, "1: in every reachable state, once the audio side has taken, settled and released, the control side has a slot");
    expect(alone_as_said, "1: alone, the control side posts N - 1 designs with the first table in a slot and N with it in none");

    std::printf("\nSection 2: the model sees the breaks\n");
    {
        const row a = print_row(config{2, stage_kind::step, form_kind::form0, false, false, 0, 1}, true);
        expect(a.violated, "2: a slot free once its own generation is released (>=) is caught");
        const row b = print_row(config{2, stage_kind::fade, form_kind::mistake1, false, false, 0, 0}, true);
        expect(b.violated, "2: a fading stage that releases straight after the take is caught");
        const row c = print_row(config{2, stage_kind::fade, form_kind::mistake2, false, false, 0, 0}, true);
        expect(c.violated, "2: settled asked before the take and believed after it is caught");
        const row d = print_row(config{3, stage_kind::fade, form_kind::mistake2, false, false, 0, 0}, true);
        expect(d.violated, "2: the same with 3 slots is caught");
    }

    std::printf("\nSection 3: exchange.reset() with first_is(the stage's design's slot), neither side inside a call\n");
    {
        bool settled_sound = true;
        bool any_time_hit  = false;
        for (int slots = 2; slots <= std::min(most_slots, 3); ++slots) {
            const row s1 = print_row(config{slots, stage_kind::step, form_kind::form0, false, false, 1, 0}, true);
            settled_sound = settled_sound && !s1.violated && s1.cannot_post == 0;
            const row f2 = print_row(config{slots, stage_kind::fade, form_kind::form0, false, false, 2, 0}, true);
            settled_sound = settled_sound && !f2.violated && f2.cannot_post == 0;
            const row f1 = print_row(config{slots, stage_kind::fade, form_kind::form0, false, false, 1, 0}, true);
            any_time_hit  = any_time_hit || f1.violated;
        }
        expect(settled_sound, "3: reset with a stage that steps, or one that fades and has settled, is sound and leaves the control side able to post");
        expect(any_time_hit, "3: reset while a stage is mid-fade, the helper told the new design's slot alone, reads the old table written again (a FINDING)");
    }
    std::printf("\nSection 4: the take left out of any callback (a gate of any kind); designs that view no slot posted beside the slots'\n");
    {
        bool sound = true;
        bool live  = true;
        for (int slots = 2; slots <= std::min(most_slots, 3); ++slots) {
            for (const stage_kind st : {stage_kind::step, stage_kind::fade}) {
                for (const form_kind f : {form_kind::form0, form_kind::form3}) {
                    for (int option = 0; option < 3; ++option) {
                        if (slots > 2 && option != 0) {
                            continue; // designs of no slot with 3 slots: not explored (the states pass this program's limit)
                        }
                        config cfg{slots, st, f, false, st == stage_kind::fade, 0, 0};
                        cfg.skip_take = option != 1;
                        cfg.slotless  = option != 0;
                        const row r   = print_row(cfg, true);
                        sound         = sound && !r.violated && !r.permutation_broken;
                        live          = live && r.cannot_post == 0;
                    }
                }
            }
        }
        expect(sound, "4: no schedule reads a table written since its design was posted, or while it is written");
        expect(live, "4: once the audio side has taken, settled and released, the control side has a slot");
    }
    std::printf("\n%d FAIL\n", g_fail);
    return g_fail;
}
