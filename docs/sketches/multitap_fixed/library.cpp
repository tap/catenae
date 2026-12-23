// Copyright 2026 Timothy Place

// library.cpp: the library's own stages beside the model's transcriptions of them. Throwaway evidence
// for docs/design/taps.md section 5 (H17); agree.py compares what this prints with model.py's.
//
//   library double        the rows of `model.py corner` and of `model.py floor-glide`'s first table through
//                         the library's own multitap<double> (one truncated tap, a chunk of 1), and each
//                         through the library's double designer and step with no stage (`bare`), which is all
//                         a row has whose line no host holds; the lines `model.py double-rows` prints.
//   library rest FILE     each case of `model.py rest-cases FILE` (format, read, fraction, count, the input)
//                         through the library's own delay_line in fixed point and in double at 6 frames and
//                         the fraction: the largest |fixed - double| in the last bit where the double read is
//                         inside the word, as `model.py rest-cases` prints it.
//
// It includes the library's private glide header, as compose.cpp does: a sketch is not held to the
// public surface.

#include "catenae/delay_line.h"
#include "catenae/detail/glide.h"
#include "catenae/multitap.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

CATENAE_BEGIN_NAMESPACE
void check_failed(check code) noexcept {
    std::fprintf(stderr, "check %u failed\n", static_cast<unsigned>(code));
    std::abort();
}
CATENAE_END_NAMESPACE

using namespace catenae;

namespace {

// --- double: one tap of the library's multitap<double>, and the library's step alone ------------------

struct staged {
    using stage_type  = multitap<double, 1, 1, delay_read::truncated, 1>;
    using design_type = stage_type::design_type;

    stage_type          stage;
    stage_type::state   st{};
    std::vector<double> backing;
    std::uint32_t       longest;

    static design_type made(std::uint32_t time, std::uint32_t longest, std::uint32_t glide) {
        multitap_spec<double, 1> spec{};
        spec.taps[0]        = {time, 0.0};
        spec.longest_frames = longest;
        spec.glide_frames   = glide;
        const auto design   = design_type::from_spec(spec);
        if (!design.has_value()) {
            std::fprintf(stderr, "the designer refused %u %u %u\n", time, longest, glide);
            std::abort();
        }
        return design.value();
    }

    staged(std::uint32_t time, std::uint32_t longest_frames, std::uint32_t glide)
    : stage(made(time, longest_frames, glide)),
      longest(longest_frames) {
        backing.assign(stage.backing_size(), 0.0);
        stage.reset(st, span<double>(backing.data(), backing.size()));
    }

    void to(std::uint32_t time, std::uint32_t glide) {
        stage.set_design(made(time, longest, glide));
    }

    void run() {
        double       in  = 0.25;
        double       out = 0.0;
        no_workspace w{};
        stage.run(st, w, span<const double>(&in, 1), span<double>(&out, 1));
    }

    std::int64_t point() const {
        return st.taps[0].position;
    }

    bool gliding() const {
        return st.taps[0].gliding != 0u;
    }

    static constexpr bool holds(std::uint32_t frames) {
        return frames <= (1u << 22u); // a line of 32 MB at most
    }
};

// The library's double designer and step with no stage: the error as multitap.h's glide_frame takes it.
struct bare {
    std::int64_t  position;
    std::int64_t  goal;
    double        speed   = 0.0;
    double        decay   = 0.0;
    double        pull    = 0.0;
    std::uint32_t gliding = 0u;
    std::uint32_t longest;

    bare(std::uint32_t time, std::uint32_t /*longest_frames*/, std::uint32_t glide)
    : position(static_cast<std::int64_t>(std::uint64_t{time} << 32u)),
      goal(position),
      longest(0u) {
        static_cast<void>(glide);
    }

    void to(std::uint32_t time, std::uint32_t glide) {
        const auto point = static_cast<std::int64_t>(std::uint64_t{time} << 32u);
        if (point == goal) {
            return; // only a tap whose time is new takes a design up
        }
        const auto words = detail::glide_of(glide, double{});
        goal             = point;
        decay            = words.decay;
        pull             = words.pull;
        gliding          = 1u;
    }

    void run() {
        if (gliding == 0u) {
            return;
        }
        const std::int64_t whole         = shift_right(position, 32);
        const auto         q             = static_cast<double>(detail::glide_low(position));
        const std::int64_t goal_whole    = shift_right(goal, 32);
        const auto         goal_fraction = static_cast<double>(detail::glide_low(goal));
        detail::glide_step(position, speed, gliding, goal,
                           static_cast<double>(whole - goal_whole) + ((q - goal_fraction) * detail::k_glide_two_m32<double>),
                           decay, pull);
    }

    std::int64_t point() const {
        return position;
    }

    bool gliding_now() const {
        return gliding != 0u;
    }
};

bool on(const staged& r) {
    return r.gliding();
}

bool on(const bare& r) {
    return r.gliding_now();
}

template <typename Rig>
void corner(const char* how, std::uint32_t start, std::uint32_t first, std::uint32_t g1, std::size_t in, std::uint32_t second,
            std::uint32_t g2) {
    std::uint32_t longest = 9600u;
    longest               = second > longest ? second : longest;
    longest               = first > longest ? first : longest;
    Rig r(start, longest, g1);
    r.to(first, g1);
    for (std::size_t n = 0; n < in; ++n) {
        r.run();
    }
    r.to(second, g2);
    std::int64_t lowest  = r.point();
    std::int64_t highest = r.point();
    std::size_t  under   = 0;
    std::size_t  after   = 0;
    bool         gliding = true;
    while (gliding && after < 12000000u) {
        if (r.point() < (std::int64_t{1} << 32)) {
            ++under;
        }
        r.run();
        ++after;
        gliding = on(r);
        lowest  = r.point() < lowest ? r.point() : lowest;
        highest = r.point() > highest ? r.point() : highest;
    }
    std::printf("%s corner %u %u %u %zu %u %u: %.1f %.1f %zu %zu\n", how, start, first, g1, in, second, g2,
                static_cast<double>(lowest) / 4294967296.0, static_cast<double>(highest) / 4294967296.0, under, after);
}

template <typename Rig>
void glide(const char* how, std::uint32_t g, std::uint32_t a, std::uint32_t b) {
    Rig r(a, a > b ? a : b, g);
    r.to(b, g);
    const std::int64_t goal = static_cast<std::int64_t>(std::uint64_t{b} << 32u);
    const __int128     jump = goal > r.point() ? static_cast<__int128>(goal) - r.point() : static_cast<__int128>(r.point()) - goal;
    long               one  = -1;
    long               end  = -1;
    for (long n = 0; n < (8L * static_cast<long>(g)) + 4000; ++n) {
        const __int128 d = r.point() > goal ? static_cast<__int128>(r.point()) - goal : static_cast<__int128>(goal) - r.point();
        if (one < 0 && d * 100 <= jump) {
            one = n;
        }
        r.run();
        if (!on(r)) {
            end = n;
            break;
        }
    }
    std::printf("%s glide %u %u %u: %ld %ld\n", how, g, a, b, one, end);
}

int mode_double() {
    // model.py's CORNER_ROWS and GLIDE_ROWS.
    const std::uint32_t corners[][6] = {
        {9000, 3000, 1000, 142, 3001, 48000},  {9000, 3000, 480, 72, 3001, 4800},     {9000, 3000, 4800, 723, 3001, 480000},
        {9000, 3000, 4800, 723, 3001, 5000},   {9000, 3000, 48000, 7230, 3001, 1000}, {9000, 3000, 4800, 723, 3001, 480},
        {9000, 3000, 480000, 72300, 3001, 4800}, {9000, 3000, 5000, 753, 3001, 4800}, {9000, 3000, 3, 1, 3001, 480},
        {9000, 3000, 480, 72, 3001, 3},        {9000, 3000, 16, 3, 3001, 20000},      {9000, 3000, 20000, 3000, 3001, 16},
        {100, 48100, 1, 1, 48000, 1u << 20u},  {100, 48100, 1, 1, 1048576, 1u << 20u}, {100, 48100, 1, 1, 100000, 1u << 17u}};
    const std::uint32_t glides[][3] = {{1, 900, 100},      {2, 100, 900},       {5, 900, 100},       {9, 100, 900},
                                       {16, 2000, 3000},   {20, 100, 900},      {31, 3000, 2000},    {32, 100, 900},
                                       {100, 2000, 3000},  {480, 3000, 2000},   {4800, 4800, 2400},  {4800, 4800, 9600},
                                       {48000, 4800, 9600}, {1u << 20u, 1000, 2000}, {1, 1, 2000000000u}, {4800, 2000000000u, 1}};
    for (const auto& c : corners) {
        if (staged::holds(c[1]) && staged::holds(c[4])) {
            corner<staged>("stage", c[0], c[1], c[2], c[3], c[4], c[5]);
        }
        corner<bare>("bare", c[0], c[1], c[2], c[3], c[4], c[5]);
    }
    for (const auto& g : glides) {
        if (staged::holds(g[1]) && staged::holds(g[2])) {
            glide<staged>("stage", g[0], g[1], g[2]);
        }
        glide<bare>("bare", g[0], g[1], g[2]);
    }
    return 0;
}

// --- rest: the library's delay_line in fixed point beside its double ----------------------------------

template <typename Stage, typename Spec>
std::vector<typename Stage::backing_value> through(const Spec& spec, const std::vector<typename Stage::backing_value>& xs) {
    const auto made = Stage::from_spec(spec);
    if (!made.has_value()) {
        std::fprintf(stderr, "delay_line's designer refused a case\n");
        std::abort();
    }
    const Stage                                stage = made.value();
    typename Stage::state                      st{};
    typename Stage::workspace                  ws{};
    std::vector<typename Stage::backing_value> line(stage.backing_size());
    std::vector<typename Stage::backing_value> out(xs.size());
    stage.reset(st, span<typename Stage::backing_value>(line.data(), line.size()));
    stage.run(st, ws, span<const typename Stage::backing_value>(xs.data(), xs.size()),
              span<typename Stage::backing_value>(out.data(), out.size()));
    return out;
}

template <typename F, delay_read Read>
double rest_error(std::uint32_t q, const std::vector<long long>& in, int bits) {
    using fixed_stage  = delay_line<F, 1, Read>;
    using double_stage = delay_line<double, 1, Read>;
    std::vector<typename fixed_stage::backing_value> xs(in.size());
    std::vector<double>                              xd(in.size());
    for (std::size_t i = 0; i < in.size(); ++i) {
        xs[i] = static_cast<typename fixed_stage::backing_value>(in[i]);
        xd[i] = static_cast<double>(in[i]);
    }
    delay_line_spec<F> sf{};
    sf.frames         = 6;
    sf.fraction       = q;
    sf.longest_frames = 64;
    sf.fade_frames    = 0;
    delay_line_spec<double> sd{};
    sd.frames         = 6;
    sd.fraction       = static_cast<double>(q) / 4294967296.0;
    sd.longest_frames = 64;
    sd.fade_frames    = 0;
    const auto   yf   = through<fixed_stage>(sf, xs);
    const auto   yd   = through<double_stage>(sd, xd);
    const double lo   = -std::ldexp(1.0, bits - 1);
    const double hi   = std::ldexp(1.0, bits - 1) - 1.0;
    double       most = 0.0;
    for (std::size_t n = 8 + delay_read_before<Read>; n < in.size(); ++n) {
        if (!(yd[n] >= lo && yd[n] <= hi)) {
            continue;
        }
        const double d = std::fabs(static_cast<double>(yf[n]) - yd[n]);
        most           = d > most ? d : most;
    }
    return most;
}

int mode_rest(const char* path) {
    std::ifstream file(path);
    if (!file) {
        std::fprintf(stderr, "cannot read %s\n", path);
        return 2;
    }
    std::string        fmt;
    std::string        read;
    unsigned long long q = 0;
    std::size_t        n = 0;
    while (file >> fmt >> read >> q >> n) {
        std::vector<long long> in(n);
        for (auto& v : in) {
            file >> v;
        }
        const auto f = static_cast<std::uint32_t>(q);
        double     e = -1.0;
        if (fmt == "q15" && read == "linear") {
            e = rest_error<q15, delay_read::linear>(f, in, 16);
        }
        else if (fmt == "q15" && read == "hermite") {
            e = rest_error<q15, delay_read::hermite>(f, in, 16);
        }
        else if (fmt == "q31" && read == "linear") {
            e = rest_error<q31, delay_read::linear>(f, in, 32);
        }
        else if (fmt == "q31" && read == "hermite") {
            e = rest_error<q31, delay_read::hermite>(f, in, 32);
        }
        else if (fmt == "q4_27" && read == "linear") {
            e = rest_error<q4_27, delay_read::linear>(f, in, 32);
        }
        else if (fmt == "q4_27" && read == "hermite") {
            e = rest_error<q4_27, delay_read::hermite>(f, in, 32);
        }
        else {
            std::fprintf(stderr, "no such case: %s %s\n", fmt.c_str(), read.c_str());
            return 2;
        }
        std::printf("%s %s %llu %.6f\n", fmt.c_str(), read.c_str(), q, e);
    }
    return 0;
}

} // namespace

int main(int argc, char** argv) {
    if (argc == 2 && std::strcmp(argv[1], "double") == 0) {
        return mode_double();
    }
    if (argc == 3 && std::strcmp(argv[1], "rest") == 0) {
        return mode_rest(argv[2]);
    }
    std::fprintf(stderr, "usage: library double | library rest FILE\n");
    return 2;
}
