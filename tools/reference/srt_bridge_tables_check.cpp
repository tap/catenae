// Copyright 2026 Timothy Place and the catenae contributors
//
// Every value of the generated include/catenae/bridge_tables.h against SampleRateTap's own phase
// table at 4496888, bit for bit: each direction at each profile, the stored half of its rows in
// double as basic_phase_table<double, D> builds them at construction. SampleRateTap is C++20, so,
// like srt_rational_fingerprints.cpp, this program is built and run out of tree, never by a
// catenae build, on the hosted Linux leg's toolchain (GCC 13, glibc), whose sine the designs carry,
// with a configured catenae build's generated headers on the path:
//
//   git -C DspTap worktree add ../dsptap-4b30a02 4b30a02
//   g++-13 -std=c++20 -O2 -DNDEBUG -ffp-contract=off -I SampleRateTap/bridge/include
//          -I dsptap-4b30a02/include -I build/generated/include -I include
//          tools/reference/srt_bridge_tables_check.cpp -o check
//   ./check     # prints each design's count of differing values, 0 for all eight, and exits 0
#include <cstddef>
#include <cstdio>
#include <cstring>

#include "catenae/bridge_tables.h"
#include "tap/sr/bridge/phase_table.h"

namespace {

    namespace sb = tap::sr::bridge;

    template <sb::direction D, typename Design>
    int check(const sb::profile& p, const char* name) {
        const sb::basic_phase_table<double, D> t(p);
        int                                    bad = 0;
        for (std::size_t ph = 0; ph < t.k_stored; ++ph) {
            for (std::size_t k = 0; k < t.taps(); ++k) {
                const double a = t.stored_row(ph)[k];
                const double b = Design::rows[ph * Design::taps_per_phase + k];
                bad += std::memcmp(&a, &b, sizeof a) != 0 ? 1 : 0;
            }
        }
        std::printf("%-28s %zu x %zu: %d differ\n", name, t.k_stored, t.taps(), bad);
        return bad;
    }

} // namespace

int main() {
    using catenae::bridge_design;
    using sb::direction;
    using sb::profile;
    int bad = 0;
    bad += check<direction::up_to_48k, bridge_design<160, 147, 28, 70>>(profile::super_economy(), "up super_economy");
    bad += check<direction::up_to_48k, bridge_design<160, 147, 38, 70>>(profile::economy(), "up economy");
    bad += check<direction::up_to_48k, bridge_design<160, 147, 44, 70>>(profile::balanced(), "up balanced");
    bad += check<direction::up_to_48k, bridge_design<160, 147, 96, 120>>(profile::transparent(), "up transparent");
    bad +=
        check<direction::down_to_44k1, bridge_design<147, 160, 40, 70>>(profile::super_economy(), "down super_economy");
    bad += check<direction::down_to_44k1, bridge_design<147, 160, 58, 70>>(profile::economy(), "down economy");
    bad += check<direction::down_to_44k1, bridge_design<147, 160, 78, 70>>(profile::balanced(), "down balanced");
    bad +=
        check<direction::down_to_44k1, bridge_design<147, 160, 184, 120>>(profile::transparent(), "down transparent");
    return bad != 0 ? 1 : 0;
}
