// compose: the fixed-point multitap composed from the library's own pieces, and compared with its
// shipping stages. Throwaway evidence for docs/design/taps.md section 5 (H17), beside the model.
//
// Copyright 2026 Timothy Place
//
//   compose run FILE [--dump NAME | --trace NAME]   the shared scenarios: "<name> <digest>" a line
//   compose run FILE --states                       "<name> <digest>" of every tap's state and read
//                                                   on every frame, which --trace prints
//   compose stages                                  a tap against delay_line and feedback_delay, and
//                                                   the two orders against each other
//   compose sizes                                   a tap's state and a design, in bytes
//   compose search RANGE STEP [RUNS]                the seeded search of the read point's word
//   compose worst RANGE STEP [DEPTH] [WIDTH]        an adversary's search of the same: a new design
//                                                   on any frame, the worst kept (a beam)
//   compose replay FILE STEP [--through]            the model's search, case by case (model.py cases
//                                                   writes FILE, model.py replay prints the same lines)
//   compose feedback FILE [NAME]                    each one-tap scenario beside the library's own
//                                                   feedback_delay: the read point's state every frame
//
// The kernel is kernel.h, the two steps held_step.h. Nothing here changes the library: it links
// build-merge/libcatenae.a for the glide's designer and feedback_delay's, and defines the check
// handler the library declares. build.sh builds it three ways and says why.

#include <sys/mman.h>

#include <algorithm>
#include <cinttypes>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <limits>
#include <random>
#include <sstream>
#include <string>
#include <tuple>
#include <type_traits>
#include <utility>
#include <vector>

#include "catenae/dc_blocker.h"
#include "catenae/delay_line.h"
#include "catenae/feedback_delay.h"
#include "catenae/multitap.h"
#include "kernel.h"

CATENAE_BEGIN_NAMESPACE

void check_failed(check code) noexcept {
    std::fprintf(stderr, "compose: check %u failed\n", static_cast<unsigned>(code));
    std::abort();
}

CATENAE_END_NAMESPACE

namespace {

namespace cat = catenae;
using cat::delay_read;

[[noreturn]] void die(const std::string& why) {
    std::fprintf(stderr, "compose: %s\n", why.c_str());
    std::exit(2);
}

// ---- Formats, reads and steps as types -------------------------------------------------------

template <typename S>
struct tag {
    using type = S;
};

template <delay_read R>
struct rtag {
    static constexpr delay_read value = R;
};

template <typename S>
struct format;

template <>
struct format<cat::q15> {
    static constexpr const char* name = "q15";
    static std::int16_t          sample(std::uint32_t state) {
        return static_cast<std::int16_t>(static_cast<std::uint16_t>(state >> 16u));
    }
};

template <>
struct format<cat::q31> {
    static constexpr const char* name = "q31";
    static std::int32_t          sample(std::uint32_t state) {
        return static_cast<std::int32_t>(state);
    }
};

template <>
struct format<cat::q4_27> {
    static constexpr const char* name = "q4_27";
    static std::int32_t          sample(std::uint32_t state) {
        return static_cast<std::int32_t>(state);
    }
};

const char* read_name(delay_read r) {
    return r == delay_read::truncated ? "truncated" : r == delay_read::linear ? "linear" : "hermite";
}

template <typename S, typename F>
void each_read(F&& f) {
    f(tag<S>{}, rtag<delay_read::truncated>{});
    f(tag<S>{}, rtag<delay_read::linear>{});
    f(tag<S>{}, rtag<delay_read::hermite>{});
}

template <typename F>
void each_combination(F&& f) {
    each_read<cat::q15>(f);
    each_read<cat::q31>(f);
    each_read<cat::q4_27>(f);
}

// ---- Storage for a line -------------------------------------------------------------------------

/// Zeroed pages from the system, not touched until written: a line at the multitap's longest time
/// is 2^31 frames, 8 GB of int32, of which a run writes a few thousand frames and reads zeros.
template <typename V>
struct pages {
    V*          data  = nullptr;
    std::size_t count = 0;

    explicit pages(std::size_t n)
    : count(n) {
        void* p = mmap(nullptr, n * sizeof(V), PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
        if (p == MAP_FAILED) {
            die("no memory for a line of " + std::to_string(n) + " frames");
        }
        data = static_cast<V*>(p);
    }

    pages(const pages&)            = delete;
    pages& operator=(const pages&) = delete;

    ~pages() {
        munmap(data, count * sizeof(V));
    }
};

/// A line over `mem`: bound by the line's own bind where that is affordable, and past 2^24 frames
/// its three public members set over pages the system has already zeroed, which is what bind makes.
template <typename S, typename V>
cat::line<S, 1> line_over(pages<V>& mem, std::uint32_t frames) {
    cat::line<S, 1> ln{};
    if (frames <= (std::uint32_t{1} << 24u)) {
        ln.bind(cat::span<V>(mem.data, mem.count), frames);
    }
    else {
        ln.values = mem.data;
        ln.length = frames;
        ln.write  = 0u;
    }
    return ln;
}

// ---- The shared scenario format -----------------------------------------------------------------

struct scenario {
    struct call {
        std::size_t                n     = 0;
        std::uint32_t              glide = 0;
        std::vector<std::uint32_t> whole;
        std::vector<std::uint32_t> fraction;
    };

    std::string       name, format, read, step, order;
    std::size_t       taps    = 0;
    std::size_t       chunk   = 0;
    std::uint32_t     longest = 0;
    std::uint32_t     seed    = 0;
    std::vector<call> calls;
    int               line = 0;
};

std::uint64_t number(const std::string& token, int line) {
    if (token.empty() || token.find_first_not_of("0123456789") != std::string::npos) {
        die("line " + std::to_string(line) + ": '" + token + "' is not a decimal number");
    }
    return std::strtoull(token.c_str(), nullptr, 10);
}

std::vector<scenario> read_scenarios(const std::string& path) {
    std::ifstream in(path);
    if (!in) {
        die("cannot read " + path);
    }
    std::vector<scenario> all;
    scenario              now;
    bool                  open = false;
    std::string           text;
    int                   line = 0;
    while (std::getline(in, text)) {
        ++line;
        std::istringstream       words(text);
        std::vector<std::string> t;
        for (std::string w; words >> w;) {
            t.push_back(w);
        }
        if (t.empty() || t[0][0] == '#') {
            continue;
        }
        const std::string& key = t[0];
        if (key == "scenario") {
            if (open || t.size() != 2) {
                die("line " + std::to_string(line) + ": a scenario opens with 'scenario <name>' after the last 'end'");
            }
            now      = scenario{};
            now.name = t[1];
            now.line = line;
            open     = true;
            continue;
        }
        if (!open) {
            die("line " + std::to_string(line) + ": '" + key + "' outside a scenario");
        }
        if (key == "end") {
            all.push_back(now);
            open = false;
        }
        else if (key == "call") {
            if (t.size() != 3 + (2 * now.taps) || now.taps == 0) {
                die("line " + std::to_string(line) + ": a call is 'call <n> <glide> <whole> <fraction>' for each tap");
            }
            scenario::call c;
            c.n     = number(t[1], line);
            c.glide = static_cast<std::uint32_t>(number(t[2], line));
            for (std::size_t k = 0; k < now.taps; ++k) {
                c.whole.push_back(static_cast<std::uint32_t>(number(t[3 + (2 * k)], line)));
                c.fraction.push_back(static_cast<std::uint32_t>(number(t[4 + (2 * k)], line)));
            }
            now.calls.push_back(c);
        }
        else if (t.size() != 2) {
            die("line " + std::to_string(line) + ": '" + key + "' takes one value");
        }
        else if (key == "format") {
            now.format = t[1];
        }
        else if (key == "read") {
            now.read = t[1];
        }
        else if (key == "step") {
            now.step = t[1];
        }
        else if (key == "order") {
            now.order = t[1];
        }
        else if (key == "taps") {
            now.taps = number(t[1], line);
        }
        else if (key == "chunk") {
            now.chunk = number(t[1], line);
        }
        else if (key == "longest") {
            now.longest = static_cast<std::uint32_t>(number(t[1], line));
        }
        else if (key == "input") {
            now.seed = static_cast<std::uint32_t>(number(t[1], line));
        }
        else {
            die("line " + std::to_string(line) + ": no directive '" + key + "'");
        }
    }
    if (open) {
        die("the last scenario has no 'end'");
    }
    return all;
}

struct fnv {
    std::uint64_t h = 0xcbf29ce484222325u;

    void add(std::int32_t v) {
        const auto u = static_cast<std::uint32_t>(v);
        for (unsigned k = 0; k < 4u; ++k) {
            h ^= (u >> (8u * k)) & 0xFFu;
            h *= 0x100000001b3u;
        }
    }

    void add64(std::int64_t v) {
        const auto u = static_cast<std::uint64_t>(v);
        for (unsigned k = 0; k < 8u; ++k) {
            h ^= (u >> (8u * k)) & 0xFFu;
            h *= 0x100000001b3u;
        }
    }
};

enum class show { digest, dump, trace, states };

/// What a traced run keeps of each tap on each frame.
struct trace_sink final : mtf::sink {
    struct row {
        std::int64_t  position, speed;
        std::uint32_t gliding, frames, fraction;
        std::int32_t  sigma;
    };

    std::size_t      taps;
    std::vector<row> rows;

    explicit trace_sink(std::size_t t)
    : taps(t) {}

    row& at(std::size_t frame, std::size_t tap) {
        if (rows.size() < (frame + 1u) * taps) {
            rows.resize((frame + 1u) * taps);
        }
        return rows[(frame * taps) + tap];
    }

    void read(std::size_t frame, std::size_t tap, std::uint32_t frames, std::uint32_t fraction) override {
        row& r     = at(frame, tap);
        r.frames   = frames;
        r.fraction = fraction;
    }

    void after(std::size_t frame, std::size_t tap, std::int64_t position, std::int64_t speed, std::uint32_t gliding,
               std::int32_t sigma) override {
        row& r     = at(frame, tap);
        r.position = position;
        r.speed    = speed;
        r.gliding  = gliding;
        r.sigma    = sigma;
    }
};

template <typename S, delay_read Read, typename Step>
void run_scenario(const scenario& sc, show what) {
    using K          = mtf::kernel<S, 1, Read, Step>;
    using value_type = cat::storage_t<S>;
    const std::size_t   taps   = sc.taps;
    const std::size_t   chunk  = sc.chunk;
    const bool          by_tap = sc.order == "chunks";
    const std::uint32_t frames = cat::line_frames_for<Read>(sc.longest + static_cast<std::uint32_t>(chunk - 1u));
    pages<value_type>   mem(frames);
    cat::line<S, 1>     ln = line_over<S>(mem, frames);
    const std::uint32_t top = K::most(ln, chunk);

    std::vector<typename K::tap_type>  state(taps);
    std::vector<typename K::time_type> times(taps);
    const auto take = [&](const scenario::call& c) {
        for (std::size_t t = 0; t < taps; ++t) {
            times[t].frames   = c.whole[t];
            times[t].fraction = Read == delay_read::truncated ? 0u : c.fraction[t]; // the designer drops it
            if (c.whole[t] < K::k_least || c.whole[t] > sc.longest || (c.whole[t] == sc.longest && times[t].fraction != 0u)) {
                std::fprintf(stderr, "compose: %s: tap %zu's time %u and %u is one the designer refuses; it is held\n",
                             sc.name.c_str(), t, c.whole[t], c.fraction[t]);
            }
        }
    };
    take(sc.calls.front());
    K::rest(state.data(), taps, times.data(), top);

    trace_sink sink(taps);
    mtf::g_sink = what == show::trace || what == show::states ? &sink : nullptr;
    mtf::g_base = 0;

    fnv                     digest;
    std::uint32_t           lcg     = sc.seed;
    std::uint32_t           gliding = 0;
    std::size_t             total   = 0;
    std::vector<value_type> in;
    std::vector<value_type> out;
    for (const scenario::call& c : sc.calls) {
        take(c);
        in.resize(c.n);
        out.resize(c.n * taps);
        for (std::size_t i = 0; i < c.n; ++i) {
            lcg   = (lcg * 1664525u) + 1013904223u;
            in[i] = format<S>::sample(lcg);
        }
        K::run(ln, state.data(), taps, gliding, times.data(), c.glide, cat::detail::glide_for<S>(c.glide), chunk, by_tap,
               in.data(), out.data(), c.n);
        for (std::size_t f = 0; f < c.n; ++f) {
            for (std::size_t t = 0; t < taps; ++t) {
                digest.add(std::int32_t{out[(f * taps) + t]});
                if (what == show::dump) {
                    std::printf(t == 0 ? "%" PRId32 : " %" PRId32, std::int32_t{out[(f * taps) + t]});
                }
            }
            if (what == show::dump) {
                std::printf("\n");
            }
        }
        total += c.n;
    }
    mtf::g_sink = nullptr;
    if (what == show::digest) {
        std::printf("%s %016" PRIx64 "\n", sc.name.c_str(), digest.h);
    }
    if (what == show::states) {
        // The same rows as --trace, as one FNV-1a 64: the point and the speed 8 bytes each, low first,
        // then the flag, sigma, and the read's frames and fraction, 4 bytes each.
        fnv states;
        for (std::size_t f = 0; f < total; ++f) {
            for (std::size_t t = 0; t < taps; ++t) {
                const trace_sink::row& r = sink.at(f, t);
                states.add64(r.position);
                states.add64(r.speed);
                states.add(static_cast<std::int32_t>(r.gliding));
                states.add(r.sigma);
                states.add(static_cast<std::int32_t>(r.frames));
                states.add(static_cast<std::int32_t>(r.fraction));
            }
        }
        std::printf("%s %016" PRIx64 "\n", sc.name.c_str(), states.h);
    }
    if (what == show::trace) {
        // frame, tap, then the tap after the frame: its point, its speed, whether it glides, its
        // sigma, and the read the frame took, held to the line.
        for (std::size_t f = 0; f < total; ++f) {
            for (std::size_t t = 0; t < taps; ++t) {
                const trace_sink::row& r = sink.at(f, t);
                std::printf("%zu %zu %" PRId64 " %" PRId64 " %u %d %u %u\n", f, t, r.position, r.speed, r.gliding, r.sigma,
                            r.frames, r.fraction);
            }
        }
    }
}

template <typename S, typename Step>
void run_scenario_read(const scenario& sc, show what) {
    if (sc.read == "truncated") {
        run_scenario<S, delay_read::truncated, Step>(sc, what);
    }
    else if (sc.read == "linear") {
        run_scenario<S, delay_read::linear, Step>(sc, what);
    }
    else if (sc.read == "hermite") {
        run_scenario<S, delay_read::hermite, Step>(sc, what);
    }
    else {
        die(sc.name + ": no read '" + sc.read + "'");
    }
}

template <typename Step>
void run_scenario_format(const scenario& sc, show what) {
    if (sc.format == "q15") {
        run_scenario_read<cat::q15, Step>(sc, what);
    }
    else if (sc.format == "q31") {
        run_scenario_read<cat::q31, Step>(sc, what);
    }
    else if (sc.format == "q4_27") {
        run_scenario_read<cat::q4_27, Step>(sc, what);
    }
    else {
        die(sc.name + ": no format '" + sc.format + "'");
    }
}

int command_run(int argc, char** argv) {
    if (argc < 3) {
        die("run FILE [--dump NAME | --trace NAME | --states]");
    }
    show        what = show::digest;
    std::string only;
    if (argc == 4 && std::string(argv[3]) == "--states") {
        what = show::states;
    }
    else if (argc == 5 && std::string(argv[3]) == "--dump") {
        what = show::dump;
        only = argv[4];
    }
    else if (argc == 5 && std::string(argv[3]) == "--trace") {
        what = show::trace;
        only = argv[4];
    }
    else if (argc != 3) {
        die("run FILE [--dump NAME | --trace NAME | --states]");
    }
    bool found = false;
    for (const scenario& sc : read_scenarios(argv[2])) {
        if (!only.empty() && sc.name != only) {
            continue;
        }
        found = true;
        if (sc.calls.empty() || sc.taps == 0 || sc.chunk == 0 || sc.chunk > 65536) {
            die(sc.name + ": a scenario has taps, a chunk of 1 to 65536 and at least one call");
        }
        if (sc.order != "frames" && sc.order != "chunks") {
            die(sc.name + ": no order '" + sc.order + "'");
        }
        if (sc.step == "library") {
            run_scenario_format<mtf::library_step>(sc, what);
        }
        else if (sc.step == "held") {
            run_scenario_format<mtf::held_step>(sc, what);
        }
        else {
            die(sc.name + ": no step '" + sc.step + "'");
        }
    }
    if (!only.empty() && !found) {
        die("no scenario '" + only + "'");
    }
    return 0;
}

// ---- compose stages: a tap against the library's stages ---------------------------------------

using rng = std::mt19937_64;

std::uint32_t below(rng& r, std::uint64_t n) {
    return static_cast<std::uint32_t>(r() % n);
}

/// Input that reaches both rails: an eighth of it each full scale, the rest any word; every 16th
/// case is full scale alone, of either sign, which drives a Hermite read's sum past the word.
template <typename S>
std::vector<cat::storage_t<S>> signal(rng& r, std::size_t n, bool rails) {
    using V = cat::storage_t<S>;
    std::vector<V> x(n);
    for (V& v : x) {
        const std::uint32_t k = below(r, rails ? 2u : 8u);
        if (k == 0u) {
            v = std::numeric_limits<V>::max();
        }
        else if (k == 1u) {
            v = std::numeric_limits<V>::min();
        }
        else {
            v = static_cast<V>(static_cast<std::make_unsigned_t<V>>(r()));
        }
    }
    return x;
}

std::vector<std::size_t> pieces(rng& r, std::size_t n, std::size_t most) {
    std::vector<std::size_t> p;
    while (n != 0u) {
        const std::size_t k = std::min<std::size_t>(n, 1u + below(r, most));
        p.push_back(k);
        n -= k;
    }
    return p;
}

struct rest_counts {
    std::uint64_t cases = 0, taps = 0, values = 0, live = 0, differ = 0, control = 0, control_differ = 0;
    std::uint64_t at_least = 0, at_longest = 0, edge_fraction = 0, on_a_rail = 0, full_scale_in = 0;
    std::uint32_t least_time = 0xFFFFFFFFu, longest_time = 0, longest_line = 0;
};

/// A tap at rest against catenae::delay_line made from the same time, in both orders.
template <typename S, delay_read Read>
rest_counts rest_against_delay_line(std::uint64_t seed, std::size_t cases) {
    using K          = mtf::kernel<S, 1, Read, mtf::library_step>; // at rest no step is taken
    using V          = cat::storage_t<S>;
    using delay_type = cat::delay_line<S, 1, Read>;
    constexpr std::uint32_t least = cat::line_least_frames<Read>(0);
    rng                     r(seed);
    rest_counts             n;
    for (std::size_t k = 0; k < cases; ++k) {
        const std::uint32_t kind    = below(r, 10);
        const std::uint32_t longest = kind < 6u ? 1u + below(r, 64) : kind < 9u ? 65u + below(r, 4936) : 5001u + below(r, 55000);
        const std::size_t   taps    = 1u + below(r, 4);
        static constexpr std::size_t chunks[4] = {1, 2, 7, 64};
        const std::uint32_t pick  = below(r, 5);
        const std::size_t   chunk = pick < 4u ? chunks[pick] : 1u + below(r, 100);
        std::vector<typename K::time_type> times(taps);
        for (auto& t : times) {
            const std::uint32_t where = below(r, 8);
            t.frames = where == 0u   ? least
                       : where == 1u ? std::min(least + 1u, longest)
                       : where == 2u ? longest
                       : where == 3u ? std::max(longest - 1u, least)
                                     : least + below(r, std::uint64_t{longest} - least + 1u);
            const std::uint32_t f = below(r, 8);
            t.fraction = f == 0u ? 0u : f == 1u ? 1u : f == 2u ? 0x80000000u : f == 3u ? 0xFFFFFFFFu : static_cast<std::uint32_t>(r());
            if (Read == delay_read::truncated || t.frames == longest) {
                t.fraction = 0u; // a truncated read has none, and the multitap drops one at its longest time
            }
            n.at_least += t.frames == least ? 1u : 0u;
            n.at_longest += t.frames == longest ? 1u : 0u;
            n.edge_fraction += (t.fraction == 1u || t.fraction == 0x80000000u || t.fraction == 0xFFFFFFFFu) ? 1u : 0u;
            n.least_time   = std::min(n.least_time, t.frames);
            n.longest_time = std::max(n.longest_time, t.frames);
        }
        const std::size_t    frames = longest + chunk + 1000u + below(r, 2000); // at least 1,000 frames past every time
        const std::vector<V> x      = signal<S>(r, frames, (k % 16u) == 0u);
        const auto           parts  = pieces(r, frames, 200);
        for (const V v : x) {
            n.full_scale_in += (v == std::numeric_limits<V>::max() || v == std::numeric_limits<V>::min()) ? 1u : 0u;
        }

        // The library's delay lines, one a tap.
        std::vector<std::vector<V>> want(taps, std::vector<V>(frames));
        for (std::size_t t = 0; t < taps; ++t) {
            const auto made = delay_type::from_spec(cat::delay_line_spec<S>{times[t].frames, times[t].fraction, longest, 0u});
            if (!made.has_value()) {
                die("delay_line refused a time the sketch takes");
            }
            const delay_type            stage = *made;
            std::vector<V>              backing(stage.backing_size());
            typename delay_type::state  st{};
            cat::no_workspace           ws{};
            stage.reset(st, cat::span<V>(backing));
            std::size_t at = 0;
            for (const std::size_t p : parts) {
                stage.run(st, ws, cat::span<const V>(x.data() + at, p), cat::span<V>(want[t].data() + at, p));
                at += p;
            }
        }

        // The sketch, frame by frame and tap by tap.
        for (const bool by_tap : {false, true}) {
            const std::uint32_t line_frames = cat::line_frames_for<Read>(longest + static_cast<std::uint32_t>(chunk - 1u));
            std::vector<V>      backing(line_frames);
            cat::line<S, 1>     ln{};
            ln.bind(cat::span<V>(backing), line_frames);
            std::vector<typename K::tap_type> state(taps);
            K::rest(state.data(), taps, times.data(), K::most(ln, chunk));
            std::vector<V> got(frames * taps);
            std::uint32_t  gliding = 0;
            std::size_t    at      = 0;
            for (const std::size_t p : parts) {
                K::run(ln, state.data(), taps, gliding, times.data(), 0u, cat::detail::glide_for<S>(0u), chunk, by_tap,
                       x.data() + at, got.data() + (at * taps), p);
                at += p;
            }
            for (std::size_t f = 0; f < frames; ++f) {
                for (std::size_t t = 0; t < taps; ++t) {
                    const V y = got[(f * taps) + t];
                    n.values += 1u;
                    n.live += f >= times[t].frames ? 1u : 0u;
                    n.differ += y != want[t][f] ? 1u : 0u;
                    n.on_a_rail += (y == std::numeric_limits<V>::max() || y == std::numeric_limits<V>::min()) ? 1u : 0u;
                }
            }
            n.longest_line = std::max(n.longest_line, line_frames);
        }

        // The control, every eighth case: each tap a frame off its delay line's time, which the
        // comparison must see.
        if ((k % 8u) == 0u) {
            std::vector<typename K::time_type> off = times;
            for (auto& t : off) {
                t.frames = t.frames < longest ? t.frames + 1u : t.frames - 1u;
            }
            const std::uint32_t line_frames = cat::line_frames_for<Read>(longest + static_cast<std::uint32_t>(chunk - 1u));
            std::vector<V>      backing(line_frames);
            cat::line<S, 1>     ln{};
            ln.bind(cat::span<V>(backing), line_frames);
            std::vector<typename K::tap_type> state(taps);
            K::rest(state.data(), taps, off.data(), K::most(ln, chunk));
            std::vector<V> got(frames * taps);
            std::uint32_t  gliding = 0;
            K::run(ln, state.data(), taps, gliding, off.data(), 0u, cat::detail::glide_for<S>(0u), chunk, true, x.data(), got.data(),
                   frames);
            for (std::size_t f = 0; f < frames; ++f) {
                for (std::size_t t = 0; t < taps; ++t) {
                    if (f > times[t].frames) { // past both times, where neither reads the reset's zeros
                        n.control += 1u;
                        n.control_differ += got[(f * taps) + t] != want[t][f] ? 1u : 0u;
                    }
                }
            }
        }
        n.cases += 1u;
        n.taps += taps;
    }
    return n;
}

/// The sketch in the stage's shape: eight taps of one line against eight delay lines, the design
/// made by the sketch's designer, at a chunk of 64 and of 7, in both orders.
template <typename S, delay_read Read, std::size_t Chunk>
std::uint64_t eight_taps_against_delay_lines(std::uint64_t seed, std::uint64_t& values) {
    using V          = cat::storage_t<S>;
    using stage_type = mtf::fixed_multitap<S, 1, 8, Read, Chunk, mtf::library_step>;
    using delay_type = cat::delay_line<S, 1, Read>;
    constexpr std::size_t   frames  = 30000;
    constexpr std::uint32_t longest = 9600;
    rng                     r(seed);
    cat::multitap_spec<S, 8> spec{};
    spec.longest_frames = longest;
    for (std::size_t t = 0; t < 8u; ++t) {
        spec.taps[t].frames   = t == 0u ? cat::line_least_frames<Read>(0) : t == 7u ? longest : 1u + below(r, longest - 1u);
        spec.taps[t].fraction = (Read == delay_read::truncated || t == 7u) ? 0u : static_cast<std::uint32_t>(r());
    }
    const auto design = stage_type::design_type::from_spec(spec);
    if (!design.has_value()) {
        die("the sketch's designer refused its own spec");
    }
    const std::vector<V> x     = signal<S>(r, frames, false);
    const auto           parts = pieces(r, frames, 300);
    std::uint64_t        differ = 0;
    for (const bool by_tap : {false, true}) {
        const stage_type           stage(*design, by_tap);
        std::vector<V>             backing(stage.backing_size());
        typename stage_type::state st{};
        stage.reset(st, cat::span<V>(backing));
        std::vector<V> got(frames * 8u);
        std::size_t    at = 0;
        for (const std::size_t p : parts) {
            stage.run(st, cat::span<const V>(x.data() + at, p), cat::span<V>(got.data() + (at * 8u), p * 8u));
            at += p;
        }
        for (std::size_t t = 0; t < 8u; ++t) {
            const auto made = delay_type::from_spec(
                cat::delay_line_spec<S>{design->spec().taps[t].frames, design->spec().taps[t].fraction, longest, 0u});
            const delay_type           line_stage = *made;
            std::vector<V>             its(line_stage.backing_size());
            typename delay_type::state ls{};
            cat::no_workspace          ws{};
            line_stage.reset(ls, cat::span<V>(its));
            std::vector<V> want(frames);
            line_stage.run(ls, ws, cat::span<const V>(x), cat::span<V>(want));
            for (std::size_t f = 0; f < frames; ++f) {
                values += 1u;
                differ += got[(f * 8u) + t] != want[f] ? 1u : 0u;
            }
        }
    }
    return differ;
}

/// A glide's length by its sigma: under 0, 0, above 0, or a jump.
std::uint32_t glide_length(rng& r) {
    const std::uint32_t kind = below(r, 8);
    if (kind == 0u) {
        return 0u;
    }
    if (kind <= 2u) {
        return 1u + below(r, 15); // sigma -4 to -1
    }
    if (kind == 3u) {
        return 16u + below(r, 16); // sigma 0
    }
    const std::uint32_t top = 5u + below(r, 20); // sigma 1 to 20
    return top == 24u ? (std::uint32_t{1} << 24u) : (std::uint32_t{1} << top) + below(r, std::uint64_t{1} << top);
}

struct segment {
    std::uint32_t frames, fraction, glide;
    std::size_t   n;
};

struct glide_case {
    std::uint32_t        longest;
    std::uint32_t        frames, fraction;
    std::vector<segment> segments;
};

/// A case both stages' designers accept: every time at or above `least`, the feedback delay's, and
/// every design's time a new one, so that the feedback delay's one glide is the tap's.
template <delay_read Read>
glide_case make_glide_case(rng& r, std::uint32_t least, std::size_t index) {
    glide_case c{};
    const std::uint32_t size = below(r, 3);
    c.longest = (index % 20u) == 0u ? 8388607u // the feedback delay's longest in fixed point
                : size == 0u        ? 300u + below(r, 700)
                : size == 1u        ? 5000u + below(r, 20000)
                                    : 100000u + below(r, 400000);
    const auto time = [&](std::uint32_t& frames, std::uint32_t& fraction) {
        const std::uint32_t where = below(r, 4);
        frames   = where == 0u   ? least + below(r, 16)
                   : where == 1u ? c.longest - below(r, 16)
                                 : least + below(r, std::uint64_t{c.longest} - least + 1u);
        fraction = (Read == delay_read::truncated || frames == c.longest) ? 0u : below(r, 4) == 0u ? 0u : static_cast<std::uint32_t>(r());
    };
    time(c.frames, c.fraction);
    std::uint32_t       frames   = c.frames;
    std::uint32_t       fraction = c.fraction;
    const std::uint32_t count    = 3u + below(r, 4);
    for (std::uint32_t k = 0; k < count; ++k) {
        segment s{};
        time(s.frames, s.fraction);
        if (s.frames == frames && s.fraction == fraction) {
            s.frames   = s.frames == c.longest ? c.longest - 1u : s.frames + 1u;
            s.fraction = s.frames == c.longest ? 0u : s.fraction;
        }
        s.glide  = glide_length(r);
        s.n      = k + 1u == count ? 3000u : below(r, 4) == 0u ? 1u + below(r, 8) : 1u + below(r, 2000);
        frames   = s.frames;
        fraction = s.fraction;
        c.segments.push_back(s);
    }
    return c;
}

struct glide_counts {
    std::uint64_t cases = 0, frames = 0, gliding = 0;
    std::uint64_t narrower = 0, wider = 0, same = 0, jumps = 0, jumps_running = 0, from_rest = 0;
    std::uint64_t below_zero = 0, at_zero = 0, above_zero = 0;
    std::uint64_t position = 0, goal = 0, speed = 0, flag = 0;      // differences
    std::uint64_t compared = 0, live = 0, differ = 0, apart = 0, apart_differ = 0, at_top = 0, before = 0, before_differ = 0;
    std::uint64_t checked = 0; // frames or calls at which the state was compared
    std::int64_t  lowest = std::numeric_limits<std::int64_t>::max(), highest = std::numeric_limits<std::int64_t>::min();
    std::uint32_t longest = 0;
};

/// What the kernel read on each frame of a call, held to the line.
struct read_sink final : mtf::sink {
    std::vector<std::uint32_t> frames;

    void read(std::size_t frame, std::size_t, std::uint32_t at, std::uint32_t) override {
        if (frames.size() <= frame) {
            frames.resize(frame + 1u);
        }
        frames[frame] = at;
    }

    void after(std::size_t, std::size_t, std::int64_t, std::int64_t, std::uint32_t, std::int32_t) override {}
};

template <typename S, delay_read Read, std::size_t FdChunk>
auto feedback_design(std::uint32_t frames, std::uint32_t fraction, std::uint32_t longest, std::uint32_t glide) {
    using design_type = cat::feedback_delay_design<S, Read, FdChunk>;
    cat::feedback_delay_spec<S> spec{};
    spec.frames         = frames;
    spec.fraction       = fraction;
    spec.longest_frames = longest;
    spec.glide_frames   = glide;
    spec.feedback       = 0;          // no repeat: the line holds the input
    spec.mix            = 0x40000000; // all repeats: the output is the read
    spec.ramp_frames    = 0u;
    const auto made     = design_type::from_spec(spec);
    if (!made.has_value()) {
        die("feedback_delay refused a design: " + std::to_string(frames) + " frames of " + std::to_string(longest)
            + ", a glide of " + std::to_string(glide));
    }
    if (made->dry() != 0 || made->wet() != 0x40000000) {
        die("feedback_delay's output at a mix of all repeats is not its read alone");
    }
    return *made;
}

/// One gliding tap against catenae::feedback_delay at no feedback and a mix of all repeats. With
/// `per_frame` each call is one frame and the state is compared after each; else the calls are of
/// 1 to 300 frames, the kernel runs in `by_tap`'s order at `chunk`, and the state is compared
/// after each call. An output is compared where the tap's read is at or above the feedback delay's
/// least time, `FdChunk` frames and the read's after; under it the two hold at different times.
template <typename S, delay_read Read, typename Step, std::size_t FdChunk>
glide_counts glide_against_feedback(std::uint64_t seed, std::size_t cases, bool per_frame, std::size_t chunk, bool by_tap) {
    using K       = mtf::kernel<S, 1, Read, Step>;
    using V       = cat::storage_t<S>;
    using fd_type = cat::feedback_delay<S, 1, Read, cat::dc_blocker<S, 1>, FdChunk>;
    constexpr std::uint32_t fd_least = cat::detail::k_feedback_least<Read, FdChunk>;
    rng                     r(seed);
    glide_counts            n;
    read_sink               sink;
    for (std::size_t k = 0; k < cases; ++k) {
        const glide_case c = make_glide_case<Read>(r, fd_least, k);
        n.longest          = std::max(n.longest, c.longest);

        fd_type                     fd(feedback_design<S, Read, FdChunk>(c.frames, c.fraction, c.longest, 0u));
        std::vector<V>              fd_backing(fd.backing_size());
        typename fd_type::state     fd_state{};
        typename fd_type::workspace fd_ws{};
        fd.reset(fd_state, cat::span<V>(fd_backing));

        const std::uint32_t line_frames = cat::line_frames_for<Read>(c.longest + static_cast<std::uint32_t>(chunk - 1u));
        std::vector<V>      backing(line_frames);
        cat::line<S, 1>     ln{};
        ln.bind(cat::span<V>(backing), line_frames);
        typename K::tap_type  tap{};
        typename K::time_type time{c.frames, c.fraction};
        K::rest(&tap, 1, &time, K::most(ln, chunk));
        std::uint32_t glide   = 0u;
        std::uint32_t gliding = 0u;

        // Before the first design both rest at the first time and take the same frames, to the longest
        // time and 64 past it (500,064 at the feedback delay's longest), so that the reads which follow
        // are of the input and not of the reset's zeros.
        std::uint64_t written = std::min<std::uint64_t>(std::uint64_t{c.longest} + 64u, 500064u);
        {
            const std::vector<V> x = signal<S>(r, written, false);
            std::vector<V>       want(written);
            std::vector<V>       got(written);
            fd.run(fd_state, fd_ws, cat::span<const V>(x), cat::span<V>(want));
            K::run(ln, &tap, 1, gliding, &time, 0u, cat::detail::glide_for<S>(0u), chunk, by_tap, x.data(), got.data(), written);
            for (std::size_t f = 0; f < written; ++f) {
                n.before += 1u;
                n.before_differ += got[f] != want[f] ? 1u : 0u;
            }
        }

        for (const segment& s : c.segments) {
            const auto words = cat::detail::glide_for<S>(s.glide);
            if (s.glide == 0u) {
                n.jumps += 1u;
                n.jumps_running += tap.gliding;
            }
            else {
                n.below_zero += words.sigma < 0 ? 1u : 0u;
                n.at_zero += words.sigma == 0 ? 1u : 0u;
                n.above_zero += words.sigma > 0 ? 1u : 0u;
                if (tap.gliding == 0u) {
                    n.from_rest += 1u;
                }
                else {
                    n.narrower += words.sigma < tap.glide.sigma ? 1u : 0u;
                    n.wider += words.sigma > tap.glide.sigma ? 1u : 0u;
                    n.same += words.sigma == tap.glide.sigma ? 1u : 0u;
                }
            }
            fd.set_design(feedback_design<S, Read, FdChunk>(s.frames, s.fraction, c.longest, s.glide));
            time  = {s.frames, s.fraction};
            glide = s.glide;

            const std::vector<V> x = signal<S>(r, s.n, false);
            std::vector<V>       want(s.n);
            std::vector<V>       got(s.n);
            const auto           parts = per_frame ? std::vector<std::size_t>(s.n, 1u) : pieces(r, s.n, 300);
            std::size_t          at    = 0;
            for (const std::size_t p : parts) {
                fd.run(fd_state, fd_ws, cat::span<const V>(x.data() + at, p), cat::span<V>(want.data() + at, p));
                mtf::g_sink = &sink;
                mtf::g_base = 0;
                K::run(ln, &tap, 1, gliding, &time, glide, words, chunk, by_tap, x.data() + at, got.data() + at, p);
                mtf::g_sink = nullptr;
                for (std::size_t f = 0; f < p; ++f) {
                    const bool apart = sink.frames[f] < fd_least;
                    const bool off   = got[at + f] != want[at + f];
                    n.at_top += sink.frames[f] == c.longest ? 1u : 0u;
                    if (apart) {
                        n.apart += 1u;
                        n.apart_differ += off ? 1u : 0u;
                    }
                    else {
                        n.compared += 1u;
                        n.live += std::uint64_t{sink.frames[f]} + 4u <= written + f ? 1u : 0u; // every point it reads was written
                        n.differ += off ? 1u : 0u;
                    }
                }
                written += p;
                n.checked += 1u;
                n.position += tap.position != fd_state.position ? 1u : 0u;
                n.goal += tap.goal != fd_state.goal ? 1u : 0u;
                n.speed += tap.speed != fd_state.speed ? 1u : 0u;
                n.flag += tap.gliding != fd_state.gliding ? 1u : 0u;
                n.gliding += per_frame ? tap.gliding : 0u;
                n.lowest  = std::min(n.lowest, tap.position);
                n.highest = std::max(n.highest, tap.position);
                at += p;
            }
            n.frames += s.n;
        }
        n.cases += 1u;
    }
    return n;
}

struct order_counts {
    std::uint64_t cases = 0, calls = 0, frames = 0, values = 0, differ = 0, states = 0, designs = 0, kept = 0;
    std::uint64_t glides = 0, jumps = 0;
    std::int64_t  lowest = std::numeric_limits<std::int64_t>::max(), highest = std::numeric_limits<std::int64_t>::min();
};

/// The two orders against each other: 1 to 8 taps of one line, a design every call or so that gives
/// some taps a new time and leaves the others (H10), run frame by frame and tap by tap over the same
/// calls; every output value and, after every call, every tap's point, goal, speed, words and flag.
/// With `whole_word` the longest time is the multitap's, 2^31 - 1 less the read's before, and the
/// times are near its two ends, so that the point reaches the word's ends: the held step alone.
template <typename S, delay_read Read, typename Step>
order_counts orders_against_each_other(std::uint64_t seed, std::size_t cases, bool whole_word) {
    using K = mtf::kernel<S, 1, Read, Step>;
    using V = cat::storage_t<S>;
    constexpr std::uint32_t least = cat::line_least_frames<Read>(0);
    rng                     r(seed);
    order_counts            n;
    for (std::size_t k = 0; k < cases; ++k) {
        const std::size_t   taps    = 1u + below(r, 8);
        const std::uint32_t pick    = below(r, 5);
        static constexpr std::size_t chunks[4] = {1, 2, 7, 64};
        const std::size_t   chunk   = pick < 4u ? chunks[pick] : 1u + below(r, 100);
        const std::uint32_t longest = whole_word ? 0x7FFFFFFFu - cat::delay_read_before<Read>
                                                 : (below(r, 2) == 0u ? 300u + below(r, 700) : 5000u + below(r, 55000));
        const auto time = [&]() {
            typename K::time_type t{};
            const std::uint32_t   where = below(r, whole_word ? 2u : 4u);
            t.frames   = where == 0u   ? least + below(r, 4000)
                         : where == 1u ? longest - below(r, 4000)
                                       : least + below(r, std::uint64_t{longest} - least + 1u);
            t.frames   = std::min(std::max(t.frames, least), longest);
            t.fraction = (Read == delay_read::truncated || t.frames == longest) ? 0u : static_cast<std::uint32_t>(r());
            return t;
        };
        std::vector<typename K::time_type> times(taps);
        for (auto& t : times) {
            t = time();
        }
        const std::uint32_t line_frames = cat::line_frames_for<Read>(longest + static_cast<std::uint32_t>(chunk - 1u));
        pages<V>            mem_a(line_frames);
        pages<V>            mem_b(line_frames);
        cat::line<S, 1>     line_a = line_over<S>(mem_a, line_frames);
        cat::line<S, 1>     line_b = line_over<S>(mem_b, line_frames);
        std::vector<typename K::tap_type> a(taps);
        std::vector<typename K::tap_type> b(taps);
        K::rest(a.data(), taps, times.data(), K::most(line_a, chunk));
        K::rest(b.data(), taps, times.data(), K::most(line_b, chunk));
        std::uint32_t     glide = 0u;
        std::uint32_t     ga = 0u, gb = 0u;
        const std::size_t calls = 8u + below(r, 24);
        for (std::size_t c = 0; c < calls; ++c) {
            if (below(r, 3) != 0u) { // a design: some taps a new time, the others kept
                glide = glide_length(r);
                n.designs += 1u;
                n.glides += glide != 0u ? 1u : 0u;
                n.jumps += glide == 0u ? 1u : 0u;
                for (auto& t : times) {
                    if (below(r, 2) == 0u) {
                        t = time();
                    }
                    else {
                        n.kept += 1u;
                    }
                }
            }
            const std::size_t    frames = 1u + below(r, 300);
            const std::vector<V> x      = signal<S>(r, frames, false);
            std::vector<V>       ya(frames * taps);
            std::vector<V>       yb(frames * taps);
            const auto           words = cat::detail::glide_for<S>(glide);
            K::run(line_a, a.data(), taps, ga, times.data(), glide, words, chunk, false, x.data(), ya.data(), frames);
            K::run(line_b, b.data(), taps, gb, times.data(), glide, words, chunk, true, x.data(), yb.data(), frames);
            for (std::size_t i = 0; i < frames * taps; ++i) {
                n.differ += ya[i] != yb[i] ? 1u : 0u;
            }
            for (std::size_t t = 0; t < taps; ++t) {
                n.states += std::memcmp(&a[t], &b[t], sizeof(a[t])) != 0 ? 1u : 0u;
                n.lowest  = std::min(n.lowest, a[t].position);
                n.highest = std::max(n.highest, a[t].position);
            }
            n.states += (ga != gb || line_a.write != line_b.write) ? 1u : 0u;
            n.values += frames * taps;
            n.frames += frames;
            n.calls += 1u;
        }
        n.cases += 1u;
    }
    return n;
}

double in_frames(std::int64_t q) {
    return static_cast<double>(q) / 4294967296.0;
}

/// Where the multitap is not the feedback delay, by H10: a design that keeps the time.
template <typename S, delay_read Read>
void same_time_designs() {
    using K       = mtf::kernel<S, 1, Read, mtf::library_step>;
    using V       = cat::storage_t<S>;
    using fd_type = cat::feedback_delay<S, 1, Read, cat::dc_blocker<S, 1>, 1>;
    for (const std::uint32_t second : {4800u, 0u}) {
        constexpr std::uint32_t longest = 12000;
        fd_type                 fd(feedback_design<S, Read, 1>(9000u, 0u, longest, 0u));
        std::vector<V>          fd_backing(fd.backing_size());
        typename fd_type::state     fd_state{};
        typename fd_type::workspace fd_ws{};
        fd.reset(fd_state, cat::span<V>(fd_backing));
        std::vector<V>  backing(cat::line_frames_for<Read>(longest));
        cat::line<S, 1> ln{};
        ln.bind(cat::span<V>(backing), cat::line_frames_for<Read>(longest));
        typename K::tap_type  tap{};
        typename K::time_type time{9000u, 0u};
        K::rest(&tap, 1, &time, K::most(ln, 1));
        rng           r(99);
        std::uint32_t gliding = 0;
        std::uint64_t points = 0, values = 0;
        std::size_t   fd_rest = 0, tap_rest = 0;
        const auto run = [&](std::uint32_t glide, std::size_t frames, bool count) {
            fd.set_design(feedback_design<S, Read, 1>(1000u, 0u, longest, glide));
            time = {1000u, 0u};
            const std::vector<V> x = signal<S>(r, frames, false);
            for (std::size_t f = 0; f < frames; ++f) {
                V want = 0;
                V got  = 0;
                fd.run(fd_state, fd_ws, cat::span<const V>(&x[f], 1), cat::span<V>(&want, 1));
                K::run(ln, &tap, 1, gliding, &time, glide, cat::detail::glide_for<S>(glide), 1, false, &x[f], &got, 1);
                if (count) {
                    points += tap.position != fd_state.position ? 1u : 0u;
                    values += got != want ? 1u : 0u;
                    fd_rest  = (fd_rest == 0u && fd_state.gliding == 0u) ? f + 1u : fd_rest;
                    tap_rest = (tap_rest == 0u && tap.gliding == 0u) ? f + 1u : tap_rest;
                }
            }
        };
        run(480u, 72, false);
        run(second, 6000, true);
        std::printf("  %-5s %-9s 9000 to 1000 frames at a glide of 480, and 72 frames in the same time at a glide of %u: "
                    "over 6000 frames %" PRIu64 " points and %" PRIu64 " values differ; frames to rest (0: not in the "
                    "6000): the feedback delay %zu, the tap %zu\n",
                    format<S>::name, read_name(Read), second, points, values, fd_rest, tap_rest);
    }
}

int command_stages() {
    std::printf("compose stages: the sketch's tap against the library's stages, bit for bit\n\n");

    std::printf("1. A tap at rest against catenae::delay_line<S, 1, Read> made from the same time.\n"
                "   Each case: 1 to 4 taps of one line, a longest time of 1 to 60,000 frames, a chunk of 1, 2, 7, 64 or\n"
                "   1 to 100, the input in calls of 1 to 200 frames, run frame by frame and tap by tap. Times: an eighth\n"
                "   each at the least, a frame over it, the longest and a frame under it; fractions: an eighth each 0, 1,\n"
                "   2^31 and 2^32 - 1. A truncated read's fraction is 0 and so is one at the longest time, where the\n"
                "   multitap drops it and delay_line reads it. No step is taken at rest, so the step is neither.\n"
                "   Every case runs at least 1,000 frames past its longest time; 'live' counts the values past their\n"
                "   tap's time, the others reading the reset's zeros. The control: every eighth case again with each tap\n"
                "   a frame off its delay line's time, which the comparison must see ('control', the values compared\n"
                "   past both times, and 'c.differ', those that differ; a rail's neighbour is often the same rail).\n\n");
    std::printf("   %-6s %-9s %6s %6s %12s %12s %8s %9s %10s %10s %10s %11s %10s %10s %8s %8s\n", "format", "read", "cases", "taps",
                "values", "live", "differ", "at least", "at longest", "edge frac", "on a rail", "rails in", "control", "c.differ",
                "times", "line");
    std::uint64_t rest_differ = 0;
    each_combination([&](auto s, auto rd) {
        using S                 = typename decltype(s)::type;
        constexpr delay_read rr = decltype(rd)::value;
        const rest_counts n     = rest_against_delay_line<S, rr>(0x7A91u + static_cast<unsigned>(rr), 2400);
        rest_differ += n.differ;
        std::printf("   %-6s %-9s %6" PRIu64 " %6" PRIu64 " %12" PRIu64 " %12" PRIu64 " %8" PRIu64 " %9" PRIu64 " %10" PRIu64
                    " %10" PRIu64 " %10" PRIu64 " %11" PRIu64 " %10" PRIu64 " %10" PRIu64 " %u-%u %8u\n",
                    format<S>::name, read_name(rr), n.cases, n.taps, n.values, n.live, n.differ, n.at_least, n.at_longest,
                    n.edge_fraction, n.on_a_rail, n.full_scale_in, n.control, n.control_differ, n.least_time, n.longest_time,
                    n.longest_line);
    });
    std::printf("   values that differ, all rows: %" PRIu64 "\n\n", rest_differ);

    std::printf("   The sketch in the stage's shape (fixed_multitap, its design from its own designer): 8 taps over\n"
                "   30,000 frames against 8 delay lines, tap 0 at the least time and tap 7 at the longest, in both orders.\n");
    std::uint64_t eight_differ = 0;
    each_combination([&](auto s, auto rd) {
        using S                 = typename decltype(s)::type;
        constexpr delay_read rr = decltype(rd)::value;
        std::uint64_t        values = 0;
        const std::uint64_t  a      = eight_taps_against_delay_lines<S, rr, 64>(41, values);
        const std::uint64_t  b      = eight_taps_against_delay_lines<S, rr, 7>(42, values);
        eight_differ += a + b;
        std::printf("   %-6s %-9s chunk 64: %" PRIu64 " differ; chunk 7: %" PRIu64 " differ; of %" PRIu64 " values\n",
                    format<S>::name, read_name(rr), a, b, values);
    });
    std::printf("   values that differ, all rows: %" PRIu64 "\n\n", eight_differ);

    std::printf("2. A gliding tap against catenae::feedback_delay<S, 1, Read, dc_blocker, Chunk> at a feedback of 0 and a\n"
                "   mix of 2^30, where its dry gain is 0 and its wet gain 2^30 (checked for every design made), so its\n"
                "   output is its read and its line holds its input. Each case: a longest time of 300 to 500,000 frames\n"
                "   and every 20th the feedback delay's longest, 8,388,607; 3 to 6 designs, each a new time (a quarter\n"
                "   near the least, a quarter near the longest) and a glide of 0 frames (an eighth), 1 to 15 (sigma\n"
                "   under 0), 16 to 31 (sigma 0) or 32 to 2^24 (sigma 1 to 20), taken up 1 to 2,000 frames after the\n"
                "   last, a quarter of them 1 to 8 frames after. The state is the read point, the goal, the speed and\n"
                "   the flag. An output is compared where the tap's read is at or above the feedback delay's least\n"
                "   time; under it the two hold at different times by construction ('apart'). Before its first design\n"
                "   each case runs both at rest for its longest time and 64 frames (500,064 at 8,388,607), compared too\n"
                "   ('before'), so that what follows reads the input: 'live' counts the compared values whose every\n"
                "   point was written since the reset.\n\n");
    std::uint64_t glide_differ = 0;
    for (const int mode : {0, 1, 2, 3}) {
        if (mode == 0) {
            std::printf("   2a. One frame a call, feedback_delay's chunk 1 (its least 1 frame, 2 for Hermite): the state\n"
                        "       compared after every frame.\n");
        }
        else {
            std::printf("   2%c. Calls of 1 to 300 frames, feedback_delay's chunk 32 (its least 32 frames, 33 for Hermite), the\n"
                        "       sketch %s: the state compared after every call.\n",
                        mode == 1 ? 'b' : mode == 2 ? 'c' : 'd',
                        mode == 1   ? "frame by frame"
                        : mode == 2 ? "tap by tap at a chunk of 64"
                                    : "tap by tap at a chunk of 7");
        }
        std::printf("   %-6s %-9s %-7s %5s %9s %8s %6s %6s %6s %6s %5s %5s %5s %5s %9s %5s %5s %5s %5s %9s %9s %6s %7s %7s %8s %10s "
                    "%6s %13s %13s\n",
                    "format", "read", "step", "cases", "frames", "gliding", "narrow", "wider", "same", "rest", "jump", "j.mid",
                    "s<0", "s=0", "checked", "point", "goal", "speed", "flag", "compared", "live", "differ", "apart", "ap.diff",
                    "at top", "before", "b.diff", "lowest", "highest");
        glide_counts total{};
        const auto row = [&](const char* fmt, delay_read rr, const char* step, const glide_counts& n) {
            std::printf("   %-6s %-9s %-7s %5" PRIu64 " %9" PRIu64 " %8" PRIu64 " %6" PRIu64 " %6" PRIu64 " %6" PRIu64 " %6" PRIu64
                        " %5" PRIu64 " %5" PRIu64 " %5" PRIu64 " %5" PRIu64 " %9" PRIu64 " %5" PRIu64 " %5" PRIu64 " %5" PRIu64
                        " %5" PRIu64 " %9" PRIu64 " %9" PRIu64 " %6" PRIu64 " %7" PRIu64 " %7" PRIu64 " %8" PRIu64 " %10" PRIu64
                        " %6" PRIu64 " %13.1f %13.1f\n",
                        fmt, read_name(rr), step, n.cases, n.frames, n.gliding, n.narrower, n.wider, n.same, n.from_rest,
                        n.jumps, n.jumps_running, n.below_zero, n.at_zero, n.checked, n.position, n.goal, n.speed, n.flag,
                        n.compared, n.live, n.differ, n.apart, n.apart_differ, n.at_top, n.before, n.before_differ,
                        in_frames(n.lowest), in_frames(n.highest));
            total.position += n.position + n.goal + n.speed + n.flag;
            total.differ += n.differ + n.before_differ;
        };
        each_combination([&](auto s, auto rd) {
            using S                 = typename decltype(s)::type;
            constexpr delay_read rr = decltype(rd)::value;
            const std::uint64_t  seed = 0x51D0u + (static_cast<unsigned>(rr) * 16u) + static_cast<unsigned>(mode);
            if (mode == 0) {
                row(format<S>::name, rr, "library", glide_against_feedback<S, rr, mtf::library_step, 1>(seed, 300, true, 1, false));
                row(format<S>::name, rr, "held", glide_against_feedback<S, rr, mtf::held_step, 1>(seed, 300, true, 1, false));
            }
            else {
                const std::size_t chunk  = mode == 3 ? 7u : 64u;
                const bool        by_tap = mode != 1;
                row(format<S>::name, rr, "library",
                    glide_against_feedback<S, rr, mtf::library_step, 32>(seed, 300, false, chunk, by_tap));
                row(format<S>::name, rr, "held", glide_against_feedback<S, rr, mtf::held_step, 32>(seed, 300, false, chunk, by_tap));
            }
        });
        std::printf("   states that differ, all rows: %" PRIu64 "; compared values that differ, all rows: %" PRIu64 "\n\n",
                    total.position, total.differ);
        glide_differ += total.position + total.differ;
    }
    std::printf("   Columns: narrow, wider, same: designs taken up in the middle of a glide whose sigma is under, over or\n"
                "   that of the running glide's; rest: glides started from rest; jump: designs of a glide of 0, j.mid those\n"
                "   of them taken up in the middle of a glide; s<0, s=0:\n"
                "   glides whose sigma is under 0 or 0 (the others are over); checked: frames (2a) or calls at which the\n"
                "   state was compared; point, goal, speed, flag: states that differ; compared, live, differ: output\n"
                "   values compared, those of them that read the input alone, and those that differ; apart, ap.diff:\n"
                "   values where the read is under the feedback delay's least time, and those of them that differ; at\n"
                "   top: reads held at the longest time; before, b.diff: the frames at rest before the first design and\n"
                "   those that differ; lowest, highest: the read point's extremes in frames. 'gliding' counts frames in\n"
                "   2a alone.\n\n");

    std::printf("3. What is not bit for bit, and why.\n"
                "   - Under the feedback delay's least time (its chunk and the read's after) the two hold a read at\n"
                "     different times: the multitap's least is 0 frames, 1 for Hermite. The 'apart' columns count it.\n"
                "   - A fraction at the longest time: the multitap's designer refuses it and its hold drops it;\n"
                "     delay_line reads it. No case above has one.\n"
                "   - A design that keeps a tap's time (H10): the feedback delay takes a running glide to the new\n"
                "     design's words, and a glide of 0 jumps one running; the multitap's tap is not touched:\n");
    same_time_designs<cat::q31, delay_read::linear>();
    same_time_designs<cat::q15, delay_read::hermite>();
    std::printf("   - A jump leaves the tap's sigma as it was and sets the feedback delay's to 0; both speeds are 0, and\n"
                "     the speed column above compares the words, so it reads nothing.\n");

    std::printf("\n4. The two orders against each other, frame by frame and tap by tap (docs/design/taps.md section 11).\n"
                "   Each case: 1 to 8 taps of one line, a chunk of 1, 2, 7, 64 or 1 to 100, 8 to 31 calls of 1 to 300\n"
                "   frames, and before two calls in three a design with a glide as in 2, which gives each tap a new time\n"
                "   or keeps it, one in two. Compared: every output value, and after every call every tap's state, all\n"
                "   of its bytes (the point, the goal, the speed, the words, the flag, the read), the count gliding and\n"
                "   the line's write. The range is 'line', a longest time of 300 to 60,000 frames, or 'word', the multitap's\n"
                "   longest (2^31 - 1 less the read's before, a line of 2^31 frames) with every time within 4,000\n"
                "   frames of an end, run with the held step alone: the library's step is undefined there.\n\n");
    std::printf("   %-6s %-9s %-7s %-5s %5s %6s %8s %10s %7s %7s %7s %6s %6s %6s %16s %16s\n", "format", "read", "step", "range",
                "cases", "calls", "frames", "values", "differ", "states", "designs", "kept", "glides", "jumps", "lowest", "highest");
    std::uint64_t order_differ = 0;
    const auto order_row = [&](const char* fmt, delay_read rr, const char* step, const char* range, const order_counts& n) {
        std::printf("   %-6s %-9s %-7s %-5s %5" PRIu64 " %6" PRIu64 " %8" PRIu64 " %10" PRIu64 " %7" PRIu64 " %7" PRIu64 " %7" PRIu64
                    " %6" PRIu64 " %6" PRIu64 " %6" PRIu64 " %16.1f %16.1f\n",
                    fmt, read_name(rr), step, range, n.cases, n.calls, n.frames, n.values, n.differ, n.states, n.designs, n.kept,
                    n.glides, n.jumps, in_frames(n.lowest), in_frames(n.highest));
        order_differ += n.differ + n.states;
    };
    each_combination([&](auto s, auto rd) {
        using S                 = typename decltype(s)::type;
        constexpr delay_read rr = decltype(rd)::value;
        const std::uint64_t  seed = 0x0DE5u + static_cast<unsigned>(rr);
        order_row(format<S>::name, rr, "library", "line", orders_against_each_other<S, rr, mtf::library_step>(seed, 300, false));
        order_row(format<S>::name, rr, "held", "line", orders_against_each_other<S, rr, mtf::held_step>(seed, 300, false));
        order_row(format<S>::name, rr, "held", "word", orders_against_each_other<S, rr, mtf::held_step>(seed + 7u, 100, true));
    });
    std::printf("   values and states that differ, all rows: %" PRIu64 "\n", order_differ);
    return (rest_differ + eight_differ + glide_differ + order_differ) == 0u ? 0 : 1;
}

// ---- compose sizes ------------------------------------------------------------------------------

template <typename S, std::size_t Taps, delay_read Read>
struct state_of {
    cat::line<S, 1>                              line;
    std::array<mtf::tap_state<S, Read>, Taps>    taps;
    std::uint32_t                                gliding;
};

int command_sizes() {
    using T = delay_read;
    std::printf("compose sizes: bytes, on this host (a pointer is %zu bytes)\n\n", sizeof(void*));
    std::printf("A tap's state: the read point, the goal and the speed, 8 bytes each; the glide's word, 12\n"
                "(mantissa, shift, sigma: detail::glide_fixed_words, %zu bytes); the flag, 4; and the read it rests at.\n\n",
                sizeof(cat::detail::glide_fixed_words));
    std::printf("  %-22s %10s %8s %8s\n", "", "truncated", "linear", "hermite");
    std::printf("  %-22s %10zu %8zu %8zu\n", "q15", sizeof(mtf::tap_state<cat::q15, T::truncated>),
                sizeof(mtf::tap_state<cat::q15, T::linear>), sizeof(mtf::tap_state<cat::q15, T::hermite>));
    std::printf("  %-22s %10zu %8zu %8zu\n", "q31", sizeof(mtf::tap_state<cat::q31, T::truncated>),
                sizeof(mtf::tap_state<cat::q31, T::linear>), sizeof(mtf::tap_state<cat::q31, T::hermite>));
    std::printf("  %-22s %10zu %8zu %8zu\n", "q4_27", sizeof(mtf::tap_state<cat::q4_27, T::truncated>),
                sizeof(mtf::tap_state<cat::q4_27, T::linear>), sizeof(mtf::tap_state<cat::q4_27, T::hermite>));
    std::printf("  %-22s %10zu %8zu %8zu\n", "the read alone, fixed", sizeof(cat::delay_line_read<cat::q31, T::truncated>),
                sizeof(cat::delay_line_read<cat::q31, T::linear>), sizeof(cat::delay_line_read<cat::q31, T::hermite>));
    std::printf("  %-22s %10zu %8zu %8zu\n", "multitap<float>", sizeof(cat::multitap<float, 1, 8, T::truncated>::tap_state),
                sizeof(cat::multitap<float, 1, 8, T::linear>::tap_state),
                sizeof(cat::multitap<float, 1, 8, T::hermite>::tap_state));
    std::printf("  %-22s %10zu %8zu %8zu\n", "multitap<double>", sizeof(cat::multitap<double, 1, 8, T::truncated>::tap_state),
                sizeof(cat::multitap<double, 1, 8, T::linear>::tap_state),
                sizeof(cat::multitap<double, 1, 8, T::hermite>::tap_state));
    std::printf("\nA state of 8 Hermite taps of one channel (the line, the taps, the count gliding):\n");
    std::printf("  q15 %zu, q31 %zu, q4_27 %zu; multitap<float> %zu, multitap<double> %zu\n",
                sizeof(state_of<cat::q15, 8, T::hermite>), sizeof(state_of<cat::q31, 8, T::hermite>),
                sizeof(state_of<cat::q4_27, 8, T::hermite>), sizeof(cat::multitap<float, 1, 8, T::hermite>::state),
                sizeof(cat::multitap<double, 1, 8, T::hermite>::state));
    std::printf("\nA design: the spec (a tap's time 8 bytes, then longest_frames and glide_frames) and the glide's word.\n\n");
    std::printf("  %-18s %8s %8s %8s %8s\n", "taps", "8", "16", "61", "62");
    std::printf("  %-18s %8zu %8zu %8zu %8zu\n", "q15", sizeof(mtf::fixed_multitap_design<cat::q15, 8, T::hermite>),
                sizeof(mtf::fixed_multitap_design<cat::q15, 16, T::hermite>),
                sizeof(mtf::fixed_multitap_design<cat::q15, 61, T::hermite>),
                sizeof(mtf::fixed_multitap_design<cat::q15, 62, T::hermite>));
    std::printf("  %-18s %8zu %8zu %8zu %8zu\n", "q31", sizeof(mtf::fixed_multitap_design<cat::q31, 8, T::hermite>),
                sizeof(mtf::fixed_multitap_design<cat::q31, 16, T::hermite>),
                sizeof(mtf::fixed_multitap_design<cat::q31, 61, T::hermite>),
                sizeof(mtf::fixed_multitap_design<cat::q31, 62, T::hermite>));
    std::printf("  %-18s %8zu %8zu %8zu %8zu\n", "q4_27", sizeof(mtf::fixed_multitap_design<cat::q4_27, 8, T::hermite>),
                sizeof(mtf::fixed_multitap_design<cat::q4_27, 16, T::hermite>),
                sizeof(mtf::fixed_multitap_design<cat::q4_27, 61, T::hermite>),
                sizeof(mtf::fixed_multitap_design<cat::q4_27, 62, T::hermite>));
    std::printf("  %-18s %8zu %8zu %8zu %8zu\n", "q31, truncated", sizeof(mtf::fixed_multitap_design<cat::q31, 8, T::truncated>),
                sizeof(mtf::fixed_multitap_design<cat::q31, 16, T::truncated>),
                sizeof(mtf::fixed_multitap_design<cat::q31, 61, T::truncated>),
                sizeof(mtf::fixed_multitap_design<cat::q31, 62, T::truncated>));
    std::printf("  %-18s %8zu %8zu %8zu %8zu\n", "multitap<float>", sizeof(cat::multitap_design<float, 8, T::hermite>),
                sizeof(cat::multitap_design<float, 16, T::hermite>), sizeof(cat::multitap_design<float, 61, T::hermite>),
                sizeof(cat::multitap_design<float, 62, T::hermite>));
    std::printf("  %-18s %8zu %8zu %8s %8s\n", "multitap<double>", sizeof(cat::multitap_design<double, 8, T::hermite>),
                sizeof(cat::multitap_design<double, 16, T::hermite>), "-", "-");
    const std::size_t at61 = sizeof(mtf::fixed_multitap_design<cat::q31, 61, T::hermite>);
    const std::size_t at62 = sizeof(mtf::fixed_multitap_design<cat::q31, 62, T::hermite>);
    std::printf("\n61 taps %s 512 bytes (%zu); 62 %s (%zu).\n", at61 <= 512u ? "fit" : "do not fit", at61,
                at62 <= 512u ? "fit" : "do not", at62);

    // The fixed formats' numbers a line each, as model.py state prints them from its layout: agree.py
    // compares the two. A size the three formats do not share prints 0.
    std::printf("\nThe same numbers a line each, as model.py state prints them from the layout:\n");
    const auto one = [](std::size_t a, std::size_t b, std::size_t c) { return (a == b && b == c) ? a : std::size_t{0}; };
    std::printf("= tap truncated %zu\n= state8 truncated %zu\n",
                one(sizeof(mtf::tap_state<cat::q15, T::truncated>), sizeof(mtf::tap_state<cat::q31, T::truncated>),
                    sizeof(mtf::tap_state<cat::q4_27, T::truncated>)),
                one(sizeof(state_of<cat::q15, 8, T::truncated>), sizeof(state_of<cat::q31, 8, T::truncated>),
                    sizeof(state_of<cat::q4_27, 8, T::truncated>)));
    std::printf("= tap linear %zu\n= state8 linear %zu\n",
                one(sizeof(mtf::tap_state<cat::q15, T::linear>), sizeof(mtf::tap_state<cat::q31, T::linear>),
                    sizeof(mtf::tap_state<cat::q4_27, T::linear>)),
                one(sizeof(state_of<cat::q15, 8, T::linear>), sizeof(state_of<cat::q31, 8, T::linear>),
                    sizeof(state_of<cat::q4_27, 8, T::linear>)));
    std::printf("= tap hermite %zu\n= state8 hermite %zu\n",
                one(sizeof(mtf::tap_state<cat::q15, T::hermite>), sizeof(mtf::tap_state<cat::q31, T::hermite>),
                    sizeof(mtf::tap_state<cat::q4_27, T::hermite>)),
                one(sizeof(state_of<cat::q15, 8, T::hermite>), sizeof(state_of<cat::q31, 8, T::hermite>),
                    sizeof(state_of<cat::q4_27, 8, T::hermite>)));
    std::printf("= design 8 %zu\n= design 16 %zu\n= design 61 %zu\n= design 62 %zu\n",
                one(sizeof(mtf::fixed_multitap_design<cat::q15, 8, T::hermite>),
                    sizeof(mtf::fixed_multitap_design<cat::q31, 8, T::hermite>),
                    sizeof(mtf::fixed_multitap_design<cat::q4_27, 8, T::truncated>)),
                one(sizeof(mtf::fixed_multitap_design<cat::q15, 16, T::hermite>),
                    sizeof(mtf::fixed_multitap_design<cat::q31, 16, T::hermite>),
                    sizeof(mtf::fixed_multitap_design<cat::q4_27, 16, T::truncated>)),
                one(sizeof(mtf::fixed_multitap_design<cat::q15, 61, T::hermite>),
                    sizeof(mtf::fixed_multitap_design<cat::q31, 61, T::hermite>),
                    sizeof(mtf::fixed_multitap_design<cat::q4_27, 61, T::truncated>)),
                one(sizeof(mtf::fixed_multitap_design<cat::q15, 62, T::hermite>),
                    sizeof(mtf::fixed_multitap_design<cat::q31, 62, T::hermite>),
                    sizeof(mtf::fixed_multitap_design<cat::q4_27, 62, T::truncated>)));
    return 0;
}

// ---- compose search: the read point's word ------------------------------------------------------

/// What the search sees of one step before it is taken: which of the step's sums leave the int64.
struct watch {
    bool          error = false, move = false, twice = false, sum = false, speed = false;
    std::uint64_t speed_size = 0; ///< |v|
    std::uint64_t sum_size   = 0; ///< |2 v + w| where it is inside the word and was looked at
};

/// The watch of `tap`'s next step. The error's and the position's tests are exact on every step.
/// The three sums of the speed are looked at where |v| is at least 2^59 or |e| at least 2^61: under
/// both, |w| is under |e| / 2 (a 2^sigma is under a half for every glide), so |2 v + w| is under
/// 2^61 and none of the three can leave the word.
template <typename Step>
CATENAE_ALWAYS_INLINE watch watched(const mtf::tap_state<cat::q31, delay_read::hermite>& tap) {
    namespace detail = cat::detail;
    watch               seen;
    const std::int64_t  v     = tap.speed;
    const int           sigma = tap.glide.sigma;
    const std::uint64_t mag   = v < 0 ? std::uint64_t{0} - static_cast<std::uint64_t>(v) : static_cast<std::uint64_t>(v);
    // A goal is a time and is not negative, so position - goal leaves the word only downward.
    seen.error = tap.position < std::numeric_limits<std::int64_t>::min() + tap.goal;
    std::uint64_t size = 0;
    if (sigma >= 0) {
        const auto bits = static_cast<unsigned>(sigma);
        size            = (mag + ((std::uint64_t{1} << bits) - 1u)) >> bits;
    }
    else {
        const auto          bits = static_cast<unsigned>(-sigma);
        const std::uint64_t most = (std::uint64_t{1} << (63u - bits)) - 1u;
        size                     = (mag < most ? mag : most) << bits;
    }
    // glide_moved's own test: the frames from the point to the word's end, down or up.
    constexpr std::uint64_t top  = std::uint64_t{0x7FFFFFFFFFFFFFFFu};
    const auto              u    = static_cast<std::uint64_t>(tap.position);
    const std::uint64_t     room = v < 0 ? u + (top + 1u) : top - u;
    seen.move                    = size > room;
    seen.speed_size              = mag;
    if (seen.error && !Step::held) {
        return seen; // the library's step has no error to go on from
    }
    const std::int64_t  e      = mtf::glide_error_held(tap.position, tap.goal); // the difference where it is in the word
    const std::uint64_t e_size = e < 0 ? std::uint64_t{0} - static_cast<std::uint64_t>(e) : static_cast<std::uint64_t>(e);
    if (mag < (std::uint64_t{1} << 59u) && e_size < (std::uint64_t{1} << 61u)) {
        return seen;
    }
    const std::int64_t w     = detail::glide_times_a(tap.glide.mantissa, e, tap.glide.shift - sigma);
    std::int64_t       twice = 0;
    std::int64_t       sum   = 0;
    std::int64_t       next  = 0;
    seen.twice               = __builtin_mul_overflow(v, std::int64_t{2}, &twice);
    seen.sum                 = seen.twice || __builtin_add_overflow(twice, w, &sum);
    if (!seen.sum) {
        seen.sum_size = sum < 0 ? std::uint64_t{0} - static_cast<std::uint64_t>(sum) : static_cast<std::uint64_t>(sum);
        seen.speed    = __builtin_sub_overflow(v, detail::glide_times_a(tap.glide.mantissa, sum, tap.glide.shift), &next);
    }
    return seen;
}

struct tally {
    std::uint64_t frames = 0, runs = 0;
    long          first  = -1;

    void add(long run, bool& in_run) {
        frames += 1u;
        if (!in_run) {
            runs += 1u;
            in_run = true;
            first  = first < 0 ? run : first;
        }
    }
};

/// probe.cpp's and probe3.cpp's search on the kernel: `runs` runs of four designs each, a new time
/// near either end of the line at a glide of 1 to 16 frames or of 1 to 2^24, taken up 1 to 2,000
/// frames after the last, then run to rest. One Hermite tap in q31, and no line: the point alone.
template <typename Step>
int search(std::uint32_t longest, long runs) {
    using K = mtf::kernel<cat::q31, 1, delay_read::hermite, Step>;
#if defined(MTF_SANITIZED)
    constexpr bool through = true; // take the step that overflows, so the sanitizer names its line
#else
    constexpr bool through = false; // stop the run before a step whose behaviour is undefined
#endif
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    std::printf("search: step %s, a longest time of %u frames, %ld runs, seed 7%s\n", Step::name, longest, runs,
                through ? ", the overflowing step taken" : "");
    rng           r(7);
    tally         error, move, twice, sum, speed;
    std::uint64_t steps = 0, stopped = 0, unrested = 0;
    std::int64_t  lowest = std::numeric_limits<std::int64_t>::max(), highest = std::numeric_limits<std::int64_t>::min();
    std::uint64_t most_speed = 0, most_sum = 0, past_speed = 0;
    long          first_run = -1;
    std::string   first_what;
    std::uint64_t first_frame = 0;
    for (long k = 0; k < runs; ++k) {
        typename K::tap_type  tap{};
        typename K::time_type time{1u + static_cast<std::uint32_t>(r() % longest), 0u};
        K::rest(&tap, 1, &time, longest);
        char log[512];
        int  length = std::snprintf(log, sizeof log, "run %ld: at %u", k, time.frames);
        bool in_error = false, in_move = false, in_twice = false, in_sum = false, in_speed = false, stop = false;
        std::uint64_t frame = 0;
        const auto run = [&](std::uint64_t n) {
            for (std::uint64_t i = 0; i < n && tap.gliding != 0u && !stop; ++i) {
                const watch seen = watched<Step>(tap);
                most_speed       = std::max(most_speed, seen.speed_size);
                most_sum         = std::max(most_sum, seen.sum_size);
                past_speed += seen.speed_size > cat::detail::k_glide_most_speed ? 1u : 0u;
                if (seen.error) {
                    error.add(k, in_error);
                }
                if (seen.move) {
                    move.add(k, in_move);
                }
                if (seen.twice) {
                    twice.add(k, in_twice);
                }
                if (seen.sum) {
                    sum.add(k, in_sum);
                }
                if (seen.speed) {
                    speed.add(k, in_speed);
                }
                const bool undefined = Step::held ? (seen.twice || seen.sum || seen.speed)
                                                  : (seen.error || seen.move || seen.twice || seen.sum || seen.speed);
                if (undefined) {
                    if (first_run < 0) {
                        first_run   = k;
                        first_frame = frame;
                        first_what  = seen.error   ? "position - goal"
                                      : seen.move  ? "position +/- size"
                                      : seen.twice ? "2 v"
                                      : seen.sum   ? "2 v + w"
                                                   : "v - a (2 v + w)";
                        std::fprintf(stderr, "%s\nfirst overflow: run %ld, frame %" PRIu64 " of the run, %s; position %" PRId64
                                             ", goal %" PRId64 ", speed %" PRId64 ", sigma %d\n",
                                     log, k, frame, first_what.c_str(), tap.position, tap.goal, tap.speed, tap.glide.sigma);
                    }
                    if (!through) {
                        stop = true;
                        stopped += 1u;
                        break;
                    }
                }
                K::point_frame(tap);
                lowest  = std::min(lowest, tap.position);
                highest = std::max(highest, tap.position);
                ++steps;
                ++frame;
            }
        };
        for (int j = 0; j < 4; ++j) {
            const std::uint32_t glide = (r() % 3u == 0u) ? 1u + static_cast<std::uint32_t>(r() % 16u)
                                                         : 1u + static_cast<std::uint32_t>(r() % (std::uint64_t{1} << 24u));
            const std::uint32_t to    = (r() % 2u) != 0u ? 1u + static_cast<std::uint32_t>(r() % 16u)
                                                         : longest - static_cast<std::uint32_t>(r() % 16u);
            const std::uint64_t n     = 1u + (r() % 2000u);
            length += std::snprintf(log + length, sizeof log - static_cast<std::size_t>(length), "; to %u at a glide of %u for %" PRIu64,
                                    to, glide, n);
            time = {to, 0u};
            K::take_design(&tap, 1, &time, glide, cat::detail::glide_for<cat::q31>(glide), longest);
            run(n);
        }
        run(200000000u);
        unrested += (tap.gliding != 0u && !stop) ? 1u : 0u;
        if ((k + 1) % 500 == 0) {
            std::fprintf(stderr, "  %ld runs, %" PRIu64 " steps\n", k + 1, steps);
        }
    }
    std::printf("  steps taken: %" PRIu64 "; runs still gliding after 200,000,000 frames: %" PRIu64 "\n", steps, unrested);
    std::printf("  the read point: lowest %.3f frames (%" PRId64 "), highest %.3f frames (%" PRId64 ")\n", in_frames(lowest), lowest,
                in_frames(highest), highest);
    const auto line = [&](const char* what, const tally& t, const char* held_word) {
        std::printf("  %-20s leaves the int64 on %" PRIu64 " frames in %" PRIu64 " runs", what, t.frames, t.runs);
        if (t.first >= 0) {
            std::printf(", first in run %ld", t.first);
        }
        std::printf("%s\n", (Step::held && t.frames != 0u) ? held_word : "");
    };
    line("position - goal", error, ": held at the word's least by the held step");
    line("position +/- size", move, ": held at the word's end by the held step");
    line("2 v", twice, ": NOT HELD");
    line("2 v + w", sum, ": NOT HELD");
    line("v - a (2 v + w)", speed, ": NOT HELD");
    std::printf("  the largest |v| is %.4f x 2^61; the largest |2 v + w|, looked at where |v| >= 2^59 or |e| >= 2^61 and\n"
                "  under 0.25 x 2^63 elsewhere, is %.4f x 2^63\n",
                static_cast<double>(most_speed) / 2305843009213693952.0, static_cast<double>(most_sum) / 9223372036854775808.0);
    std::printf("  |v| is past 2^61 on %" PRIu64 " frames (the largest is %" PRIu64 ", and 2^61 is %" PRIu64 ")\n", past_speed, most_speed,
                cat::detail::k_glide_most_speed);
    if (first_run >= 0) {
        std::printf("  the first step whose behaviour is undefined: run %ld, frame %" PRIu64 " of it, at %s; %" PRIu64
                    " runs stopped there\n",
                    first_run, first_frame, first_what.c_str(), stopped);
    }
    else {
        std::printf("  no step's behaviour is undefined\n");
    }
    return 0;
}

int command_search(int argc, char** argv) {
    if (argc < 4) {
        die("search multitap|feedback|FRAMES library|held [RUNS]");
    }
    const std::string   range   = argv[2];
    const std::string   step    = argv[3];
    const long          runs    = argc > 4 ? std::strtol(argv[4], nullptr, 10) : 3000;
    const std::uint32_t longest = range == "multitap"   ? 0x7FFFFFFFu - cat::delay_read_before<delay_read::hermite>
                                  : range == "feedback" ? 8388607u
                                                        : static_cast<std::uint32_t>(number(range, 0));
    if (step == "library") {
        return search<mtf::library_step>(longest, runs);
    }
    if (step == "held") {
        return search<mtf::held_step>(longest, runs);
    }
    die("no step '" + step + "'");
}

// ---- compose replay: the model's search, case by case --------------------------------------------

/// Replays the cases `model.py cases` writes, one Hermite tap in q31 and no line, and prints for each
/// the line `model.py replay` prints: the case, what left the int64 first (or was first held, with
/// the held step), the design and the frame of it, the frames the point and the error were held,
/// and the point, the speed and the flag at the end. With the library's step a case stops before
/// the step whose behaviour is undefined, and its line gives the state there; with `through` that
/// step is taken, so that the sanitizer's build names its line.
template <typename Step>
int replay(const std::string& path, bool through) {
    using K = mtf::kernel<cat::q31, 1, delay_read::hermite, Step>;
    constexpr std::uint32_t top = 0x7FFFFFFFu - cat::delay_read_before<delay_read::hermite>;
    std::ifstream in(path);
    if (!in) {
        die("cannot read " + path);
    }
    std::string text;
    int         line = 0;
    while (std::getline(in, text)) {
        ++line;
        if (text.empty() || text[0] == '#') {
            continue;
        }
        std::istringstream       words(text);
        std::vector<std::string> t;
        for (std::string w; words >> w;) {
            t.push_back(w);
        }
        if (t.size() < 3 || t[0] != "case" || (t.size() % 3u) != 0u) {
            die("line " + std::to_string(line) + ": a case is 'case K START' and then TIME GLIDE FRAMES for each design");
        }
        typename K::tap_type  tap{};
        typename K::time_type time{static_cast<std::uint32_t>(number(t[2], line)), 0u};
        K::rest(&tap, 1, &time, top);
        std::string   first = "none";
        std::size_t   first_design = 0;
        std::uint64_t first_frame = 0, held_point = 0, held_error = 0;
        bool          stopped = false;
        for (std::size_t j = 3; j < t.size() && !stopped; j += 3) {
            const auto          glide = static_cast<std::uint32_t>(number(t[j + 1], line));
            const std::uint64_t n     = number(t[j + 2], line);
            time                      = {static_cast<std::uint32_t>(number(t[j], line)), 0u};
            K::take_design(&tap, 1, &time, glide, cat::detail::glide_for<cat::q31>(glide), top);
            for (std::uint64_t i = 0; i < n && tap.gliding != 0u; ++i) {
                const watch seen = watched<Step>(tap);
                std::string what;
                if (seen.error) {
                    what = "error";
                }
                if (seen.move) {
                    what += what.empty() ? "point" : "+point";
                }
                if (Step::held || what.empty()) {
                    if (seen.twice || seen.sum) {
                        what += what.empty() ? "sum" : "+sum";
                    }
                    else if (seen.speed) {
                        what += what.empty() ? "speed" : "+speed";
                    }
                }
                if (!what.empty() && first == "none") {
                    first        = what;
                    first_design = j / 3u;
                    first_frame  = i;
                }
                const bool undefined = Step::held ? (seen.twice || seen.sum || seen.speed) : !what.empty();
                if (undefined && !through) {
                    stopped = true;
                    break;
                }
                if (undefined) {
                    std::fprintf(stderr, "case %s: design %zu, frame %" PRIu64 ": %s leaves the int64; position %" PRId64
                                         ", goal %" PRId64 ", speed %" PRId64 ", sigma %d\n",
                                 t[1].c_str(), j / 3u, i, what.c_str(), tap.position, tap.goal, tap.speed, tap.glide.sigma);
                }
                held_point += seen.move ? 1u : 0u;
                held_error += seen.error ? 1u : 0u;
                K::point_frame(tap);
            }
        }
        std::printf("%s %s %zu %" PRIu64 " %" PRIu64 " %" PRIu64 " %" PRId64 " %" PRId64 " %u\n", t[1].c_str(), first.c_str(),
                    first_design, first_frame, held_point, held_error, tap.position, tap.speed, tap.gliding);
    }
    return 0;
}

int command_replay(int argc, char** argv) {
    if (argc < 4) {
        die("replay FILE library|held [--through]");
    }
    const std::string step    = argv[3];
    const bool        through = argc > 4 && std::string(argv[4]) == "--through";
    if (step == "library") {
        return replay<mtf::library_step>(argv[2], through);
    }
    if (step == "held") {
        return replay<mtf::held_step>(argv[2], through);
    }
    die("no step '" + step + "'");
}

// ---- compose feedback: a scenario through the library's own feedback delay -----------------------

/// Why the library's feedback delay cannot run `sc` as one tap does, or nothing where it can: one
/// tap, a longest time the fixed-point feedback delay accepts, every time one its designer accepts,
/// and no design that keeps a time and brings a new glide (a tap ignores that glide, H10, and the
/// feedback delay takes it up). A time is the read's: a truncated read's fraction is dropped, so two
/// designs that differ in it alone keep the time.
template <delay_read Read>
std::string feedback_cannot(const scenario& sc, std::uint32_t least) {
    if (sc.taps != 1u) {
        return "more than one tap";
    }
    if (sc.longest > 8388607u) {
        return "a longest time past the feedback delay's 8,388,607 frames";
    }
    for (std::size_t i = 0; i < sc.calls.size(); ++i) {
        const scenario::call& c        = sc.calls[i];
        const std::uint32_t   fraction = Read == delay_read::truncated ? 0u : c.fraction[0];
        if (c.whole[0] < least || c.whole[0] > sc.longest || (c.whole[0] == sc.longest && fraction != 0u)) {
            return "a time the feedback delay's designer refuses";
        }
        const std::uint32_t before = i == 0u || Read == delay_read::truncated ? 0u : sc.calls[i - 1u].fraction[0];
        if (i >= 2u && c.whole[0] == sc.calls[i - 1u].whole[0] && fraction == before && c.glide != sc.calls[i - 1u].glide) {
            return "a design that keeps the time and brings a new glide";
        }
    }
    return "";
}

/// One tap of `sc` beside catenae::feedback_delay at a chunk of 1, no feedback and a mix of all
/// repeats, a frame a call: the read point's state (the point, the goal, the speed, the flag) of
/// each after every frame, as two digests and the count of frames on which they differ. The stage
/// runs first on each frame, so under the sanitizer an overflow in it stops the program there.
template <typename S, delay_read Read, typename Step>
void feedback_scenario(const scenario& sc) {
    using K       = mtf::kernel<S, 1, Read, Step>;
    using V       = cat::storage_t<S>;
    using fd_type = cat::feedback_delay<S, 1, Read, cat::dc_blocker<S, 1>, 1>;
    constexpr std::uint32_t fd_least = cat::detail::k_feedback_least<Read, 1>;
    const std::string       why      = feedback_cannot<Read>(sc, fd_least);
    if (!why.empty()) {
        std::printf("%s skipped: %s\n", sc.name.c_str(), why.c_str());
        return;
    }
    const auto fraction_of = [](const scenario::call& c) { return Read == delay_read::truncated ? 0u : c.fraction[0]; };

    const scenario::call&       c0 = sc.calls.front();
    fd_type                     fd(feedback_design<S, Read, 1>(c0.whole[0], fraction_of(c0), sc.longest, 0u));
    std::vector<V>              fd_backing(fd.backing_size());
    typename fd_type::state     fd_state{};
    typename fd_type::workspace fd_ws{};
    fd.reset(fd_state, cat::span<V>(fd_backing));

    const std::uint32_t line_frames = cat::line_frames_for<Read>(sc.longest + static_cast<std::uint32_t>(sc.chunk - 1u));
    std::vector<V>      backing(line_frames);
    cat::line<S, 1>     ln{};
    ln.bind(cat::span<V>(backing), line_frames);
    typename K::tap_type  tap{};
    typename K::time_type time{c0.whole[0], fraction_of(c0)};
    K::rest(&tap, 1, &time, K::most(ln, sc.chunk));

    fnv           of_stage, of_tap;
    std::uint64_t frames = 0, differ = 0, first = 0, gliding_frames = 0;
    std::uint32_t lcg = sc.seed, gliding = 0;
    for (std::size_t i = 0; i < sc.calls.size(); ++i) {
        const scenario::call& c = sc.calls[i];
        if (i != 0u) {
            fd.set_design(feedback_design<S, Read, 1>(c.whole[0], fraction_of(c), sc.longest, c.glide));
        }
        time             = {c.whole[0], fraction_of(c)};
        const auto words = cat::detail::glide_for<S>(c.glide);
        for (std::size_t f = 0; f < c.n; ++f) {
            lcg       = (lcg * 1664525u) + 1013904223u;
            const V x = format<S>::sample(lcg);
            V       want{};
            V       got{};
            fd.run(fd_state, fd_ws, cat::span<const V>(&x, 1), cat::span<V>(&want, 1));
            K::run(ln, &tap, 1, gliding, &time, c.glide, words, sc.chunk, false, &x, &got, 1);
            of_stage.add64(fd_state.position);
            of_stage.add64(fd_state.goal);
            of_stage.add64(fd_state.speed);
            of_stage.add(static_cast<std::int32_t>(fd_state.gliding));
            of_tap.add64(tap.position);
            of_tap.add64(tap.goal);
            of_tap.add64(tap.speed);
            of_tap.add(static_cast<std::int32_t>(tap.gliding));
            const bool off = tap.position != fd_state.position || tap.goal != fd_state.goal || tap.speed != fd_state.speed
                             || tap.gliding != fd_state.gliding;
            if (off && differ == 0u) {
                first = frames;
            }
            differ += off ? 1u : 0u;
            gliding_frames += fd_state.gliding;
            frames += 1u;
        }
    }
    std::printf("%s frames %" PRIu64 " gliding %" PRIu64 " stage %016" PRIx64 " tap %016" PRIx64 " differ %" PRIu64, sc.name.c_str(),
                frames, gliding_frames, of_stage.h, of_tap.h, differ);
    if (differ != 0u) {
        std::printf(" first %" PRIu64, first);
    }
    std::printf("\n");
}

int command_feedback(int argc, char** argv) {
    if (argc < 3) {
        die("feedback FILE [NAME]");
    }
    const std::string only = argc > 3 ? argv[3] : "";
    std::setvbuf(stdout, nullptr, _IOLBF, 0);
    for (const scenario& sc : read_scenarios(argv[2])) {
        if ((!only.empty() && sc.name != only) || sc.order != "frames") {
            continue; // the order is the multitap's alone: one of a pair is enough
        }
        const auto with_step = [&](auto step) {
            using Step = typename decltype(step)::type;
            const auto with_read = [&](auto fmt) {
                using S = typename decltype(fmt)::type;
                if (sc.read == "truncated") {
                    feedback_scenario<S, delay_read::truncated, Step>(sc);
                }
                else if (sc.read == "linear") {
                    feedback_scenario<S, delay_read::linear, Step>(sc);
                }
                else {
                    feedback_scenario<S, delay_read::hermite, Step>(sc);
                }
            };
            if (sc.format == "q15") {
                with_read(tag<cat::q15>{});
            }
            else if (sc.format == "q31") {
                with_read(tag<cat::q31>{});
            }
            else {
                with_read(tag<cat::q4_27>{});
            }
        };
        if (sc.step == "library") {
            with_step(tag<mtf::library_step>{});
        }
        else {
            with_step(tag<mtf::held_step>{});
        }
    }
    return 0;
}

// worst: an adversary in the random search's place -------------------------------------------------

/// The step's sums of `tap` in 128 bits, where none can leave its word: 2 v + w and v - a (2 v + w),
/// the second 0 where the first is past the int64 (the step cannot form it).
struct exact_sums {
    __int128 sum  = 0;
    __int128 next = 0;
};

template <typename Step>
exact_sums sums_of(const mtf::tap_state<cat::q31, delay_read::hermite>& tap) {
    namespace detail = cat::detail;
    exact_sums out;
    if (tap.gliding == 0u) {
        return out;
    }
    const std::int64_t e = mtf::glide_error_held(tap.position, tap.goal);
    const std::int64_t w = detail::glide_times_a(tap.glide.mantissa, e, tap.glide.shift - tap.glide.sigma);
    out.sum              = (static_cast<__int128>(tap.speed) * 2) + w;
    if (out.sum >= std::numeric_limits<std::int64_t>::min() && out.sum <= std::numeric_limits<std::int64_t>::max()) {
        out.next = static_cast<__int128>(tap.speed)
                   - detail::glide_times_a(tap.glide.mantissa, static_cast<std::int64_t>(out.sum), tap.glide.shift);
    }
    return out;
}

double size_of(__int128 x) {
    return static_cast<double>(x < 0 ? -x : x);
}

/// A beam search for the step's worst case. A node is one tap's state; on every frame it may keep
/// its design or take one of 85: a time of 1, 2, half the longest, a frame under it or the longest,
/// at a glide of 1 to 9, 15, 16, 31, 32, 63, 1,024, 65,536 or 2^24 frames. Of all the
/// children of a frame, about WIDTH are kept: of the nodes at each sigma (nine, by those lengths),
/// the highest and the lowest v, 2 v + w of the step that follows, and read point, as many of each.
/// A child whose step would leave the int64 is counted, its path printed for the first of each
/// expression, and dropped; one the held step holds goes on.
template <typename Step>
int worst(std::uint32_t longest, int depth, std::size_t width) {
    using K        = mtf::kernel<cat::q31, 1, delay_read::hermite, Step>;
    using tap_type = typename K::tap_type;
    static constexpr std::uint32_t glides[] = {1,  2,  3,  4,  5,  6,    7,     8,                      9,
                                               15, 16, 31, 32, 63, 1024, 65536, std::uint32_t{1} << 24u};
    const std::uint32_t            times[]  = {1u, 2u, longest / 2u, longest - 1u, longest};
    constexpr std::size_t          k_glides = sizeof(glides) / sizeof(glides[0]);
    constexpr std::size_t          k_times  = 5;
    constexpr std::size_t          k_choice = 1u + (k_glides * k_times);

    struct node {
        tap_type      tap;
        std::uint32_t parent;
        std::uint32_t choice;
        double        speed, sum, outside;
    };
    struct link {
        std::uint32_t parent, choice;
    };
    std::vector<std::vector<link>> history;
    const auto path = [&](std::size_t level, std::uint32_t parent, std::uint32_t choice) {
        // The designs from the start to `choice`, taken at frame `level`, of the node `parent` of level - 1.
        std::vector<std::pair<std::size_t, std::uint32_t>> taken;
        taken.emplace_back(level, choice);
        std::uint32_t at = parent;
        for (std::size_t l = level; l-- > 0;) {
            taken.emplace_back(l, history[l][at].choice);
            at = history[l][at].parent;
        }
        std::string text;
        for (auto it = taken.rbegin(); it != taken.rend(); ++it) {
            if (it->first == 0u) {
                text += "at rest at " + std::to_string(times[it->second]);
            }
            else if (it->second != 0u) {
                const std::size_t c = it->second - 1u;
                text += "; frame " + std::to_string(it->first - 1u) + ": to " + std::to_string(times[c / k_glides]) + " at a glide of "
                        + std::to_string(glides[c % k_glides]);
            }
        }
        return text;
    };

    std::printf("worst: step %s, a longest time of %u frames, %d frames deep, %zu kept a frame\n", Step::name, longest, depth,
                width);
    std::vector<node> beam;
    history.emplace_back();
    for (std::uint32_t t = 0; t < k_times; ++t) {
        node                  n{};
        typename K::time_type time{times[t], 0u};
        K::rest(&n.tap, 1, &time, longest);
        beam.push_back(n);
        history[0].push_back({0u, t});
    }
    tally         error, move, twice, sum, speed;
    bool          said[5]  = {false, false, false, false, false};
    std::uint64_t expanded = 0, dropped = 0;
    double        most_speed = 0.0, most_sum = 0.0, most_next = 0.0;
    std::uint64_t past_speed = 0, past_next = 0; // states whose |v|, and whose next |v|, is past 2^61, exactly
    std::string   speed_path, sum_path;
    std::int64_t  lowest = std::numeric_limits<std::int64_t>::max(), highest = std::numeric_limits<std::int64_t>::min();
    std::vector<node> children;
    for (int level = 1; level <= depth; ++level) {
        children.clear();
        for (std::uint32_t b = 0; b < beam.size(); ++b) {
            for (std::uint32_t c = 0; c < k_choice; ++c) {
                node child   = beam[b];
                child.parent = b;
                child.choice = c;
                if (c != 0u) {
                    typename K::time_type time{times[(c - 1u) / k_glides], 0u};
                    const std::uint32_t   glide = glides[(c - 1u) % k_glides];
                    K::take_design(&child.tap, 1, &time, glide, cat::detail::glide_for<cat::q31>(glide), longest);
                    if (std::memcmp(&child.tap, &beam[b].tap, sizeof(child.tap)) == 0) {
                        continue; // the time it has: the tap is not touched (H10), and choice 0 is this child
                    }
                }
                if (child.tap.gliding == 0u) {
                    if (c == 0u) {
                        children.push_back(child); // at rest: it may start on a later frame
                    }
                    continue;
                }
                ++expanded;
                const watch      seen  = watched<Step>(child.tap);
                const bool       blind = seen.error && !Step::held; // the library's step has no error to go on from
                const exact_sums exact = blind ? exact_sums{} : sums_of<Step>(child.tap);
                const auto       past  = [](__int128 x) {
                    return x < std::numeric_limits<std::int64_t>::min() || x > std::numeric_limits<std::int64_t>::max();
                };
                const bool flags[5] = {seen.error, seen.move, !blind && past(static_cast<__int128>(child.tap.speed) * 2),
                                       !blind && past(exact.sum), !blind && past(exact.next)};
                static const char* const names[5] = {"position - goal", "position +/- size", "2 v", "2 v + w", "v - a (2 v + w)"};
                tally* const             tallies[5] = {&error, &move, &twice, &sum, &speed};
                bool                     undefined  = false;
                for (int i = 0; i < 5; ++i) {
                    if (!flags[i]) {
                        continue;
                    }
                    bool in_run = false;
                    tallies[i]->add(level, in_run);
                    const bool held_here = Step::held && i < 2;
                    undefined            = undefined || !held_here;
                    if (!said[i]) {
                        said[i] = true;
                        std::printf("  first %s past the int64%s: %s; then position %" PRId64 ", goal %" PRId64 ", speed %" PRId64
                                    ", sigma %d\n",
                                    names[i], held_here ? " (held)" : "", path(static_cast<std::size_t>(level), b, c).c_str(),
                                    child.tap.position, child.tap.goal, child.tap.speed, child.tap.glide.sigma);
                    }
                }
                if (!blind) {
                    const std::int64_t cv = child.tap.speed;
                    past_speed += (cv < 0 ? std::uint64_t{0} - static_cast<std::uint64_t>(cv) : static_cast<std::uint64_t>(cv))
                                          > cat::detail::k_glide_most_speed
                                      ? 1u
                                      : 0u;
                    if (size_of(child.tap.speed) > most_speed) {
                        most_speed = size_of(child.tap.speed);
                        speed_path = path(static_cast<std::size_t>(level), b, c);
                    }
                    if (size_of(exact.sum) > most_sum) {
                        most_sum = size_of(exact.sum);
                        sum_path = path(static_cast<std::size_t>(level), b, c);
                    }
                    most_next = std::max(most_next, size_of(exact.next));
                    past_next += (exact.next < 0 ? -exact.next : exact.next) > static_cast<__int128>(cat::detail::k_glide_most_speed)
                                     ? 1u
                                     : 0u;
                }
                if (undefined) {
                    ++dropped;
                    continue;
                }
                K::point_frame(child.tap);
                lowest        = std::min(lowest, child.tap.position);
                highest       = std::max(highest, child.tap.position);
                child.speed   = static_cast<double>(child.tap.speed);
                child.sum     = static_cast<double>(sums_of<Step>(child.tap).sum);
                child.outside = static_cast<double>(child.tap.position);
                children.push_back(child);
            }
        }
        // The same state reached twice is one node.
        std::sort(children.begin(), children.end(), [](const node& a, const node& b) {
            const auto key = [](const node& n) {
                return std::make_tuple(n.tap.position, n.tap.speed, n.tap.goal, n.tap.glide.mantissa, n.tap.glide.shift,
                                       n.tap.glide.sigma, n.tap.gliding);
            };
            return key(a) < key(b);
        });
        children.erase(std::unique(children.begin(), children.end(),
                                   [](const node& a, const node& b) {
                                       return a.tap.position == b.tap.position && a.tap.speed == b.tap.speed
                                              && a.tap.goal == b.tap.goal && a.tap.glide.mantissa == b.tap.glide.mantissa
                                              && a.tap.glide.shift == b.tap.glide.shift && a.tap.glide.sigma == b.tap.glide.sigma
                                              && a.tap.gliding == b.tap.gliding;
                                   }),
                       children.end());
        std::vector<node> next;
        if (children.size() <= width) {
            next = children;
        }
        else {
            // By the glide's scale: of each sigma's nodes, the highest and the lowest of each measure.
            std::vector<char>                       taken(children.size(), 0);
            std::vector<std::vector<std::uint32_t>> groups(25);
            std::size_t                             used = 0;
            for (std::uint32_t i = 0; i < children.size(); ++i) {
                auto& g = groups[static_cast<std::size_t>(children[i].tap.glide.sigma + 4)];
                used += g.empty() ? 1u : 0u;
                g.push_back(i);
            }
            const std::size_t share = std::max<std::size_t>(1u, width / (6u * used));
            for (auto& order : groups) {
                const std::size_t count = std::min(share, order.size());
                for (const double sign : {1.0, -1.0}) {
                    for (double node::* const by : {&node::speed, &node::sum, &node::outside}) {
                        std::partial_sort(order.begin(), order.begin() + static_cast<std::ptrdiff_t>(count), order.end(),
                                          [&](std::uint32_t x, std::uint32_t y) {
                                              const double u = sign * (children[x].*by);
                                              const double v = sign * (children[y].*by);
                                              return u > v || (u == v && x < y);
                                          });
                        for (std::size_t i = 0; i < count; ++i) {
                            if (taken[order[i]] == 0) {
                                taken[order[i]] = 1;
                                next.push_back(children[order[i]]);
                            }
                        }
                    }
                }
            }
        }
        history.emplace_back();
        for (const node& n : next) {
            history.back().push_back({n.parent, n.choice});
        }
        beam.swap(next);
        if (beam.empty()) {
            break;
        }
    }
    std::printf("  steps looked at: %" PRIu64 "; dropped at a step whose behaviour is undefined: %" PRIu64 "\n", expanded, dropped);
    std::printf("  the read point: lowest %.3f frames (%" PRId64 "), highest %.3f frames (%" PRId64 ")\n", in_frames(lowest), lowest,
                in_frames(highest), highest);
    const auto line = [&](const char* what, const tally& t, bool held) {
        std::printf("  %-20s leaves the int64 on %" PRIu64 " steps%s\n", what, t.frames,
                    t.frames == 0u ? "" : held ? ": held by the held step" : ": UNDEFINED");
    };
    line("position - goal", error, Step::held);
    line("position +/- size", move, Step::held);
    line("2 v", twice, false);
    line("2 v + w", sum, false);
    line("v - a (2 v + w)", speed, false);
    std::printf("  the largest |v| is %.4f x 2^61: %s\n", most_speed / 2305843009213693952.0, speed_path.c_str());
    std::printf("  the largest |2 v + w| is %.4f x 2^63: %s\n", most_sum / 9223372036854775808.0, sum_path.c_str());
    std::printf("  the largest |v - a (2 v + w)| is %.4f x 2^63\n", most_next / 9223372036854775808.0);
    std::printf("  |v| is past 2^61 in %" PRIu64 " of the states looked at, and the step's new speed in %" PRIu64 "\n", past_speed,
                past_next);
    return 0;
}

int command_worst(int argc, char** argv) {
    if (argc < 4) {
        die("worst multitap|feedback|FRAMES library|held [DEPTH] [WIDTH]");
    }
    const std::string   range   = argv[2];
    const std::string   step    = argv[3];
    const int           depth   = argc > 4 ? static_cast<int>(std::strtol(argv[4], nullptr, 10)) : 96;
    const std::size_t   width   = argc > 5 ? static_cast<std::size_t>(std::strtoul(argv[5], nullptr, 10)) : 3000u;
    const std::uint32_t longest = range == "multitap"   ? 0x7FFFFFFFu - cat::delay_read_before<delay_read::hermite>
                                  : range == "feedback" ? 8388607u
                                                        : static_cast<std::uint32_t>(number(range, 0));
    if (step == "library") {
        return worst<mtf::library_step>(longest, depth, width);
    }
    if (step == "held") {
        return worst<mtf::held_step>(longest, depth, width);
    }
    die("no step '" + step + "'");
}

} // namespace

int main(int argc, char** argv) {
    const std::string command = argc > 1 ? argv[1] : "";
    if (command == "run") {
        return command_run(argc, argv);
    }
    if (command == "stages") {
        return command_stages();
    }
    if (command == "sizes") {
        return command_sizes();
    }
    if (command == "search") {
        return command_search(argc, argv);
    }
    if (command == "worst") {
        return command_worst(argc, argv);
    }
    if (command == "replay") {
        return command_replay(argc, argv);
    }
    if (command == "feedback") {
        return command_feedback(argc, argv);
    }
    die("run FILE [--dump NAME | --trace NAME | --states] | stages | sizes | search RANGE STEP [RUNS] | worst RANGE STEP "
        "[DEPTH] [WIDTH] | replay FILE STEP [--through] | feedback FILE [NAME]");
}
