// Throwaway (docs/sketches/caller_storage): the chain's audit-level record of each backing's size
// (the audit's finding 5, M17 and M18), over the contract's patch in a build at the audit level
// (CATENAE_CHECKS=audit). This program is its own handler: check_failed prints the code and ends
// the program, so each case is a run of its own.
//
//   build-csp-audit/audit_check same      a new time at the same longest       (no check fails)
//   build-csp-audit/audit_check longer    a longer longest, then a call        (code 73)
//   build-csp-audit/audit_check smaller   a smaller longest, then a call       (code 73)
//   build-csp-audit/audit_check inner     the second of two, inside steady<>  (code 73)
//   build-csp-audit/audit_check flush     a smaller longest, then a flush      (code 73)
//
// Copyright 2026 Timothy Place

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "catenae/check.h"
#include "catenae/named.h"
#include "catenae/steady.h"
#include "delay_line_sketch.h"

CATENAE_BEGIN_NAMESPACE

void check_failed(check code) noexcept {
    std::printf("check_failed: code %d\n", static_cast<int>(code));
    std::exit(0);
}

CATENAE_END_NAMESPACE

using namespace catenae;
using sketch::delay_line;
using sketch::delay_read;

namespace {

struct slap {};
struct echo {};

using H2     = delay_line<float, 2, delay_read::hermite>;
using design = sketch::delay_line_design<float, delay_read::hermite>;

} // namespace

int main(int argc, char** argv) {
    static_assert(detail::k_audit_level, "audit_check is built at the audit level");
    const char*        what = argc > 1 ? argv[1] : "same";
    const auto         a    = design::from_spec({480, 0.37f, 1000, 64}).value();
    std::vector<float> in(2 * 64, 0.25f);
    std::vector<float> out(in.size());
    std::vector<float> tail(2 * 2048);
    if (std::strcmp(what, "inner") == 0) {
        auto               c = name<slap>(H2(a)) | steady<named<echo, H2>>(name<echo>(H2(a)));
        const auto         sizes = c.backing_sizes();
        std::vector<float> s0(sizes[0]);
        std::vector<float> s1(sizes[1]);
        memory_of<decltype(c)> m{};
        c.reset(m.state, backing<slap>(s0), backing<echo>(s1));
        static_cast<void>(c.process(m, span<const float>(in), span<float>(out)));
        c.stage<1>().inner().set_design(design::from_spec({100, 0.5f, 999, 64}).value());
        static_cast<void>(c.process(m, span<const float>(in), span<float>(out)));
    }
    else {
        auto               c = chain(H2(a));
        std::vector<float> line(c.backing_sizes()[0] + 2000);
        memory_of<decltype(c)> m{};
        c.reset(m.state, backing<H2>(line));
        static_cast<void>(c.process(m, span<const float>(in), span<float>(out)));
        const std::uint32_t longest = std::strcmp(what, "longer") == 0 ? 2000u : std::strcmp(what, "same") == 0 ? 1000u : 500u;
        apply_design<0>(c, design::from_spec({100, 0.5f, longest, 64}).value());
        if (std::strcmp(what, "flush") == 0) {
            static_cast<void>(c.flush(m, span<float>(tail)));
        }
        else {
            static_cast<void>(c.process(m, span<const float>(in), span<float>(out)));
        }
    }
    std::printf("no check failed\n");
    return 0;
}
