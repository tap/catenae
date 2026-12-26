// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir/exchange4): what does not compile, one case a build.
// refused.sh compiles each and prints the first error.
//   0  the control: every case without its defect
//   1  a design taken into a constant stage          2  no state named
//   3  a stage with no settled(state): catenae::fft_fir as it stands
//   4  a value that holds no view                    5  a design that holds a view, in a mailbox
//   6  the audio thread saying of itself that it has settled

#include "catenae/fft_fir.h"
#include "catenae/mailbox.h"
#include "exchange4.h"
#include "fixture4.h"

namespace {

    using stage_type = fixture4::stage<fixture4::take_up::fades, 64>;
    using fir_type   = catenae::fft_fir<float, 1, 33, 64>;

    /// What it needs: a member of one line, the stage reading its configuration's design alone.
    struct settling_fir : fir_type {
        using fir_type::fir_type;

        static constexpr bool settled(const state&) noexcept {
            return true;
        }
    };

    bool refused(sketch4::exchange<fixture4::design>& designs, stage_type& stage,
                 const stage_type::state& state, sketch4::exchange<fir_type::design_type>& firs,
                 settling_fir& fir, const settling_fir::state& fir_state) {
#if CASE == 1
        const stage_type constant = stage;
        return designs.take_into(constant, state);
#elif CASE == 2
        return designs.take_into(stage);
#elif CASE == 3
        fir_type& as_it_stands = fir;
        return firs.take_into(as_it_stands, fir_state);
#elif CASE == 4
        static sketch4::exchange<float> levels;
        return levels.retired(1u);
#elif CASE == 5
        static catenae::mailbox<fixture4::design> box;
        return box.take([](const fixture4::design&) {});
#elif CASE == 6
        designs.retire_if_settled(stage, state);
        return true;
#else
        return designs.take_into(stage, state) && firs.take_into(fir, fir_state);
#endif
    }

} // namespace


int main() {
    static sketch4::exchange<fixture4::design>      designs;
    static sketch4::exchange<fir_type::design_type> firs;
    static fir_type::design_type::table_type        table;
    static fir_type::state                          fir_state;
    static stage_type::state                        state;
    stage_type                                      stage{fixture4::design{nullptr, 0u, 0u}};
    settling_fir                                    fir{fir_type::design_type::from_table(table)};
    return refused(designs, stage, state, firs, fir, fir_state) ? 1 : 0;
}
